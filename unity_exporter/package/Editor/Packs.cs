using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;
using Object = UnityEngine.Object;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// The packs exported from this project, each with its assets, its file and its settings, as PacksWindow shows
	/// them. They are kept with the user's settings, not the project's, as their files are in the user's own checkouts.
	/// </summary>
	[FilePath("UserSettings/SrBackbuffer.Packs.asset", FilePathAttribute.Location.ProjectFolder)]
	internal sealed class Packs : ScriptableSingleton<Packs>
	{
		[Serializable]
		internal sealed class Pack
		{
			/// <summary>The .srpack file, which no other pack has: "" until it is chosen.</summary>
			public string file = "";
			/// <summary>What it is made of (ExportMesh.IsPackAsset), in any order.</summary>
			public List<Object> assets = new ();
			/// <summary>Whether each prefab and model is one mesh, for a game without a scene graph. Scenes are left out.</summary>
			public bool flatten = false;
			/// <summary>Whether it holds the names of its ids, and every GameObject as a node (ExportMesh.PackOf).</summary>
			public bool names = false;
		}

		public List<Pack> packs = new ();

		/// <summary>The file of the pack that was exported last, or "".</summary>
		public string last = "";

		/// <summary>The pack that was exported last, or null.</summary>
		public Pack Last() => last.Length > 0 ? packs.Find(pack => pack.file == last) : null;

		/// <summary>Writes them to their file.</summary>
		public void Keep() => Save(true);

		/// <summary>Adds a pack of assets that has no file yet, in place of one that never got its own, and returns its index.</summary>
		public int Add(List<Object> assets)
		{
			packs.RemoveAll(pack => pack.file.Length == 0);
			packs.Add(new Pack { assets = assets });
			Keep();
			return packs.Count - 1;
		}

		/// <summary>Gives a pack its file. One that had that file is forgotten, as its next export would write over this one's.</summary>
		public void SetFile(Pack pack, string file)
		{
			packs.RemoveAll(other => other != pack && other.file == file);
			if (last.Length > 0 && last == pack.file) { last = file; }
			pack.file = file;
			Keep();
		}

		/// <summary>Why a pack can't be exported as it is, or null.</summary>
		public static string Problem(Pack pack)
		{
			if (pack.assets.Count == 0) return "It has no assets. Drag them onto the list from the Project window.";
			int missing = pack.assets.FindAll(asset => asset == null).Count;
			if (missing > 0) return $"{missing} of its {pack.assets.Count} assets are missing.";
			var other = pack.assets.Find(asset => !ExportMesh.IsPackAsset(asset));
			if (other != null) return $"'{other.name}' can't go in a pack, which takes prefabs, models, scenes, sprites, sprite textures and sprite atlases.";
			if (pack.flatten && pack.assets.TrueForAll(asset => asset is SceneAsset)) return "It has only scenes, which can't be one mesh.";
			if (pack.file.Length > 0 && !Directory.Exists(Path.GetDirectoryName(pack.file))) return $"Its file's folder is gone: {Path.GetDirectoryName(pack.file)}";
			return null;
		}

		/// <summary>Exports a pack into its file, or says in a dialog why it can't.</summary>
		public void Export(Pack pack)
		{
			const string title = "Export Pack";
			var problem = Problem(pack);
			if (problem != null)
			{
				EditorUtility.DisplayDialog(title, $"{Path.GetFileName(pack.file)} wasn't exported. {problem}\n\nIts settings are in Window > SR > Packs.", "OK");
				return;
			}
			last = pack.file;
			Keep();
			ExportMesh.WritePack(title, pack.assets, pack.flatten, pack.names, pack.file);
		}
	}
}
