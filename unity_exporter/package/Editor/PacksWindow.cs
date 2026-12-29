using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// Window > SR > Packs: the packs exported from this project (Packs), one at a time, to change and to export again.
	/// Assets > SR > Export Pack... opens it with what is selected as a new one.
	/// </summary>
	public sealed class PacksWindow : EditorWindow
	{
		private const string Title = "SR Packs";

		// Kept through script reloads and with the editor's layout.
		[SerializeField] private int shown = 0;
		[NonSerialized] private SerializedObject _packs;
		[NonSerialized] private Vector2 _scroll;
		[NonSerialized] private int _unfolded = -1;			// The pack whose list of assets was last unfolded, as Unity starts one folded.

		// The menus -------------------------------------------------------------------------------

		[MenuItem("Window/SR/Packs")]
		private static void Open() => GetWindow<PacksWindow>(Title);

		[MenuItem("Assets/SR/Export Pack...", true)]
		private static bool ExportPackValidate() => ExportMesh.SelectedPackAssets().Count > 0;

		[MenuItem("Assets/SR/Export Pack...", false, 30)]
		private static void ExportPack() => GetWindow<PacksWindow>(Title).shown = Packs.instance.Add(ExportMesh.SelectedPackAssets());

		[MenuItem("Assets/SR/Export Pack Again", true)]
		private static bool ExportPackAgainValidate() => Packs.instance.Last() != null;

		// The pack that was exported last, whatever is selected, with no dialog unless something is wrong.
		[MenuItem("Assets/SR/Export Pack Again", false, 31)]
		private static void ExportPackAgain() => Packs.instance.Export(Packs.instance.Last());

		// The window ------------------------------------------------------------------------------

		private void OnEnable() => minSize = new Vector2(320.0f, 200.0f);

		private void OnGUI()
		{
			var packs = Packs.instance;
			if (packs.packs.Count == 0)
			{
				EditorGUILayout.HelpBox("No packs yet. Select prefabs, models, scenes or sprites in the Project window, right-click them and choose SR > Export Pack...", MessageType.Info);
				return;
			}
			if (_packs == null || _packs.targetObject != packs) { _packs = new SerializedObject(packs); }
			_packs.Update();
			shown = Mathf.Clamp(shown, 0, packs.packs.Count - 1);
			Toolbar();
			FileRow();
			using (var change = new EditorGUI.ChangeCheckScope())
			{
				Settings(_packs.FindProperty(nameof(Packs.packs)).GetArrayElementAtIndex(shown));
				// Both, in case the list applied a change by itself.
				if (_packs.ApplyModifiedPropertiesWithoutUndo() | change.changed) { packs.Keep(); }
			}
			ExportButton();
		}

		// Applying a property makes the packs anew, so none is kept from before.
		private Packs.Pack Shown => Packs.instance.packs[shown];

		private static string NameOf(Packs.Pack pack) => pack.file.Length > 0 ? Path.GetFileNameWithoutExtension(pack.file) : "New Pack";

		private static string[] PartsOf(string file) => file.Split('/', '\\');

		// A pack's name in the menu. If others have the same, as from two checkouts, their folders follow, from
		// where they part. A slash would make a submenu.
		private static string LabelOf(Packs.Pack pack)
		{
			var name = NameOf(pack);
			var parts = PartsOf(pack.file);
			var others = Packs.instance.packs.Where(other => other != pack && NameOf(other) == name).Select(other => PartsOf(other.file)).ToList();
			if (others.Count == 0) return name;
			int same = 0;
			while (same < parts.Length - 1 && others.TrueForAll(other => same < other.Length && other[same] == parts[same])) { ++same; }
			return $"{name} ({string.Join(" \u2215 ", parts.Skip(same).Take(parts.Length - 1 - same))})";
		}

		// As much of the end of a file's path as fits in width, as its end tells packs apart.
		private static string EndOf(string file, float width)
		{
			var parts = PartsOf(file);
			var end = file;
			for (int skipped = 1; skipped < parts.Length && EditorStyles.label.CalcSize(new GUIContent(end)).x > width; ++skipped) { end = ".../" + string.Join("/", parts.Skip(skipped)); }
			return end;
		}

		private void Toolbar()
		{
			using var bar = new EditorGUILayout.HorizontalScope(EditorStyles.toolbar);
			shown = EditorGUILayout.Popup(shown, Packs.instance.packs.ConvertAll(LabelOf).ToArray(), EditorStyles.toolbarPopup);
			if (GUILayout.Button(new GUIContent("Remove", "Take the pack off this list. Its files stay."), EditorStyles.toolbarButton, GUILayout.ExpandWidth(false)) &&
				EditorUtility.DisplayDialog("Remove Pack", $"Take '{NameOf(Shown)}' off the list, with its settings? Its files stay.", "Remove", "Cancel"))
			{
				Packs.instance.packs.RemoveAt(shown);
				Packs.instance.Keep();
				GUIUtility.ExitGUI();
			}
		}

		private void FileRow()
		{
			using var row = new EditorGUILayout.HorizontalScope();
			const float Label = 40.0f, Choose = 28.0f, Gaps = 16.0f;
			var file = Shown.file;
			GUILayout.Label("File", GUILayout.Width(Label));
			GUILayout.Label(new GUIContent(file.Length > 0 ? EndOf(file, position.width - Label - Choose - Gaps) : "Chosen when it is exported", file), GUILayout.MinWidth(0.0f), GUILayout.ExpandWidth(true));
			if (GUILayout.Button(new GUIContent("...", "Choose the file"), GUILayout.Width(Choose)))
			{
				ChooseFile();
				GUIUtility.ExitGUI();
			}
		}

		private void Settings(SerializedProperty pack)
		{
			using (var view = new EditorGUILayout.ScrollViewScope(_scroll))
			{
				_scroll = view.scrollPosition;
				var assets = pack.FindPropertyRelative(nameof(Packs.Pack.assets));
				if (_unfolded != shown)
				{
					assets.isExpanded = true;
					_unfolded = shown;
				}
				EditorGUILayout.PropertyField(assets, true);
			}
			Tick(pack.FindPropertyRelative(nameof(Packs.Pack.flatten)), "Each prefab as one mesh (no scene graph)", "For a game without a scene graph. Scenes are left out.");
			Tick(pack.FindPropertyRelative(nameof(Packs.Pack.names)), "Keep names (for pack_viewer)", "Holds the names of its assets and nodes, which pack_viewer shows and a game doesn't need, and keeps every GameObject as a node.");
		}

		private static void Tick(SerializedProperty property, string label, string tooltip) => property.boolValue = EditorGUILayout.ToggleLeft(new GUIContent(label, tooltip), property.boolValue);

		private void ExportButton()
		{
			var pack = Shown;
			var problem = Packs.Problem(pack);
			if (problem != null) { EditorGUILayout.HelpBox(problem, MessageType.Warning); }
			else if (pack.flatten && pack.assets.Exists(asset => asset is SceneAsset))
			{
				EditorGUILayout.HelpBox($"Left out, as a scene can't be one mesh: {string.Join(", ", pack.assets.Where(asset => asset is SceneAsset).Select(asset => asset.name))}", MessageType.Info);
			}
			using var disabled = new EditorGUI.DisabledScope(problem != null);
			if (GUILayout.Button(pack.file.Length > 0 ? "Export" : "Export..."))
			{
				if (pack.file.Length > 0 || ChooseFile()) { Packs.instance.Export(Shown); }
				GUIUtility.ExitGUI();
			}
		}

		// Returns whether one was chosen. A new pack starts in the folder of the last one exported.
		private bool ChooseFile()
		{
			var packs = Packs.instance;
			var pack = Shown;
			var near = pack.file.Length > 0 ? pack.file : packs.last;
			var file = EditorUtility.SaveFilePanel("Export Pack", near.Length > 0 ? Path.GetDirectoryName(near) : "", pack.file.Length > 0 ? NameOf(pack) : "assets", "srpack");
			if (string.IsNullOrEmpty(file)) return false;
			packs.SetFile(pack, file);
			shown = packs.packs.IndexOf(pack);
			return true;
		}
	}
}
