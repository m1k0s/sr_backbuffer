// File > Export > Export Animation Test, or without opening Unity's window:
//
//   Unity -batchmode -projectPath <project> -executeMethod Editor.ExportTest.Batch -logFile <log>
//
// builds the cases of Export Asset Pack's animation as prefabs and a scene of their instances
// (Assets/ExportTest/, remade each run, to open and play in Unity), exports them through Export Asset
// Pack's own code into <project>/anim_test/, and renders there Unity's own view of the scene at a few times, each
// animation playing its first clip, to compare with the library's view of the pack:
//
//   tools/assets/make_pack.py --view anim_test.srpack view.png anim_test_assets.h --time 0.25
//
// and make_pack.py --dump shows each hand_slot on bone 3 of its skin, and of the channels only
// the flipping texture's offset and the spot light's colour stepped.
//
// Export Asset Pack makes the same pack, byte for byte, of the folder's prefabs, its scene and
// sprites/coins.png selected together, with Export Asset Packs With Names ticked.
//
// The cases, each a prefab, and a scene of them all, whose clips' names differ:
// - walker: a skin with two clips, one looping, whose bones are no nodes;
// - bearer: a skin holding a sword, a prefab nested in it, under its hand bone, which is a node on that bone;
// - grouped: the bearer with its skeleton and then its skin in one plain group;
// - nested: the bearer with its skin under its hips, after the bones that hold the sword;
// - fan: rigid parts with no skin, turned, moved, hidden by a clip turning off a group that is
//   folded away, and faded by an SrFade on the group of a globe that is half faded at rest;
// - signs: a row whose materials move: a texture that scrolls right round, one that flips through its
//   quarters, and in a second clip through two of them, one tiled by its mesh that shrinks, a colour
//   given to both materials of one, and a pane that fades by its alpha;
// - lights: a post whose omni light changes colour and brightness and whose spot is turned off for
//   half of the clip, and, in the scene alone, the camera's rig, which zooms and moves its planes;
// - sprites: a tree, which stands on the ground and which a clip hides for a while, and a coin that bobs
//   as it turns through the 8 frames of a sheet, which the pack has whole too, as a sprite texture selected;
// - effects: a fire, added, whose rate a clip raises, and an explosion of one burst, blended, with
//   Unity's own material and its texture, which isn't readable. Their particles are where Unity's are
//   on the whole, not one by one.
//
//   Unity -batchmode -projectPath <project> -executeMethod Editor.ExportTest.BatchAtlas -logFile <log>
//
// exports sprites with empty edges and a pivot at a corner into <project>/atlas_test/ three ways: from their
// textures, from an atlas that packs them, and from a prefab that shows them while the atlas does.
// make_pack.py --view must draw each sprite alike in all three (the coins are one sheet in the first). In
// the prefab, a clip shows a pennant's 3 frames, which are a texture each, so that their sheet is the
// atlas's page: red at 0 seconds, green at 0.125, nothing at 0.25 and blue at 0.375, its pole at one place.
// It checks that a clip's sprites which one sheet can't hold are refused.
//
// It reaches the exporter through reflection, so that it compiles beside any synced exporter, and
// says so when the synced one's ExportMesh.PackOf is missing or takes other arguments. Install it by copying it into the project:
//
//   cp mesh_3d_unity_exporter/ExportTest.cs <project>/Assets/Editor/

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using UnityEditor;
using UnityEditor.Animations;
using UnityEditor.SceneManagement;
using UnityEditor.U2D;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.SceneManagement;
using Object = UnityEngine.Object;

namespace Editor
{
	public static class ExportTest
	{
		private const string Folder = "Assets/ExportTest";
		private const string Name = "anim_test";
		// make_pack.py --view's scene, two thirds as high as it is wide.
		private const int ViewWidth = 992, ViewHeight = 661;
		private static readonly float[] Times = { 0.0f, 0.25f, 0.5f };

		[MenuItem("File/Export/Export Animation Test")]
		private static void Menu()
		{
			if (!EditorSceneManager.SaveCurrentModifiedScenesIfUserWantsTo()) return;
			EditorUtility.RevealInFinder(Run());
		}

		// For -executeMethod: exits Unity, with 1 if the export failed.
		public static void Batch() { Exit(() => Run()); }

		public static void BatchAtlas() { Exit(RunAtlas); }

		private static void Exit(Action run)
		{
			try
			{
				run();
				EditorApplication.Exit(0);
			}
			catch (Exception e)
			{
				Debug.LogException(e);
				EditorApplication.Exit(1);
			}
		}

