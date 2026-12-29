using System;
using System.IO;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine;

namespace SrBackbuffer.Editor
{
	/// <summary>The inspector of a .srpack file: what is in it (PackContents), and its thumbnail as the preview.</summary>
	[CustomEditor(typeof(PackImporter))]
	internal sealed class PackImporterEditor : ScriptedImporterEditor
	{
		private const string OpenKey = "SrBackbuffer.PackImporterEditor.";

		private PackContents _contents;
		private long _size;
		private string _problem;		// Why there are no contents, or null.
		private Hash128 _shown;			// The import that they are of.

		// There are no settings to apply, and the SR.Pack itself has nothing to show.
		protected override bool needsApplyRevert => false;
		public override bool showImportedObject => false;
		protected override bool useAssetDrawPreview => false;

		private string path => ((AssetImporter)target).assetPath;

		public override void OnEnable()
		{
			base.OnEnable();
			Read();
		}

		private void Read()
		{
			_shown = AssetDatabase.GetAssetDependencyHash(path);
			_contents = null;
			_problem = null;
			try
			{
				var bytes = File.ReadAllBytes(path);
				_size = bytes.Length;
				if (!SR.Library.exists)
				{
					_problem = Application.platform == RuntimePlatform.OSXEditor
						? "What is in the pack can't be shown without the library, which isn't built: press Build It in Window > SR Live View."
						: "What is in the pack can be shown only in the Mac's editor so far.";
					return;
				}
				var pack = SR.Assets.Load(bytes);
				try { _contents = new PackContents(pack, ExportMesh.NamesOf(path)); }
				finally { pack.Dispose(); }
			}
			catch (Exception e) when (e is IOException || e is InvalidDataException || e is SR.AssertException) { _problem = e.Message; }
		}

		public override void OnInspectorGUI()
		{
			// Imported again since.
			if (_shown != AssetDatabase.GetAssetDependencyHash(path)) { Read(); }
			EditorGUILayout.LabelField("Size", EditorUtility.FormatBytes(_size));
			if (_problem != null) { EditorGUILayout.HelpBox(_problem, MessageType.Warning); }
			if (_contents == null) return;
			foreach (var group in _contents.groups) { Show(group); }
		}

		private static void Show(PackContents.Group group)
		{
			// Which types are open is kept until Unity quits, for every pack.
			var key = OpenKey + group.title;
			bool open = SessionState.GetBool(key, true);
			bool opened = EditorGUILayout.BeginFoldoutHeaderGroup(open, $"{group.title} ({group.items.Count})");
			if (opened != open) { SessionState.SetBool(key, opened); }
			if (opened)
			{
				using var indent = new EditorGUI.IndentLevelScope();
				foreach (var item in group.items) { EditorGUILayout.LabelField(new GUIContent(item.name, item.name), new GUIContent(item.details, item.details)); }
			}
			EditorGUILayout.EndFoldoutHeaderGroup();
		}

		// The preview -----------------------------------------------------------------------------

		// The one that was drawn as the pack was imported, which Unity keeps with it, or null. In place of one
		// that wasn't drawn, Unity gives the icon of any such asset, which is smaller.
		private Texture Thumbnail()
		{
			var icon = target != null ? AssetDatabase.GetCachedIcon(path) : null;
			return icon != null && icon.width == PackImporter.ThumbnailSize ? icon : null;
		}

		public override bool HasPreviewGUI() => Thumbnail() != null;

		public override void OnPreviewGUI(Rect area, GUIStyle background)
		{
			var thumbnail = Thumbnail();
			if (Event.current.type == EventType.Repaint && thumbnail != null) { GUI.DrawTexture(area, thumbnail, ScaleMode.ScaleToFit, false); }
		}
	}
}
