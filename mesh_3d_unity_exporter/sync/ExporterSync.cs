// File > Export > Sync Exporter From...: copies the mesh exporter (MeshExporter.cs and
// TriangleStripper.cs) from the sr_backbuffer repository's main checkout or one of its worktrees
// into this project's Assets/Editor/, and the component it exports (SrFade.cs) into
// Assets/SrBackbuffer/, as Unity attaches none from an Editor folder. Unity recompiles them. It
// shows which checkout and commit the copy came from, and whether that checkout has moved on since.
//
// It is an editor assembly of its own (ExporterSync.asmdef), so that it still opens when the
// exporter it copied doesn't compile. It never overwrites itself: install it, and update it when
// it changes, by copying its folder into the Unity project:
//
//   cp mesh_3d_unity_exporter/sync/ExporterSync.* <project>/Assets/Editor/ExporterSync/

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Editor.ExporterSync
{
	public sealed class ExporterSyncWindow : EditorWindow
	{
		// EditorPrefs keys (per machine, for every project). MeshExporter reads SourceKey, to
		// export into the source's mesh folders (apps/*/meshes/), and SourceKey and DescriptionKey,
		// to log which code made it.
		private const string RepositoryKey = "ExporterSync.Repository";
		private const string SourceKey = "ExporterSync.Source";
		private const string DescriptionKey = "ExporterSync.Description";

		// Each file, and the folder in Assets it is copied to. A checkout from before a component has
		// none, and an exporter that doesn't need it: it can be synced, and the project's copy stays.
		private static readonly (string name, string folder, bool component)[] Files =
		{
			("SrFade.cs", "SrBackbuffer", true),
			("MeshExporter.cs", "Editor", false),
			("TriangleStripper.cs", "Editor", false),
		};
		private const string ExporterFolder = "mesh_3d_unity_exporter";

		private sealed class Checkout
		{
			public string Path;
			public string Branch;
			public string Commit;
			public bool Uncommitted;	// the exporter's files have changes git hasn't committed
			public bool Present;		// the exporter's files are there, components aside
			public bool Same;			// what is there matches the project's copies byte for byte
		}

		private string _repository;
		private readonly List<Checkout> _checkouts = new ();
		private string _error;
		private Vector2 _scroll;

		[MenuItem("File/Export/Sync Exporter From...")]
		private static void Open()
		{
			var opened = HasOpenInstances<ExporterSyncWindow>();
			var window = GetWindow<ExporterSyncWindow>("Sync Exporter");
			if (!opened)
			{
				window.position = new Rect(window.position.x, window.position.y, 900, 420);
			}
		}

		private void OnEnable()
		{
			_repository = EditorPrefs.GetString(RepositoryKey, "");
			Refresh();
		}

		// A checkout's files change outside Unity, so the list is read again whenever the window
		// comes back into focus.
		private void OnFocus()
		{
			Refresh();
		}

		private void OnGUI()
		{
			EditorGUILayout.LabelField("Repository", EditorStyles.boldLabel);
			using (new EditorGUILayout.HorizontalScope())
			{
				var path = EditorGUILayout.DelayedTextField(_repository);
				if (GUILayout.Button("Choose...", GUILayout.Width(80)))
				{
					var chosen = EditorUtility.OpenFolderPanel("The sr_backbuffer repository", _repository, "");
					if (!string.IsNullOrEmpty(chosen))
					{
						path = chosen;
					}
				}
				if (path != _repository)
				{
					_repository = path;
					EditorPrefs.SetString(RepositoryKey, _repository);
					Refresh();
				}
			}
			if (_error != null)
			{
				EditorGUILayout.HelpBox(_error, MessageType.Error);
			}

			EditorGUILayout.Space();
			EditorGUILayout.LabelField("Assets/Editor's exporter", EditorStyles.boldLabel);
			var source = EditorPrefs.GetString(SourceKey, "");
			if (source.Length == 0)
			{
				EditorGUILayout.LabelField("Not synced from a checkout yet.");
			}
			else
			{
				EditorGUILayout.LabelField(source);
				EditorGUILayout.LabelField(EditorPrefs.GetString(DescriptionKey, ""));
				var current = _checkouts.Find(c => c.Path == source);
				if (current == null)
				{
					EditorGUILayout.HelpBox("That checkout is no longer one of the repository's.", MessageType.Warning);
				}
				else if (!current.Same)
				{
					EditorGUILayout.HelpBox("Assets/Editor's copy differs from that checkout's exporter now: sync again to take its changes.", MessageType.Warning);
				}
			}

			EditorGUILayout.Space();
			using (new EditorGUILayout.HorizontalScope())
			{
				EditorGUILayout.LabelField("Checkouts", EditorStyles.boldLabel);
				if (GUILayout.Button("Refresh", GUILayout.Width(80)))
				{
					Refresh();
				}
			}
			_scroll = EditorGUILayout.BeginScrollView(_scroll);
			foreach (var checkout in _checkouts)
			{
				using (new EditorGUILayout.HorizontalScope(EditorStyles.helpBox))
				{
					using (new EditorGUILayout.VerticalScope())
					{
						EditorGUILayout.LabelField(checkout.Path, checkout.Path == source ? EditorStyles.boldLabel : EditorStyles.label);
						EditorGUILayout.LabelField(Describe(checkout) + (checkout.Same ? "; the same as Assets/Editor's" : ""));
					}
					using (new EditorGUI.DisabledScope(!checkout.Present))
					{
						if (GUILayout.Button(checkout.Present ? "Sync" : "No exporter", GUILayout.Width(80), GUILayout.Height(36)))
						{
							Sync(checkout);
						}
					}
				}
			}
			EditorGUILayout.EndScrollView();
		}

		private static string Describe(Checkout checkout)
		{
			return $"{checkout.Branch} at {checkout.Commit}" + (checkout.Uncommitted ? ", with uncommitted changes" : "");
		}

		private static string Source(Checkout checkout, string name) => Path.Combine(checkout.Path, ExporterFolder, name);
		private static string Target(string name, string folder) => $"Assets/{folder}/{name}";

		private void Sync(Checkout checkout)
		{
			var files = Array.FindAll(Files, file => File.Exists(Source(checkout, file.name)));
			foreach (var (name, folder, _) in files)
			{
				if (!AssetDatabase.IsValidFolder($"Assets/{folder}")) { AssetDatabase.CreateFolder("Assets", folder); }
				var target = Target(name, folder);
				// Deleting first, rather than copying over, never writes through a hard link
				// into whatever file the old copy shared. The .meta file stays, so Unity sees the
				// same asset.
				File.Delete(target);
				File.Copy(Source(checkout, name), target);
			}
			EditorPrefs.SetString(SourceKey, checkout.Path);
			EditorPrefs.SetString(DescriptionKey, Describe(checkout) + $", synced {DateTime.Now:yyyy-MM-dd HH:mm}");
			UnityEngine.Debug.Log($"Exporter synced from {checkout.Path}: {Describe(checkout)}.");
			foreach (var (name, folder, _) in files)
			{
				AssetDatabase.ImportAsset(Target(name, folder));
			}
			Refresh();
		}

		// Reads the repository's checkouts from `git worktree list --porcelain`, whose records,
		// one a checkout, are a "worktree <path>" line, then "HEAD <commit>", then
		// "branch refs/heads/<name>" or "detached", among others, ending in a blank line.
		private void Refresh()
		{
			_checkouts.Clear();
			_error = null;
			if (_repository.Length == 0)
			{
				_error = "Choose the repository: its main checkout or any of its worktrees.";
				return;
			}
			var list = Git(_repository, "worktree list --porcelain");
			if (list == null)
			{
				return;
			}
			Checkout checkout = null;
			foreach (var line in list.Split('\n'))
			{
				if (line.StartsWith("worktree "))
				{
					checkout = new Checkout { Path = line.Substring(9), Branch = "detached", Commit = "" };
					_checkouts.Add(checkout);
				}
				else if (checkout != null && line.StartsWith("HEAD "))
				{
					checkout.Commit = line.Substring(5, Math.Min(7, line.Length - 5));
				}
				else if (checkout != null && line.StartsWith("branch "))
				{
					checkout.Branch = line.Substring(7).Replace("refs/heads/", "");
				}
			}
			foreach (var c in _checkouts)
			{
				c.Present = Array.TrueForAll(Files, file => file.component || File.Exists(Source(c, file.name)));
				if (!c.Present)
				{
					continue;
				}
				c.Same = Array.TrueForAll(Files, file => (file.component && !File.Exists(Source(c, file.name))) || SameBytes(Source(c, file.name), Target(file.name, file.folder)));
				var status = Git(c.Path, "status --porcelain -- " + string.Join(" ", Array.ConvertAll(Files, file => $"{ExporterFolder}/{file.name}")));
				c.Uncommitted = !string.IsNullOrWhiteSpace(status);
			}
			Repaint();
		}

		private static bool SameBytes(string a, string b)
		{
			if (!File.Exists(a) || !File.Exists(b))
			{
				return false;
			}
			var x = File.ReadAllBytes(a);
			var y = File.ReadAllBytes(b);
			return x.AsSpan().SequenceEqual(y);
		}

		// Runs git in a directory and returns what it printed, or sets the error and returns null.
		// Unity started from the Dock has only the system's PATH, which holds /usr/bin/git.
		private string Git(string directory, string arguments)
		{
			var start = new ProcessStartInfo("git", $"-C \"{directory}\" {arguments}")
			{
				UseShellExecute = false,
				RedirectStandardOutput = true,
				RedirectStandardError = true,
				CreateNoWindow = true,
			};
			try
			{
				using var process = Process.Start(start);
				if (process == null)
				{
					_error = "Couldn't start git.";
					return null;
				}
				var output = process.StandardOutput.ReadToEnd();
				var errors = process.StandardError.ReadToEnd();
				process.WaitForExit();
				if (process.ExitCode != 0)
				{
					_error = $"git {arguments} in {directory} failed: {errors.Trim()}";
					return null;
				}
				return output;
			}
			catch (Exception e)
			{
				_error = $"Couldn't run git: {e.Message}";
				return null;
			}
		}
	}
}