		// Exports sprites from their textures, an atlas and a prefab.
		private static void RunAtlas()
		{
			var output = Path.Combine(Path.GetDirectoryName(Application.dataPath), "atlas_test");
			Directory.CreateDirectory(output);
			if (AssetDatabase.IsValidFolder(Folder)) { AssetDatabase.DeleteAsset(Folder); }
			AssetDatabase.CreateFolder("Assets", "ExportTest");
			var packerMode = EditorSettings.spritePackerMode;
			EditorSettings.spritePackerMode = SpritePackerMode.SpriteAtlasV2;
			try
			{
				var (root, coins) = Sprites(Vector3.zero);
				var flag = SpriteTexture("flag", 20, 14, 1, 1, 24.0f, SpriteAlignment.BottomLeft, (_, x, y) =>
					x >= 2 && x < 4 ? Color.gray : x >= 4 && x < 15 && y >= 6 && y < 12 ? new Color(0.8f, y * 0.05f, 0.1f) : Color.clear);
				ShowSprite("flag", root, new Vector3(0.0f, 0.0f, 0.0f), flag, "flag");
				// A pennant whose frames differ in size, with no sprite until the clip gives it one.
				var wave = new Sprite[3];
				for (int i = 0; i < wave.Length; ++i)
				{
					var cloth = i == 0 ? Color.red : i == 1 ? Color.green : Color.blue;
					wave[i] = SpriteOf(SpriteTexture($"wave_{i}", 28 - 2 * i, 20 - i, 1, 1, 24.0f, SpriteAlignment.BottomLeft, (_, x, y) => x < 2 ? Color.gray : y >= 8 ? cloth : Color.clear), $"wave_{i}");
				}
				Group("pennant", root, new Vector3(-0.2f, 0.9f, 0.0f)).gameObject.AddComponent<SpriteRenderer>();
				Animate(root, Clip("wave", 0.5f, true, c => Show(c, "pennant", wave[0], wave[1], null, wave[2])));
				var prefab = SavePrefab(root);
				Object.DestroyImmediate(root.gameObject);
				Refuses(prefab, "sprites of several textures");
				var tree = AssetDatabase.LoadAssetAtPath<Texture2D>($"{Folder}/sprites/tree.png");
				var mixed = new GameObject("mixed").transform;
				ShowSprite("tree", mixed, Vector3.zero, tree, "tree");
				Animate(mixed, Clip("mix", 0.5f, true, c => Show(c, "tree", SpriteOf(coins, "coins_0"))));
				Refuses(SavePrefab(mixed), "pixels per unit");
				Object.DestroyImmediate(mixed.gameObject);
				var path = $"{Folder}/packed.spriteatlasv2";
				var packed = new SpriteAtlasAsset();
				packed.Add(new Object[] { AssetDatabase.LoadAssetAtPath<DefaultAsset>($"{Folder}/sprites") });
				SpriteAtlasAsset.Save(packed, path);
				AssetDatabase.ImportAsset(path);
				var importer = (SpriteAtlasImporter)AssetImporter.GetAtPath(path);
				importer.packingSettings = new SpriteAtlasPackingSettings { enableRotation = false, enableTightPacking = false, padding = 2, blockOffset = 1 };
				importer.textureSettings = new SpriteAtlasTextureSettings { readable = true, sRGB = true, filterMode = FilterMode.Point };
				var platform = importer.GetPlatformSettings("DefaultTexturePlatform");
				platform.textureCompression = TextureImporterCompression.Uncompressed;
				// First on pages with room for one of the pennant's frames.
				var size = platform.maxTextureSize;
				platform.maxTextureSize = 32;
				importer.SetPlatformSettings(platform);
				importer.SaveAndReimport();
				Refuses(prefab, "pages of sprite atlas");
				platform.maxTextureSize = size;
				importer.SetPlatformSettings(platform);
				importer.SaveAndReimport();
				File.WriteAllBytes(Path.Combine(output, "textures.srpack"), Export(new List<GameObject>(), new List<Object> { coins, flag, tree }, new List<SceneAsset>(), "textures").pack);
				File.WriteAllBytes(Path.Combine(output, "atlas.srpack"), Export(new List<GameObject>(), new List<Object> { AssetDatabase.LoadAssetAtPath<UnityEngine.U2D.SpriteAtlas>(path) }, new List<SceneAsset>(), "atlas").pack);
				File.WriteAllBytes(Path.Combine(output, "prefab.srpack"), Export(new List<GameObject> { prefab }, new List<Object>(), new List<SceneAsset>(), "prefab").pack);
			}
			finally
			{
				EditorSettings.spritePackerMode = packerMode;
			}
			Debug.Log($"ExportTest: sprites three ways, in {output}.");
		}

		// Checks that an export of prefab is refused, for a reason that says why.
		private static void Refuses(GameObject prefab, string why)
		{
			try { Export(new List<GameObject> { prefab }, new List<Object>(), new List<SceneAsset>(), "refused"); }
			catch (TargetInvocationException e) when (e.InnerException.Message.Contains(why))
			{
				Debug.Log($"ExportTest: refused, as it should be: {e.InnerException.Message}");
				return;
			}
			throw new InvalidOperationException($"ExportTest: '{prefab.name}' was exported, not refused for {why}.");
		}

		// The pack that Export Asset Pack makes, with names, and its ids header.
		private static (byte[] pack, string ids) Export(List<GameObject> prefabs, List<Object> sprites, List<SceneAsset> scenes, string name)
		{
			var packOf = typeof(ExportMesh).GetMethod("PackOf", BindingFlags.Static | BindingFlags.NonPublic);
			if (packOf == null || packOf.GetParameters().Length != 8) { throw new InvalidOperationException("ExportTest: the synced exporter's ExportMesh.PackOf isn't this ExportTest.cs's: sync the exporter of the same checkout."); }
			Action<string, float> progress = (_, _) => { };
			return ((byte[], string))packOf.Invoke(null, new object[] { "ExportTest", prefabs, sprites, scenes, false, true, name + ".srpack", progress });
		}

