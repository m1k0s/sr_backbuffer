using System.IO;
using UnityEditor.AssetImporters;

namespace SrBackbuffer.Editor
{
	/// <summary>Imports a .srpack file, which Assets > Export Asset Pack... writes, as an SR.Pack.</summary>
	[ScriptedImporter(1, "srpack")]
	internal sealed class PackImporter : ScriptedImporter
	{
		public override void OnImportAsset(AssetImportContext context)
		{
			var bytes = File.ReadAllBytes(context.assetPath);
			var pack = SR.Pack.Of(bytes);
			context.AddObjectToAsset("pack", pack);
			context.SetMainObject(pack);
			// Without the library, whatever uses the pack says so.
			if (SR.Library.path == null || !File.Exists(SR.Library.path)) { return; }
			try { SR.Assets.Load(bytes).Dispose(); }
			catch (InvalidDataException e) { context.LogImportError(e.Message, pack); }
		}
	}
}
