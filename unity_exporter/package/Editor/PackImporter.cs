namespace SR.Editor
{
	using System;
	using System.IO;
	using UnityEditor;
	using UnityEditor.AssetImporters;
	using UnityEngine;

	/// <summary>
	/// Imports a .srpack file, which Assets > SR > Export Pack... writes, as an SR.Pack, with a picture of what is
	/// in it as its icon. Unity keeps the picture with the rest of the import, in the project's Library folder, and
	/// makes it again only when the pack or the library changes.
	/// </summary>
	[ScriptedImporter(2, "srpack")]
	internal sealed class PackImporter : ScriptedImporter
	{
		/// <summary>How many pixels a thumbnail has each way. Unity keeps them all.</summary>
		internal const int ThumbnailSize = 256;

		public override void OnImportAsset(AssetImportContext context)
		{
			context.DependsOnCustomDependency(LibraryDependency);
			var bytes = File.ReadAllBytes(context.assetPath);
			var pack = SR.Pack.Of(bytes);
			Texture2D thumbnail = null;
			// Without the library, whatever uses the pack says so.
			if (SR.Library.exists)
			{
				try { thumbnail = ThumbnailOf(bytes, context); }
				catch (InvalidDataException e) { context.LogImportError(e.Message); }
				catch (IOException e) { context.LogImportWarning(e.Message); }
			}
			context.AddObjectToAsset("pack", pack, thumbnail);
			context.SetMainObject(pack);
		}

		// Loads a pack, which throws if it is damaged, and draws its picture, or returns null if there is none.
		private static Texture2D ThumbnailOf(byte[] bytes, AssetImportContext context)
		{
			var assets = SR.Assets.Load(bytes);
			try
			{
				var pixels = PackPicture.Draw(assets, ThumbnailSize);
				if (pixels == null) return null;
				var thumbnail = new Texture2D(ThumbnailSize, ThumbnailSize, TextureFormat.RGBA32, false);
				thumbnail.SetPixels32(pixels);
				thumbnail.Apply(false);
				return thumbnail;
			}
			catch (Exception e)
			{
				// The pack loads, so it is of use without one.
				context.LogImportWarning($"The pack's thumbnail can't be drawn: {e.Message}");
				return null;
			}
			finally { assets.Dispose(); }
		}

		// The library -----------------------------------------------------------------------------

		// What Unity compares to tell whether packs must be imported again: the library's name, which is
		// its pixel format's, and when it was built.
		private const string LibraryDependency = "SrBackbuffer/Library";

		// The same, as it was last given to Unity: kept through script reloads, until Unity quits.
		private const string LibraryKey = "SrBackbuffer.PackImporter.Library";

		[InitializeOnLoadMethod]
		private static void WatchLibrary()
		{
			if (AssetDatabase.IsAssetImportWorkerProcess()) return;
			ImportIfRebuilt();
			EditorApplication.focusChanged += focused =>
			{
				if (focused && !EditorApplication.isPlayingOrWillChangePlaymode) { ImportIfRebuilt(); }
			};
		}

		/// <summary>
		/// Has Unity import the packs again if the library is another than they were imported with, as when it is
		/// built for the first time. One that is rebuilt while it is loaded counts once the scripts are reloaded.
		/// </summary>
		internal static void ImportIfRebuilt()
		{
			var library = $"{SR.Library.Development} {SR.Library.built.Ticks}";
			var last = SessionState.GetString(LibraryKey, "");
			if (library == last) return;
			SessionState.SetString(LibraryKey, library);
			AssetDatabase.RegisterCustomDependency(LibraryDependency, Hash128.Compute(library));
			// Unity looks for changes by itself as it starts.
			if (last.Length > 0) { EditorApplication.delayCall += AssetDatabase.Refresh; }
		}
	}
}