		// Builds, exports and renders the cases, and returns the folder written.
		private static string Run()
		{
			var output = Path.Combine(Path.GetDirectoryName(Application.dataPath), Name);
			Directory.CreateDirectory(output);
			if (AssetDatabase.IsValidFolder(Folder)) { AssetDatabase.DeleteAsset(Folder); }
			AssetDatabase.CreateFolder("Assets", "ExportTest");
			var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
			RenderSettings.ambientMode = AmbientMode.Flat;
			RenderSettings.ambientSkyColor = new Color(0.35f, 0.35f, 0.4f);

			var sword = Shape(PrimitiveType.Cube, "sword", null, new Vector3(0.0f, 0.35f, 0.0f), new Vector3(0.05f, 0.9f, 0.05f), Material("steel", new Color(0.8f, 0.8f, 0.85f)));
			_sword = SavePrefab(sword);
			Object.DestroyImmediate(sword.gameObject);

			var walker = Character("walker", new Vector3(-2.9f, 0.0f, 0.0f), false, new Color(0.3f, 0.6f, 0.9f));
			Animate(walker,
				Clip("wave", 1.0f, true, c => Rotation(c, "hips/chest/upper_arm", t => Quaternion.Euler(0.0f, 0.0f, 50.0f * Wave(t)))),
				Clip("bow", 1.0f, false, c =>
				{
					Rotation(c, "hips/chest", t => Quaternion.Euler(35.0f * t, 0.0f, 0.0f));
					Position(c, "hips", t => new Vector3(0.0f, 0.8f - 0.1f * t, 0.0f));
				}));
			var bearer = Character("bearer", new Vector3(-1.5f, 0.0f, 0.0f), true, new Color(0.9f, 0.5f, 0.3f));
			Animate(bearer, Swing("swing", "hips"), Rest("rest", "hips"));
			var grouped = Character("grouped", Vector3.zero, true, new Color(0.5f, 0.8f, 0.4f), Layout.Grouped);
			Animate(grouped, Swing("grouped_swing", "model/hips"), Rest("grouped_rest", "model/hips"));
			var nested = Character("nested", new Vector3(1.5f, 0.0f, 0.0f), true, new Color(0.8f, 0.4f, 0.8f), Layout.Nested);
			Animate(nested, Swing("nested_swing", "hips"), Rest("nested_rest", "hips"));
			var fan = Fan(new Vector3(3.1f, 0.0f, 0.0f));
			Animate(fan,
				Clip("spin", 1.0f, true, c =>
				{
					Rotation(c, "hub", t => Quaternion.Euler(0.0f, 0.0f, 360.0f * t));
					Active(c, "lamp", 0.25f, 0.75f);
					c.clip.SetCurve("glow", typeof(SrFade), "fade", Keys(c, 1, t => new[] { Mathf.Abs(1.0f - 2.0f * t) })[0]);
				}),
				Clip("stop", 0.5f, false, c =>
				{
					Rotation(c, "hub", t => Quaternion.Euler(0.0f, 0.0f, 90.0f * t));
					Position(c, "slider", t => new Vector3(-0.4f + 0.8f * t, 0.1f, 0.0f));
				}));

			var signs = Signs(new Vector3(0.0f, 2.3f, 0.0f));
			Animate(signs, Clip("show", 1.0f, true, c =>
			{
				Property(c, "scroll", "_MainTex_ST", "xyzw", t => new[] { 1.0f, 1.0f, t, 0.0f });
				Flip(c.clip, Steps(0.0f, 0.5f, 0.5f, 0.0f), Steps(0.5f, 0.5f, 0.0f, 0.0f));
				Property(c, "shrink", "_MainTex_ST", "xyzw", t => new[] { 1.0f + t, 1.0f + t, 0.25f * t, 0.0f });
				Property(c, "tint", "_Color", "rgba", t => new[] { 1.0f - t, t, 0.2f, 1.0f });
				Property(c, "pane", "_Color", "rgba", t => new[] { 0.4f, 0.6f, 1.0f, 1.0f - t });
			}), Clip("blink", 1.0f, false, c => Flip(c.clip, Steps(0.5f, 0.0f), Steps(0.0f, 0.5f))));

			var lights = Lights(new Vector3(0.0f, 0.0f, 1.2f));
			Animate(lights, Clip("glow", 1.0f, true, c =>
			{
				var color = Keys(c, 3, t => new[] { 1.0f, t, 0.0f });
				for (int i = 0; i < 3; ++i) { c.clip.SetCurve("omni", typeof(Light), "m_Color." + "rgb"[i], color[i]); }
				c.clip.SetCurve("omni", typeof(Light), "m_Intensity", Keys(c, 1, t => new[] { 4.0f * t })[0]);
				c.clip.SetCurve("spot", typeof(Light), "m_Enabled", Steps(1.0f, 1.0f, 0.0f, 0.0f));
				c.clip.SetCurve("spot", typeof(Light), "m_SpotAngle", AnimationCurve.Constant(0.0f, 1.0f, 40.0f)); // Left out, and said.
			}));

			var (sprites, coins) = Sprites(new Vector3(0.0f, 0.0f, -1.2f));
			Animate(sprites,
				Clip("bob", 1.0f, true, c =>
				{
					Position(c, "coin", t => new Vector3(0.7f, 0.5f + 0.2f * Wave(t), 0.0f));
					var turn = new Sprite[8];
					for (int i = 0; i < turn.Length; ++i) { turn[i] = SpriteOf(coins, $"coins_{i}"); }
					Show(c, "coin", turn);
				}),
				Clip("hide", 1.0f, false, c =>
				{
					Active(c, "tree", 0.25f, 0.75f);
					c.clip.SetCurve("coin", typeof(SpriteRenderer), "m_FlipX", Steps(0.0f, 1.0f)); // Left out, and said.
				}));

			var effects = Effects(new Vector3(0.0f, 0.0f, -1.5f));
			Animate(effects, Clip("flare", 1.0f, true, c =>
				c.clip.SetCurve("fire", typeof(ParticleSystem), "EmissionModule.rateOverTime.scalar", Keys(c, 1, t => new[] { 20.0f + 40.0f * Mathf.Min(t, 1.0f - t) })[0])));

			var rig = new GameObject("rig").transform;
			var camera = new GameObject("camera").AddComponent<Camera>();
			camera.transform.SetParent(rig, false);
			camera.tag = "MainCamera";
			camera.transform.position = new Vector3(0.0f, 1.1f, -8.0f);
			camera.transform.LookAt(new Vector3(0.0f, 0.9f, 0.0f));
			camera.fieldOfView = 40.0f;
			camera.clearFlags = CameraClearFlags.SolidColor;
			camera.backgroundColor = new Color(0.15f, 0.15f, 0.2f);
			Animate(rig, Clip("zoom", 1.0f, true, c =>
			{
				c.clip.SetCurve("camera", typeof(Camera), "field of view", Keys(c, 1, t => new[] { 40.0f - 40.0f * Mathf.Min(t, 1.0f - t) })[0]);
				c.clip.SetCurve("camera", typeof(Camera), "near clip plane", Keys(c, 1, t => new[] { 0.3f + t })[0]);
			}));
			var light = new GameObject("sun").AddComponent<Light>();
			light.type = LightType.Directional;
			light.transform.rotation = Quaternion.Euler(50.0f, -30.0f, 0.0f);
			var roots = new[] { walker, bearer, grouped, nested, fan, signs, lights, sprites, effects };
			var prefabs = new List<GameObject> { _sword };
			foreach (var root in roots) { prefabs.Add(SavePrefab(root)); }
			var scenePath = $"{Folder}/{Name}.unity";
			EditorSceneManager.SaveScene(scene, scenePath);

			var (pack, ids) = Export(prefabs, new List<Object> { coins }, new List<SceneAsset> { AssetDatabase.LoadAssetAtPath<SceneAsset>(scenePath) }, Name);
			File.WriteAllBytes(Path.Combine(output, Name + ".srpack"), pack);
			File.WriteAllText(Path.Combine(output, Name + "_assets.h"), ids);

			Render(camera, new List<Transform>(roots) { rig }, output);
			Debug.Log($"ExportTest: {pack.Length} bytes, and Unity's view at {string.Join(", ", Array.ConvertAll(Times, Seconds))} seconds, in {output}.");
			return output;
		}

