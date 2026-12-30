namespace SR.Editor
{
	using System;
	using System.Collections.Generic;
	using System.Diagnostics;
	using System.IO;
	using UnityEditor;
	using UnityEditor.SceneManagement;
	using UnityEngine;
	using Debug = UnityEngine.Debug;

	/// <summary>
	/// Window > SR > Live View: the open scene, or the prefab open in Prefab Mode, as sr_backbuffer draws it on
	/// a board, following each edit and the Scene view's camera. An edit exports the whole scene again, in
	/// memory, as Export Pack does (ExportMesh.PackOfOpen), and the library loads and draws that
	/// pack (NativeView). A camera that moves only draws it again.
	/// </summary>
#if UNITY_6000_7_OR_NEWER
	[Unity.Scripting.LifecycleManagement.NoAutoStaticsCleanup]	// The window stays open through Play Mode.
#endif
	public sealed class LiveView : EditorWindow
	{
		private static readonly (string name, int longer, int shorter)[] Screens =
		{
			("T-Display-S3-AMOLED", 536, 240),
			("Waveshare 1.8", 448, 368),
			("T-Display-S3", 320, 170),
		};

		// An export slower than this waits until the mouse is let go, so as not to hold up a drag.
		private const double SlowExportSeconds = 0.15;
		// One that has taken this long shows how it is getting on, and can be cancelled.
		private const double LongExportSeconds = 1.0;
		private const double AnimatingFrameSeconds = 1.0 / 60.0;
		private const double LibraryCheckSeconds = 0.5;

		// What the user chose, which Unity keeps with the window.
		[SerializeField] private int screen;
		[SerializeField] private bool portrait;
		[SerializeField] private bool sceneCamera;			// Looks through the scene's camera, if it has one, not the Scene view's.
		[SerializeField] private bool animating;

		private static LiveView _open;

		// The rest starts anew when Unity reloads its scripts: it would keep these too, but for
		// NonSerialized, and make their nulls empty.
		[NonSerialized] private NativeView _native;
		[NonSerialized] private DateTime _libraryTime;		// When the loaded library was built.
		[NonSerialized] private double _libraryChecked;
		[NonSerialized] private string _libraryError;		// Why there is none, or null.
		[NonSerialized] private bool _libraryOld;			// Its sources have changed since it was built.

		[NonSerialized] private bool _changed = true;		// What is open has changed since the last export.
		[NonSerialized] private bool _redraw = true;
		[NonSerialized] private byte[] _pack;
		[NonSerialized] private string _cameraName;			// Its camera's, or null.
		[NonSerialized] private Vector3 _origin;			// Where the pack's origin is in the Scene view: a prefab's root.
		[NonSerialized] private double _exportSeconds;
		[NonSerialized] private double _nextExportSeconds;	// The same, without stripping meshes that are now known.
		[NonSerialized] private string _refused;			// Why the last export or drawing failed, or null.
		[NonSerialized] private List<(LogType type, string text, UnityEngine.Object context)> _messages = new ();
		[NonSerialized] private List<TextureImporter> _unreadable = new ();

		[NonSerialized] private Texture2D _texture;
		[NonSerialized] private uint[] _pixels;
		[NonSerialized] private int[] _camera;				// What was last drawn through, or null for the scene's own.
		[NonSerialized] private double _drawn;
		[NonSerialized] private Vector2 _scroll;

		[MenuItem("Window/SR/Live View")]
		private static void Open() => GetWindow<LiveView>("SR Live View");

		private void OnEnable()
		{
			_open = this;
			screen = Mathf.Clamp(screen, 0, Screens.Length - 1);
			ObjectChangeEvents.changesPublished += OnChanges;
			EditorSceneManager.activeSceneChangedInEditMode += OnSceneChanged;
			EditorSceneManager.sceneOpened += OnSceneOpened;
			PrefabStage.prefabStageOpened += OnPrefabStage;
			PrefabStage.prefabStageClosing += OnPrefabStage;
			EditorApplication.playModeStateChanged += OnPlayMode;
		}

		// Before Unity reloads its scripts too, after which OnEnable is called again.
		private void OnDisable()
		{
			ObjectChangeEvents.changesPublished -= OnChanges;
			EditorSceneManager.activeSceneChangedInEditMode -= OnSceneChanged;
			EditorSceneManager.sceneOpened -= OnSceneOpened;
			PrefabStage.prefabStageOpened -= OnPrefabStage;
			PrefabStage.prefabStageClosing -= OnPrefabStage;
			EditorApplication.playModeStateChanged -= OnPlayMode;
			_native?.Dispose();
			_native = null;
			DestroyImmediate(_texture);
			if (_open == this) { _open = null; }
		}

		private void OnChanges(ref ObjectChangeEventStream stream)
		{
			for (int i = 0; i < stream.length && !_changed; ++i)
			{
				// Not what an export changed: the copies that it sampled clips on, which are gone.
				if (stream.GetEventType(i) == ObjectChangeKind.ChangeGameObjectOrComponentProperties)
				{
					stream.GetChangeGameObjectOrComponentPropertiesEvent(i, out var change);
#if UNITY_6000_4_OR_NEWER
					_changed = EditorUtility.EntityIdToObject(change.entityId) != null;
#else
					_changed = EditorUtility.InstanceIDToObject(change.instanceId) != null;
#endif
				}
				else { _changed = true; }
			}
		}
		private void OnSceneChanged(UnityEngine.SceneManagement.Scene from, UnityEngine.SceneManagement.Scene to) => _changed = true;
		private void OnSceneOpened(UnityEngine.SceneManagement.Scene scene, OpenSceneMode mode) => _changed = true;
		private void OnPrefabStage(PrefabStage stage) => _changed = true;
		private void OnPlayMode(PlayModeStateChange change) => _changed = true;
		private void OnFocus() => _libraryOld = LibraryIsOld();

		private sealed class Imports : AssetPostprocessor
		{
			private static void OnPostprocessAllAssets(string[] imported, string[] deleted, string[] moved, string[] movedFrom)
			{
				if (_open != null) { _open._changed = true; }
			}
		}

		// Why what is open can't be exported for now, or null.
		private static string Waiting()
		{
			if (EditorApplication.isPlayingOrWillChangePlaymode) return "Waiting for Play Mode to end.";
			// It poses the scene's objects, as an export of an Animator's clips does.
			return AnimationMode.InAnimationMode() ? "Waiting for the Animation window's preview to end." : null;
		}

		// Unity calls this many times a second while the window can be seen.
		private void Update()
		{
			LoadLibrary();
			if (_native == null) return;
			bool dragging = GUIUtility.hotControl != 0;
			if (_changed && Waiting() == null && !(dragging && _nextExportSeconds > SlowExportSeconds)) { Export(); }
			Draw();
		}

		// The library -----------------------------------------------------------------------------

		// The folder that builds the library, or null if the package isn't in a checkout.
		private static string NativeFolder()
		{
			var checkout = ExportMesh.Checkout();
			return checkout != null ? Path.Combine(checkout, "unity_exporter", "native") : null;
		}

		// Loads the library, or the one built since in its place.
		private void LoadLibrary()
		{
			double now = EditorApplication.timeSinceStartup;
			if (_libraryChecked != 0.0 && now - _libraryChecked < LibraryCheckSeconds) return;
			_libraryChecked = now;
			var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(LiveView).Assembly);
			var path = Path.Combine(package.resolvedPath, "Native~", SR.LibraryFile.Name("sr_view"));
			if (!File.Exists(path))
			{
				if (_native == null)
				{
					_libraryError = NativeFolder() != null ? "The live view's library isn't built yet."
						: "This package came without the live view's library: use one that unity_exporter/native/package.sh made, or a checkout of sr_backbuffer.";
				}
				return;
			}
			var built = File.GetLastWriteTimeUtc(path);
			if (built == _libraryTime) return;
			_libraryTime = built;
			_native?.Dispose();
			_native = null;
			_libraryError = null;
			try { _native = new NativeView(path); }
			catch (IOException e)
			{
				_libraryError = $"The live view's library can't be loaded: {e.Message}";
				Repaint();
				return;
			}
			_libraryOld = LibraryIsOld();
			if (_pack != null) { _refused = _native.Load(_pack); }
			_redraw = true;
		}

		// Whether anything that the library is built from is newer than it.
		private bool LibraryIsOld()
		{
			var folder = NativeFolder();
			if (_native == null || folder == null) return false;
			var sources = new List<string>(Directory.GetFiles(folder, "*.[ch]"));
			foreach (var library in Directory.GetDirectories(Path.Combine(folder, "..", "..", "lib"))) { sources.AddRange(Directory.GetFiles(library, "*.h")); }
			return sources.Exists(source => File.GetLastWriteTimeUtc(source) > _libraryTime);
		}

		private void BuildLibrary()
		{
			EditorUtility.DisplayProgressBar("SR Live View", "Building the live view's library and the C# bindings'", 0.5f);
			try
			{
#if UNITY_EDITOR_WIN
				// cmd takes off the outer quotes.
				var (shell, arguments) = ("cmd.exe", $"/c \"\"{Path.Combine(NativeFolder(), "build.bat")}\"\"");
#else
				var (shell, arguments) = ("/bin/bash", $"\"{Path.Combine(NativeFolder(), "build.sh")}\"");
#endif
				var start = new ProcessStartInfo(shell, arguments) { UseShellExecute = false, RedirectStandardError = true };
				using var build = Process.Start(start);
				var errors = build.StandardError.ReadToEnd();
				build.WaitForExit();
				if (build.ExitCode != 0) { Debug.LogError($"The libraries don't build:\n{errors}"); }
				_libraryChecked = 0.0;
				SR.Library.ReloadIfRebuilt();
				PackImporter.ImportIfRebuilt();
			}
			finally
			{
				EditorUtility.ClearProgressBar();
			}
		}

		// The export ------------------------------------------------------------------------------

		// Keeps an export's warnings and errors for the window, not the Console, which each edit would
		// fill.
		private sealed class Log : ILogHandler
		{
			private readonly List<(LogType, string, UnityEngine.Object)> _messages;
			public Log(List<(LogType, string, UnityEngine.Object)> messages) => _messages = messages;
			public void LogFormat(LogType type, UnityEngine.Object context, string format, params object[] args)
			{
				if (type != LogType.Log) { _messages.Add((type, string.Format(format, args), context)); }
			}
			public void LogException(Exception e, UnityEngine.Object context) => _messages.Add((LogType.Exception, e.ToString(), context));
		}

		// Exports what is open, and loads it. If either fails, the last pack stays, and is drawn on.
		private void Export()
		{
			var stage = PrefabStageUtility.GetCurrentPrefabStage();
			var prefab = stage != null ? stage.prefabContentsRoot : null;
			_changed = false;
			_refused = null;
			_messages.Clear();
			_unreadable.Clear();
			var clock = Stopwatch.StartNew();
			var stripping = MeshExporter.StrippingSeconds;
			var log = Debug.unityLogger.logHandler;
			Debug.unityLogger.logHandler = new Log(_messages);
			try
			{
				var (pack, cameraName) = ExportMesh.PackOfOpen(prefab, mesh =>
				{
					if (clock.Elapsed.TotalSeconds < LongExportSeconds) return;
					if (EditorUtility.DisplayCancelableProgressBar("SR Live View", $"Stripping meshes, once each: '{mesh}'", 0.5f)) { throw new OperationCanceledException("Cancelled. Refresh exports it again."); }
				});
				_refused = _native.Load(pack);
				if (_refused == null)
				{
					_pack = pack;
					_cameraName = cameraName;
					// A pack leaves a prefab's root at the origin, wherever Prefab Mode shows it.
					_origin = prefab != null ? prefab.transform.localPosition : Vector3.zero;
				}
			}
			catch (Exception e)
			{
				// What the exporter refuses is an InvalidOperationException whose message says why.
				_refused = e is InvalidOperationException || e is OperationCanceledException ? e.Message : e.ToString();
				var textures = new HashSet<Texture2D>();
				var roots = prefab != null ? new[] { prefab } : UnityEngine.SceneManagement.SceneManager.GetActiveScene().GetRootGameObjects();
				foreach (var root in roots) { ExportMesh.AddTexturesUnder(root, textures); }
				_unreadable = MeshExporter.UnreadableTextures(textures).importers;
			}
			finally
			{
				Debug.unityLogger.logHandler = log;
			}
			_exportSeconds = clock.Elapsed.TotalSeconds;
			if (_exportSeconds >= LongExportSeconds) { EditorUtility.ClearProgressBar(); }
			_nextExportSeconds = _exportSeconds - (MeshExporter.StrippingSeconds - stripping);
			_redraw = true;
		}

		// The drawing -----------------------------------------------------------------------------

		// The Scene view's camera as sr_view_camera_t, or null if there is no Scene view. The library's
		// cameras look down -z of a right-handed world: Unity's, with z turned over.
		private int[] SceneViewCamera()
		{
			var view = SceneView.lastActiveSceneView;
			if (view == null || view.camera == null) return null;
			static int Fixed(float value) => (int)Mathf.Clamp(Mathf.Round(value * 4096.0f), -2147483000.0f, 2147483000.0f);

			bool flat = view.camera.orthographic;
			var place = view.camera.transform;
			var position = place.position - _origin;
			float near, far;
			if (flat)
			{
				// A flat z-buffer's steps are a 65536th of the depth it spans: enough of it each side of
				// what the view turns about, not all that Unity's camera spans.
				near = 0.0f;
				far = 4.0f * Mathf.Max(view.cameraDistance, 1.0f);
				position = view.pivot - _origin - place.forward * (far / 2.0f);
			}
			else
			{
				// Depths are finer the farther the near plane is, so it is as far as the game's, not as near
				// as the Scene view's, which would show triangles fighting that a board wouldn't.
				var own = Camera.main;
				near = Mathf.Max(Mathf.Min(own != null ? own.nearClipPlane : 0.3f, view.cameraDistance / 10.0f), 1.0f / 128.0f);
				far = near + 1000.0f;
			}
			var mirror = Matrix4x4.Scale(new Vector3(1.0f, 1.0f, -1.0f));
			var m = mirror * Matrix4x4.TRS(position, place.rotation, Vector3.one) * mirror;
			return new[]
			{
				Fixed(m.m00), Fixed(m.m01), Fixed(m.m02),
				Fixed(m.m10), Fixed(m.m11), Fixed(m.m12),
				Fixed(m.m20), Fixed(m.m21), Fixed(m.m22),
				Fixed(m.m03), Fixed(m.m13), Fixed(m.m23),
				flat ? 0 : Fixed(view.camera.fieldOfView),
				flat ? Fixed(2.0f * view.camera.orthographicSize) : 0,
				Fixed(near), Fixed(far),
				// As the Scene view shows it, which is never in an orthographic view.
				!flat && view.sceneViewState.fogEnabled ? 1 : 0,
			};
		}

		// Draws the pack if there is something new to see.
		private void Draw()
		{
			if (_pack == null) return;
			double now = EditorApplication.timeSinceStartup;
			bool next = animating && now - _drawn >= AnimatingFrameSeconds;
			var camera = sceneCamera && _native.HasCamera ? null : SceneViewCamera();
			if (!_redraw && !next && Same(camera, _camera)) return;

			var (width, height) = SizeOf(Screens[screen]);
			if (_texture == null || _texture.width != width || _texture.height != height)
			{
				DestroyImmediate(_texture);
				_texture = new Texture2D(width, height, TextureFormat.BGRA32, false) { filterMode = FilterMode.Point, hideFlags = HideFlags.HideAndDontSave };
				_pixels = new uint[width * height];
			}
			string wrong = null;
			if (next)
			{
				// No more than a tenth of a second, as after the editor was busy.
				wrong = _native.Advance((int)(Math.Min(now - _drawn, 0.1) * 4096.0));
			}
			wrong ??= _native.Draw(width, height, camera, _pixels);
			if (wrong == null)
			{
				_texture.SetPixelData(_pixels, 0);
				_texture.Apply(false);
			}
			else { _refused = wrong; }
			_camera = camera;
			if (next || !animating) { _drawn = now; }
			_redraw = false;
			Repaint();
		}

		private static bool Same(int[] a, int[] b) => a == null || b == null ? a == b : a.AsSpan().SequenceEqual(b);

		// The window ------------------------------------------------------------------------------

		private void OnGUI()
		{
			Toolbar();
			if (_native == null || _libraryOld)
			{
				EditorGUILayout.HelpBox(_native == null ? _libraryError ?? "" : "The library's sources have changed since the live view's was built.", MessageType.Info);
				if (NativeFolder() != null && GUILayout.Button("Build It")) { BuildLibrary(); }
			}
			var waiting = Waiting();
			if (waiting != null) { EditorGUILayout.HelpBox(waiting, MessageType.Info); }
			Picture(GUILayoutUtility.GetRect(0.0f, 0.0f, GUILayout.ExpandWidth(true), GUILayout.ExpandHeight(true)));
			Messages();
		}

		private (int width, int height) SizeOf((string, int longer, int shorter) of) => portrait ? (of.shorter, of.longer) : (of.longer, of.shorter);

		private string NameOf((string name, int, int) of)
		{
			var (width, height) = SizeOf(of);
			return $"{width} x {height}, {of.name}";
		}

		private GenericMenu ScreenMenu()
		{
			var menu = new GenericMenu();
			for (int i = 0; i < Screens.Length; ++i)
			{
				int chosen = i;
				menu.AddItem(new GUIContent(NameOf(Screens[i])), i == screen, () =>
				{
					screen = chosen;
					_redraw = true;
				});
			}
			menu.AddSeparator("");
			menu.AddItem(new GUIContent("Portrait"), portrait, () =>
			{
				portrait = !portrait;
				_redraw = true;
			});
			return menu;
		}

		private void Toolbar()
		{
			using var bar = new EditorGUILayout.HorizontalScope(EditorStyles.toolbar);
			var shown = new GUIContent(NameOf(Screens[screen]), "The board's screen, and which way round it is");
			var place = GUILayoutUtility.GetRect(shown, EditorStyles.toolbarPopup, GUILayout.Width(230.0f));
			if (EditorGUI.DropdownButton(place, shown, FocusType.Passive, EditorStyles.toolbarPopup)) { ScreenMenu().DropDown(place); }
			using (var change = new EditorGUI.ChangeCheckScope())
			{
				// What was chosen is kept while what is open has no camera, as a prefab.
				bool either = _native != null && _cameraName != null;
				using (new EditorGUI.DisabledScope(!either))
				{
					int camera = EditorGUILayout.Popup(either && sceneCamera ? 1 : 0, either ? new[] { "Scene View Camera", _cameraName } : new[] { "Scene View Camera" }, EditorStyles.toolbarPopup, GUILayout.Width(140.0f));
					if (either) { sceneCamera = camera == 1; }
				}
				if (change.changed) { _redraw = true; }
			}
			using (var change = new EditorGUI.ChangeCheckScope())
			{
				animating = GUILayout.Toggle(animating, new GUIContent("Animate", "Play the animations and particles, or hold them at their start"), EditorStyles.toolbarButton);
				if (change.changed && _native != null)
				{
					_drawn = EditorApplication.timeSinceStartup;
					if (!animating) { _refused = _native.Restart(); }
					_redraw = true;
				}
			}
			if (GUILayout.Button(new GUIContent("Refresh", "Export again, as after a script moved something without Undo"), EditorStyles.toolbarButton)) { _changed = true; }
			GUILayout.FlexibleSpace();
			if (_pack != null) { GUILayout.Label($"{_pack.Length:N0} bytes, {_exportSeconds * 1000.0:F0} ms", EditorStyles.miniLabel); }
		}

		// The picture in the middle of area, each of its pixels a whole number of the screen's if there is
		// room, and dimmed if it isn't what is open.
		private void Picture(Rect area)
		{
			if (Event.current.type != EventType.Repaint || _texture == null) return;
			float points = EditorGUIUtility.pixelsPerPoint;
			float scale = Mathf.Min(area.width / _texture.width, area.height / _texture.height) * points;
			if (scale >= 1.0f) { scale = Mathf.Floor(scale); }
			var size = new Vector2(_texture.width, _texture.height) * scale / points;
			var corner = area.center - size / 2.0f;
			corner = new Vector2(Mathf.Round(corner.x * points), Mathf.Round(corner.y * points)) / points;
			var color = GUI.color;
			if (_refused != null) { GUI.color = new Color(0.4f, 0.4f, 0.4f); }
			GUI.DrawTexture(new Rect(corner, size), _texture, ScaleMode.StretchToFill, false);
			GUI.color = color;
		}

		// Why the last export failed, and what it warned of. A click on a warning finds what it is of.
		private void Messages()
		{
			if (_refused != null) { EditorGUILayout.HelpBox(_refused, MessageType.Error); }
			if (_unreadable.Count > 0 && GUILayout.Button(_unreadable.Count == 1 ? $"Turn On Read/Write for {Path.GetFileName(_unreadable[0].assetPath)}" : $"Turn On Read/Write for {_unreadable.Count} Textures"))
			{
				var importers = _unreadable;
				_unreadable = new List<TextureImporter>();
				MeshExporter.TurnOnReadWrite(importers);
				GUIUtility.ExitGUI();
			}
			if (_messages.Count == 0) return;
			_scroll = EditorGUILayout.BeginScrollView(_scroll, GUILayout.MaxHeight(Mathf.Min(44.0f * _messages.Count, position.height / 3.0f)));
			foreach (var (type, text, context) in _messages)
			{
				EditorGUILayout.HelpBox(text, type == LogType.Warning ? MessageType.Warning : MessageType.Error);
				if (context != null && Event.current.type == EventType.MouseDown && GUILayoutUtility.GetLastRect().Contains(Event.current.mousePosition)) { EditorGUIUtility.PingObject(context); }
			}
			EditorGUILayout.EndScrollView();
		}
	}
}