		// The prefab of the sword that the figures hold.
		private static GameObject _sword;

		// Saves root as a prefab in Folder, of which root becomes an instance.
		private static GameObject SavePrefab(Transform root)
		{
			var prefab = PrefabUtility.SaveAsPrefabAssetAndConnect(root.gameObject, $"{Folder}/{root.name}.prefab", InteractionMode.AutomatedAction, out bool saved);
			if (!saved) { throw new InvalidOperationException($"ExportTest: the prefab '{root.name}' wasn't saved."); }
			return prefab;
		}

		// A tree and a coin, between the figures and before them, and the coin's texture: a sheet of 8 frames
		// in two rows, in which it turns.
		private static (Transform root, Texture2D coins) Sprites(Vector3 position)
		{
			AssetDatabase.CreateFolder(Folder, "sprites");
			var root = new GameObject("sprites").transform;
			var tree = SpriteTexture("tree", 16, 24, 1, 1, 24.0f, SpriteAlignment.BottomCenter, (_, x, y) =>
				y < 8 ? (x >= 6 && x < 10 ? new Color(0.5f, 0.3f, 0.1f) : Color.clear) :
				Mathf.Abs(x - 7.5f) <= (24 - y) * 0.5f ? new Color(0.1f, y % 4 < 2 ? 0.5f : 0.7f, 0.2f) : Color.clear);
			var coins = SpriteTexture("coins", 16, 16, 4, 2, 32.0f, SpriteAlignment.Center, (frame, x, y) =>
			{
				// Half a turn, so that the last frame leads to the first.
				var across = Mathf.Max(0.12f, Mathf.Abs(Mathf.Cos(Mathf.PI * frame / 8.0f)));
				var distance = new Vector2((x - 7.5f) / across, y - 7.5f).magnitude;
				return distance > 7.5f ? Color.clear : distance > 5.0f ? new Color(0.8f, 0.5f, 0.0f) : new Color(1.0f, 0.85f, 0.2f);
			});
			ShowSprite("tree", root, new Vector3(-0.7f, 0.0f, 0.0f), tree, "tree");
			ShowSprite("coin", root, new Vector3(0.7f, 0.5f, 0.0f), coins, "coins_0");
			root.position = position;
			return (root, coins);
		}

		// A fire at the left, a cone of flames that rise, shrink and fade out, and an explosion at the right,
		// a ball of puffs that fall.
		private static Transform Effects(Vector3 position)
		{
			AssetDatabase.CreateFolder(Folder, "effects");
			var root = new GameObject("effects").transform;
			root.position = position;
			var glow = new Texture2D(16, 16, TextureFormat.RGBA32, false) { name = "glow", wrapMode = TextureWrapMode.Clamp };
			for (int y = 0; y < 16; ++y)
			{
				for (int x = 0; x < 16; ++x) { glow.SetPixel(x, y, new Color(1.0f, 1.0f, 1.0f, Mathf.Clamp01(1.0f - new Vector2(x - 7.5f, y - 7.5f).magnitude / 7.5f))); }
			}
			glow.Apply();
			AssetDatabase.CreateAsset(glow, $"{Folder}/effects/glow.asset");
			var added = new Material(Shader.Find("Legacy Shaders/Particles/Additive")) { mainTexture = glow };
			AssetDatabase.CreateAsset(added, $"{Folder}/effects/glow.mat");

			var fire = System("fire", root, new Vector3(-0.35f, 0.0f, 0.0f), added);
			fire.transform.localRotation = Quaternion.Euler(-90.0f, 0.0f, 0.0f);
			var main = fire.main;
			main.startLifetime = new ParticleSystem.MinMaxCurve(0.4f, 0.8f);
			main.startSpeed = 1.0f;
			main.startSize = 0.3f;
			main.startColor = new Color(1.0f, 0.5f, 0.1f);
			var emission = fire.emission;
			emission.rateOverTime = 20.0f;
			var shape = fire.shape;
			shape.shapeType = ParticleSystemShapeType.Cone;
			shape.angle = 10.0f;
			shape.radius = 0.1f;
			var size = fire.sizeOverLifetime;
			size.enabled = true;
			size.size = new ParticleSystem.MinMaxCurve(1.0f, AnimationCurve.Linear(0.0f, 1.0f, 1.0f, 0.3f));
			FadeOut(fire);

			var explosion = System("explosion", root, new Vector3(0.35f, 0.5f, 0.0f), AssetDatabase.GetBuiltinExtraResource<Material>("Default-ParticleSystem.mat"));
			main = explosion.main;
			main.loop = false;
			main.startLifetime = 1.0f;
			main.startSpeed = 0.6f;
			main.startSize = 0.2f;
			main.gravityModifier = 0.1f;
			emission = explosion.emission;
			emission.rateOverTime = 0.0f;
			emission.SetBursts(new[] { new ParticleSystem.Burst(0.0f, 30) });
			shape = explosion.shape;
			shape.shapeType = ParticleSystemShapeType.Sphere;
			shape.radius = 0.05f;
			FadeOut(explosion);
			return root;
		}

		private static ParticleSystem System(string name, Transform parent, Vector3 position, Material material)
		{
			var system = Group(name, parent, position).gameObject.AddComponent<ParticleSystem>();
			system.Stop();
			system.useAutoRandomSeed = false;
			system.randomSeed = 1;
			system.GetComponent<ParticleSystemRenderer>().sharedMaterial = material;
			return system;
		}

		private static void FadeOut(ParticleSystem system)
		{
			var gradient = new Gradient();
			gradient.SetKeys(new[] { new GradientColorKey(Color.white, 0.0f) }, new[] { new GradientAlphaKey(1.0f, 0.0f), new GradientAlphaKey(0.0f, 1.0f) });
			var color = system.colorOverLifetime;
			color.enabled = true;
			color.color = gradient;
		}

		private static void ShowSprite(string name, Transform parent, Vector3 position, Texture2D texture, string sprite)
		{
			Group(name, parent, position).gameObject.AddComponent<SpriteRenderer>().sprite = SpriteOf(texture, sprite);
		}

		private static Sprite SpriteOf(Texture2D texture, string name)
		{
			var sprite = Array.Find(AssetDatabase.LoadAllAssetsAtPath(AssetDatabase.GetAssetPath(texture)), o => o is Sprite && o.name == name);
			if (sprite == null) { throw new InvalidOperationException($"ExportTest: '{texture.name}' has no sprite '{name}'."); }
			return (Sprite)sprite;
		}

		// A texture imported as a sprite, or as one a frame, <name>_0 and on, in rows from the top left:
		// at gives the colour of a frame's pixel, x from its left and y from its bottom.
		private static Texture2D SpriteTexture(string name, int w, int h, int columns, int rows, float pixelsPerUnit, SpriteAlignment alignment,
			Func<int, int, int, Color> at)
		{
			var drawn = new Texture2D(w * columns, h * rows, TextureFormat.RGBA32, false);
			var frames = new List<SpriteMetaData>();
			for (int frame = 0; frame < columns * rows; ++frame)
			{
				int left = frame % columns * w, bottom = (rows - 1 - frame / columns) * h;
				for (int y = 0; y < h; ++y)
				{
					for (int x = 0; x < w; ++x) { drawn.SetPixel(left + x, bottom + y, at(frame, x, y)); }
				}
				frames.Add(new SpriteMetaData { name = $"{name}_{frame}", rect = new Rect(left, bottom, w, h), alignment = (int)alignment });
			}
			var path = $"{Folder}/sprites/{name}.png";
			File.WriteAllBytes(path, drawn.EncodeToPNG());
			Object.DestroyImmediate(drawn);
			AssetDatabase.ImportAsset(path);
			var importer = (TextureImporter)AssetImporter.GetAtPath(path);
			var settings = new TextureImporterSettings();
			importer.ReadTextureSettings(settings);
			settings.textureType = TextureImporterType.Sprite;
			settings.spriteMode = (int)(frames.Count > 1 ? SpriteImportMode.Multiple : SpriteImportMode.Single);
			settings.spriteAlignment = (int)alignment;
			settings.spritePixelsPerUnit = pixelsPerUnit;
			settings.filterMode = FilterMode.Point;
			settings.mipmapEnabled = false;
			settings.readable = true;
			settings.npotScale = TextureImporterNPOTScale.None;
			importer.SetTextureSettings(settings);
			importer.textureCompression = TextureImporterCompression.Uncompressed;
#pragma warning disable 618 // Its replacement is in the 2D Sprite package, which the project may not have.
			if (frames.Count > 1) { importer.spritesheet = frames.ToArray(); }
#pragma warning restore 618
			importer.SaveAndReimport();
			return AssetDatabase.LoadAssetAtPath<Texture2D>(path);
		}

		// A wall behind the figures, with an omni and a spot light before it.
		private static Transform Lights(Vector3 position)
		{
			var root = new GameObject("lights").transform;
			root.position = position;
			var wall = GameObject.CreatePrimitive(PrimitiveType.Plane);
			wall.name = "wall";
			wall.transform.SetParent(root, false);
			wall.transform.localPosition = new Vector3(0.0f, 1.0f, 1.0f);
			wall.transform.localRotation = Quaternion.Euler(-90.0f, 0.0f, 0.0f);
			var omni = new GameObject("omni").AddComponent<Light>();
			omni.transform.SetParent(root, false);
			omni.transform.localPosition = new Vector3(-1.5f, 1.2f, -0.5f);
			omni.type = LightType.Point;
			omni.range = 6.0f;
			var spot = new GameObject("spot").AddComponent<Light>();
			spot.transform.SetParent(root, false);
			spot.transform.localPosition = new Vector3(2.0f, 1.2f, -2.0f);
			spot.type = LightType.Spot;
			spot.range = 12.0f;
			spot.spotAngle = 40.0f;
			spot.intensity = 3.0f;
			return root;
		}

		// Unity's view through camera, each of animated playing its first clip, at each of Times.
		private static void Render(Camera camera, List<Transform> animated, string output)
		{
			var target = new RenderTexture(ViewWidth, ViewHeight, 24);
			var image = new Texture2D(ViewWidth, ViewHeight, TextureFormat.RGB24, false);
			camera.targetTexture = target;
			// Without a frame of the editor's between sampling and rendering, skins would be drawn
			// as they were last skinned.
			foreach (var root in animated)
			{
				foreach (var skin in root.GetComponentsInChildren<SkinnedMeshRenderer>()) { skin.forceMatrixRecalculationPerRender = true; }
			}
			AnimationMode.StartAnimationMode();
			try
			{
				foreach (var time in Times)
				{
					AnimationMode.BeginSampling();
					foreach (var root in animated)
					{
						AnimationMode.SampleAnimationClip(root.gameObject, AnimationUtility.GetAnimationClips(root.gameObject)[0], time);
					}
					AnimationMode.EndSampling();
					foreach (var root in animated)
					{
						foreach (var system in root.GetComponentsInChildren<ParticleSystem>()) { system.Simulate(time, false, true, true); }
					}
					camera.Render();
					RenderTexture.active = target;
					image.ReadPixels(new Rect(0, 0, ViewWidth, ViewHeight), 0, 0);
					image.Apply();
					RenderTexture.active = null;
					File.WriteAllBytes(Path.Combine(output, $"unity_{Seconds(time)}.png"), image.EncodeToPNG());
				}
			}
			finally
			{
				AnimationMode.StopAnimationMode();
				camera.targetTexture = null;
				Object.DestroyImmediate(target);
				Object.DestroyImmediate(image);
			}
		}

		private static string Seconds(float time) => time.ToString("0.00", CultureInfo.InvariantCulture);

		// The clips of a figure holding a sword, whose hips are at the path hips.
		private static AnimationClip Swing(string name, string hips) => Clip(name, 1.0f, true, c =>
		{
			Rotation(c, hips + "/chest/upper_arm", t => Quaternion.Euler(0.0f, 60.0f * Wave(t), 0.0f));
			Rotation(c, hips + "/chest/upper_arm/hand", t => Quaternion.Euler(0.0f, 0.0f, 30.0f * Wave(t)));
		});

		private static AnimationClip Rest(string name, string hips) =>
			Clip(name, 0.5f, false, c => Rotation(c, hips + "/chest/upper_arm", t => Quaternion.Euler(0.0f, 0.0f, -120.0f * t)));

		// Where a figure's skin is, always after its hips in the hierarchy: beside them under the
		// root, beside them in a plain group under the root, or under them.
		private enum Layout { Beside, Grouped, Nested }

		// A figure 1.8 high, its skin rigid boxes on the bones hips, chest, upper_arm and hand, its
		// right arm held out sideways; with a sword in a hand_slot (tagged hand_right) under its hand
		// if holdsSword.
		private static Transform Character(string name, Vector3 position, bool holdsSword, Color color, Layout layout = Layout.Beside)
		{
			AssetDatabase.CreateFolder(Folder, name);
			var root = new GameObject(name).transform;
			var top = layout == Layout.Grouped ? Group("model", root, Vector3.zero) : root;
			var hips = Group("hips", top, new Vector3(0.0f, 0.8f, 0.0f));
			var chest = Group("chest", hips, new Vector3(0.0f, 0.4f, 0.0f));
			var upperArm = Group("upper_arm", chest, new Vector3(0.25f, 0.25f, 0.0f));
			var hand = Group("hand", upperArm, new Vector3(0.5f, 0.0f, 0.0f));
			var bones = new[] { hips, chest, upperArm, hand };
			var body = layout == Layout.Nested ? Group("body", hips, -hips.localPosition) : Group("body", top, Vector3.zero);

			var boxes = new Boxes();
			boxes.Add(new Vector3(-0.2f, 0.0f, -0.12f), new Vector3(0.2f, 1.0f, 0.12f), 0);
			boxes.Add(new Vector3(-0.22f, 1.0f, -0.14f), new Vector3(0.22f, 1.5f, 0.14f), 1);
			boxes.Add(new Vector3(-0.12f, 1.55f, -0.12f), new Vector3(0.12f, 1.8f, 0.12f), 1);
			boxes.Add(new Vector3(0.22f, 1.4f, -0.07f), new Vector3(0.75f, 1.5f, 0.07f), 2);
			boxes.Add(new Vector3(0.75f, 1.38f, -0.08f), new Vector3(0.9f, 1.52f, 0.08f), 3);
			var mesh = boxes.Mesh(name);
			mesh.bindposes = Array.ConvertAll(bones, b => b.worldToLocalMatrix * body.localToWorldMatrix);
			AssetDatabase.CreateAsset(mesh, $"{Folder}/{name}/body.asset");

			var skin = body.gameObject.AddComponent<SkinnedMeshRenderer>();
			skin.sharedMesh = mesh;
			skin.bones = bones;
			skin.rootBone = hips;
			skin.updateWhenOffscreen = true;
			skin.sharedMaterial = Material(name, color);
			if (holdsSword)
			{
				var slot = Group("hand_slot", hand, new Vector3(0.08f, 0.0f, 0.0f));
				slot.tag = "hand_right";
				PrefabUtility.InstantiatePrefab(_sword, slot);
			}
			root.position = position;
			return root;
		}

		// A stand with blades on a hub, a lamp group holding a bulb, and a slider, none tagged, so
		// the hub and the lamp are folded away; and a globe in a group with an SrFade, which isn't. The
		// blades differ, so each quarter turn shows.
		private static Transform Fan(Vector3 position)
		{
			AssetDatabase.CreateFolder(Folder, "fan");
			var root = new GameObject("fan").transform;
			var grey = Material("stand", new Color(0.5f, 0.5f, 0.5f));
			var red = Material("blade", new Color(0.9f, 0.2f, 0.2f));
			Shape(PrimitiveType.Cube, "stand", root, new Vector3(0.0f, 0.6f, 0.0f), new Vector3(0.1f, 1.2f, 0.1f), grey);
			var hub = Group("hub", root, new Vector3(0.0f, 1.25f, -0.08f));
			Shape(PrimitiveType.Cube, "blade_long", hub, new Vector3(0.3f, 0.0f, 0.0f), new Vector3(0.6f, 0.12f, 0.02f), red);
			Shape(PrimitiveType.Cube, "blade_short", hub, new Vector3(0.0f, 0.15f, 0.0f), new Vector3(0.12f, 0.3f, 0.02f), red);
			var lamp = Group("lamp", root, new Vector3(0.0f, 1.75f, 0.0f));
			Shape(PrimitiveType.Sphere, "bulb", lamp, Vector3.zero, Vector3.one * 0.2f, Material("bulb", new Color(1.0f, 0.9f, 0.3f)));
			Shape(PrimitiveType.Cube, "slider", root, new Vector3(-0.4f, 0.1f, 0.0f), Vector3.one * 0.2f, Material("slider", new Color(0.3f, 0.8f, 0.3f)));
			var glow = Group("glow", root, new Vector3(0.45f, 0.5f, 0.0f));
			glow.gameObject.AddComponent<SrFade>().fade = 0.5f;
			var blended = Material("globe", new Color(0.4f, 0.6f, 1.0f));
			Blend(blended);
			Shape(PrimitiveType.Sphere, "globe", glow, Vector3.zero, Vector3.one * 0.35f, blended);
			root.position = position;
			return root;
		}

		// Standard's Fade rendering mode, so that Unity's view shows a fade.
		private static void Blend(Material material)
		{
			material.SetFloat("_Mode", 2.0f);
			material.SetInt("_SrcBlend", (int)BlendMode.SrcAlpha);
			material.SetInt("_DstBlend", (int)BlendMode.OneMinusSrcAlpha);
			material.SetInt("_ZWrite", 0);
			material.EnableKeyword("_ALPHABLEND_ON");
			material.renderQueue = (int)RenderQueue.Transparent;
		}

		// Five panels in a row about position: those with a texture have quarters of red, green, blue
		// and white, with a black corner.
		private static Transform Signs(Vector3 position)
		{
			AssetDatabase.CreateFolder(Folder, "signs");
			var root = new GameObject("signs").transform;
			var texture = new Texture2D(16, 16, TextureFormat.RGBA32, false) { name = "quarters", filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Repeat };
			for (int y = 0; y < 16; ++y)
			{
				for (int x = 0; x < 16; ++x)
				{
					var color = y >= 8 ? (x < 8 ? Color.red : Color.green) : (x < 8 ? Color.blue : Color.white);
					texture.SetPixel(x, y, x < 3 && y < 3 ? Color.black : color);
				}
			}
			texture.Apply();
			AssetDatabase.CreateAsset(texture, $"{Folder}/signs/quarters.asset");
			Material Textured(string name)
			{
				var material = Material(name, Color.white);
				material.mainTexture = texture;
				return material;
			}
			Panel("scroll", root, -2.0f, 0.0f, 1.0f, Textured("scroll"));
			Panel("flip", root, -1.0f, 0.0f, 1.0f, Textured("flip"));
			Panel("shrink", root, 0.0f, -1.0f, 1.0f, Textured("shrink"));
			Panel("tint", root, 1.0f, 0.0f, 1.0f, Material("tint_left", Color.red), Material("tint_right", Color.yellow));
			var pane = Material("pane", new Color(0.4f, 0.6f, 1.0f));
			Blend(pane);
			Panel("pane", root, 2.0f, 0.0f, 1.0f, pane);
			root.position = position;
			return root;
		}

		// An upright panel 0.8 square, facing the camera, its texture coordinates from low to high,
		// divided into a column for each material.
		private static void Panel(string name, Transform parent, float x, float low, float high, params Material[] materials)
		{
			var positions = new List<Vector3>();
			var normals = new List<Vector3>();
			var texCoords = new List<Vector2>();
			var mesh = new Mesh { name = "panel_" + name, subMeshCount = materials.Length };
			for (int i = 0; i < materials.Length; ++i)
			{
				foreach (var (u, v) in new[] { (i, 0), (i, 1), (i + 1, 1), (i + 1, 0) })
				{
					var across = (float)u / materials.Length;
					positions.Add(new Vector3(0.8f * across - 0.4f, 0.8f * v, 0.0f));
					normals.Add(Vector3.back);
					texCoords.Add(new Vector2(Mathf.Lerp(low, high, across), Mathf.Lerp(low, high, v)));
				}
			}
			mesh.SetVertices(positions);
			mesh.SetNormals(normals);
			mesh.SetUVs(0, texCoords);
			for (int i = 0; i < materials.Length; ++i) { mesh.SetTriangles(new[] { 4 * i, 4 * i + 1, 4 * i + 2, 4 * i, 4 * i + 2, 4 * i + 3 }, i); }
			AssetDatabase.CreateAsset(mesh, $"{Folder}/signs/{mesh.name}.asset");
			var t = Group(name, parent, new Vector3(x, 0.0f, 0.0f));
			t.gameObject.AddComponent<MeshFilter>().sharedMesh = mesh;
			t.gameObject.AddComponent<MeshRenderer>().sharedMaterials = materials;
		}

		private static Transform Group(string name, Transform parent, Vector3 position)
		{
			var t = new GameObject(name).transform;
			t.SetParent(parent, false);
			t.localPosition = position;
			return t;
		}

		private static Transform Shape(PrimitiveType type, string name, Transform parent, Vector3 position, Vector3 scale, Material material)
		{
			var shape = GameObject.CreatePrimitive(type);
			Object.DestroyImmediate(shape.GetComponent<Collider>());
			shape.name = name;
			shape.transform.SetParent(parent, false);
			shape.transform.localPosition = position;
			shape.transform.localScale = scale;
			shape.GetComponent<MeshRenderer>().sharedMaterial = material;
			return shape.transform;
		}

		private static Material Material(string name, Color color)
		{
			var path = $"{Folder}/{name}.mat";
			var material = AssetDatabase.LoadAssetAtPath<Material>(path);
			if (material != null) return material;
			material = new Material(Shader.Find("Standard")) { color = color };
			AssetDatabase.CreateAsset(material, path);
			return material;
		}

		// Gives root an Animator playing clips, the first by default, saved beside root's meshes.
		private static void Animate(Transform root, params AnimationClip[] clips)
		{
			var folder = $"{Folder}/{root.name}";
			if (!AssetDatabase.IsValidFolder(folder)) { AssetDatabase.CreateFolder(Folder, root.name); }
			foreach (var clip in clips) { AssetDatabase.CreateAsset(clip, $"{folder}/{clip.name}.anim"); }
			var controller = AnimatorController.CreateAnimatorControllerAtPath($"{folder}/{root.name}.controller");
			foreach (var clip in clips) { controller.AddMotion(clip); }
			root.gameObject.AddComponent<Animator>().runtimeAnimatorController = controller;
		}

		private static AnimationClip Clip(string name, float length, bool loops, Action<(AnimationClip clip, float length)> curves)
		{
			var clip = new AnimationClip { name = name, frameRate = 30.0f };
			curves((clip, length));
			clip.EnsureQuaternionContinuity();
			var settings = AnimationUtility.GetAnimationClipSettings(clip);
			settings.loopTime = loops;
			AnimationUtility.SetAnimationClipSettings(clip, settings);
			return clip;
		}

		// One cycle of a sine over a clip of length 1.
		private static float Wave(float t) => Mathf.Sin(2.0f * Mathf.PI * t);

		// Linear keys of at, 16 a second, over the clip, at is given seconds over length.
		private static AnimationCurve[] Keys((AnimationClip clip, float length) c, int count, Func<float, float[]> at)
		{
			int steps = Mathf.Max(1, Mathf.RoundToInt(c.length * 16.0f));
			var curves = new AnimationCurve[count];
			for (int i = 0; i < count; ++i) { curves[i] = new AnimationCurve(); }
			for (int s = 0; s <= steps; ++s)
			{
				var time = c.length * s / steps;
				var values = at(time / c.length);
				for (int i = 0; i < count; ++i) { curves[i].AddKey(time, values[i]); }
			}
			foreach (var curve in curves)
			{
				for (int k = 0; k < curve.length; ++k)
				{
					AnimationUtility.SetKeyLeftTangentMode(curve, k, AnimationUtility.TangentMode.Linear);
					AnimationUtility.SetKeyRightTangentMode(curve, k, AnimationUtility.TangentMode.Linear);
				}
			}
			return curves;
		}

		// at is given the time as a fraction of the clip, 0 to 1.
		private static void Rotation((AnimationClip clip, float length) c, string path, Func<float, Quaternion> at)
		{
			var curves = Keys(c, 4, t => { var q = at(t); return new[] { q.x, q.y, q.z, q.w }; });
			for (int i = 0; i < 4; ++i) { c.clip.SetCurve(path, typeof(Transform), "m_LocalRotation." + "xyzw"[i], curves[i]); }
		}

		private static void Position((AnimationClip clip, float length) c, string path, Func<float, Vector3> at)
		{
			var curves = Keys(c, 3, t => { var p = at(t); return new[] { p.x, p.y, p.z }; });
			for (int i = 0; i < 3; ++i) { c.clip.SetCurve(path, typeof(Transform), "m_LocalPosition." + "xyz"[i], curves[i]); }
		}

		// Animates a property of path's materials, components naming its values.
		private static void Property((AnimationClip clip, float length) c, string path, string property, string components, Func<float, float[]> at)
		{
			var curves = Keys(c, components.Length, at);
			for (int i = 0; i < components.Length; ++i) { c.clip.SetCurve(path, typeof(MeshRenderer), $"material.{property}.{components[i]}", curves[i]); }
		}

		// A curve over a second that holds each of values in turn.
		private static AnimationCurve Steps(params float[] values)
		{
			var curve = new AnimationCurve();
			for (int i = 0; i <= values.Length; ++i)
			{
				curve.AddKey(new Keyframe((float)i / values.Length, values[Mathf.Min(i, values.Length - 1)], float.PositiveInfinity, float.PositiveInfinity));
			}
			return curve;
		}

		// Shows a quarter of the flip sign's texture at a time, its corner at u and v.
		private static void Flip(AnimationClip clip, AnimationCurve u, AnimationCurve v)
		{
			var half = AnimationCurve.Constant(0.0f, 1.0f, 0.5f);
			var curves = new[] { half, half, u, v };
			for (int i = 0; i < 4; ++i) { clip.SetCurve("flip", typeof(MeshRenderer), "material._MainTex_ST." + "xyzw"[i], curves[i]); }
		}

		// Shows each of sprites on path for as long over the clip, null for none.
		private static void Show((AnimationClip clip, float length) c, string path, params Sprite[] sprites)
		{
			var keys = new ObjectReferenceKeyframe[sprites.Length + 1];
			for (int i = 0; i < sprites.Length; ++i) { keys[i] = new ObjectReferenceKeyframe { time = c.length * i / sprites.Length, value = sprites[i] }; }
			// Unity shows a clip's last sprite for a frame of the clip.
			keys[sprites.Length] = new ObjectReferenceKeyframe { time = c.length - 1.0f / c.clip.frameRate, value = sprites[sprites.Length - 1] };
			AnimationUtility.SetObjectReferenceCurve(c.clip, EditorCurveBinding.PPtrCurve(path, typeof(SpriteRenderer), "m_Sprite"), keys);
		}

		// Turns path off from off to on, fractions of the clip.
		private static void Active((AnimationClip clip, float length) c, string path, float off, float on)
		{
			var curve = new AnimationCurve(
				new Keyframe(0.0f, 1.0f, 0.0f, float.PositiveInfinity),
				new Keyframe(off * c.length, 0.0f, float.PositiveInfinity, float.PositiveInfinity),
				new Keyframe(on * c.length, 1.0f, float.PositiveInfinity, float.PositiveInfinity),
				new Keyframe(c.length, 1.0f, float.PositiveInfinity, 0.0f));
			c.clip.SetCurve(path, typeof(GameObject), "m_IsActive", curve);
		}

		// A mesh of axis-aligned boxes, each weighted wholly to one bone.
		private sealed class Boxes
		{
			private readonly List<Vector3> _positions = new ();
			private readonly List<Vector3> _normals = new ();
			private readonly List<BoneWeight> _weights = new ();
			private readonly List<int> _triangles = new ();

			public void Add(Vector3 min, Vector3 max, int bone)
			{
				var centre = (min + max) * 0.5f;
				var half = (max - min) * 0.5f;
				foreach (var normal in new[] { Vector3.right, Vector3.left, Vector3.up, Vector3.down, Vector3.forward, Vector3.back })
				{
					// Unity's front faces wind clockwise: u then v turns to -normal.
					var u = Mathf.Abs(normal.y) > 0.5f ? Vector3.right : Vector3.up;
					var v = Vector3.Cross(-normal, u);
					var face = centre + Vector3.Scale(normal, half);
					var hu = Vector3.Scale(u, half);
					var hv = Vector3.Scale(v, half);
					int first = _positions.Count;
					_positions.AddRange(new[] { face - hu - hv, face - hu + hv, face + hu + hv, face + hu - hv });
					for (int i = 0; i < 4; ++i)
					{
						_normals.Add(normal);
						_weights.Add(new BoneWeight { boneIndex0 = bone, weight0 = 1.0f });
					}
					_triangles.AddRange(new[] { first, first + 1, first + 2, first, first + 2, first + 3 });
				}
			}

			public Mesh Mesh(string name)
			{
				var mesh = new Mesh { name = name };
				mesh.SetVertices(_positions);
				mesh.SetNormals(_normals);
				mesh.boneWeights = _weights.ToArray();
				mesh.SetTriangles(_triangles, 0);
				mesh.RecalculateBounds();
				return mesh;
			}
		}
	}
}
