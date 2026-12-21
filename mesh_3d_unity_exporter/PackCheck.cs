// Runs MeshExporter.cs's pack writer outside Unity, for check.sh: writes a pack of a prefab and a
// scene made by hand, as Export Asset Pack writes them, and its ids header, for make_pack.py --view
// to load and draw. The exporter's types are private, so it reaches them by reflection, and makes
// nothing that needs Unity's native code: no GameObjects, and rotations made by hand.
//
//   mono PackCheck.exe EXPORTER.dll PACK IDS
//
// The scene: a camera 6 back along Unity's -z, turned 20 degrees down about x, looking down +z
// at a sprite left of the origin, which shows above the middle as the camera looks down; one
// right of it, hidden; one far behind it, past the fog's end. The prefab: a tagged group, turned
// 30 degrees about y, holding three sprites in a row and a light.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using UnityEngine;

static class PackCheck
{
	const BindingFlags Any = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static;
	static Type E;

	static Type Nested(string name) => E.GetNestedType(name, Any);
	static object New(string name) => Activator.CreateInstance(Nested(name), true);
	static void Set(object o, string field, object value) => o.GetType().GetField(field, Any).SetValue(o, value);
	static object Get(object o, string field) => o.GetType().GetField(field, Any).GetValue(o);
	static IList ListOf(Type t) => (IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(t));

	static object Placement(Vector3 p, Quaternion r, Vector3 s) => Activator.CreateInstance(Nested("Placement"), p, r, s);

	// A rotation by degrees about a unit axis, made without Unity's native code.
	static Quaternion About(Vector3 axis, float degrees)
	{
		var half = degrees * Mathf.Deg2Rad / 2.0f;
		var s = (float)Math.Sin(half);
		return new Quaternion(axis.x * s, axis.y * s, axis.z * s, (float)Math.Cos(half));
	}

	static int Node(object prefab, string user, int parent, object placement, uint id, byte kind, int obj, byte flags = 0)
	{
		var node = New("PackNode");
		Set(node, "User", user); Set(node, "Placement", placement); Set(node, "Id", id); Set(node, "Scope", 1u);
		Set(node, "Parent", parent); Set(node, "Kind", kind); Set(node, "Object", obj); Set(node, "Flags", flags);
		var nodes = (IList)Get(prefab, "Nodes");
		nodes.Add(node);
		return nodes.Count - 1;
	}

	static object Camera(float fovy, float near, float far)
	{
		var c = New("PackCamera");
		Set(c, "Fovy", fovy); Set(c, "Near", near); Set(c, "Far", far); Set(c, "Scope", 0xffffffffu); Set(c, "Type", (byte)0);
		return c;
	}

	static object Light()
	{
		var l = New("PackLight");
		Set(l, "Color", new Vector3(1.0f, 0.95f, 0.8f)); Set(l, "Attenuation", Vector3.zero); Set(l, "Scope", 0xffffffffu); Set(l, "Type", (byte)1);
		return l;
	}

	static int Main(string[] args)
	{
		var assembly = Assembly.LoadFrom(args[0]);
		E = assembly.GetType("Editor.ExportMesh");
		var exporter = assembly.GetType("Editor.MeshExporter");
		var hash = E.GetMethod("AssetHash", Any);
		uint Hash(string name) => (uint)hash.Invoke(null, new object[] { name });

		// A 16 by 16 texture: a white disc on a key, as a sprite.
		var texture = Activator.CreateInstance(exporter.GetNestedType("SimpleTexture"));
		var pixels = new Color32[16 * 16];
		for (int y = 0; y < 16; ++y)
		{
			for (int x = 0; x < 16; ++x)
			{
				bool inside = (x - 7.5f) * (x - 7.5f) + (y - 7.5f) * (y - 7.5f) < 56.0f;
				pixels[y * 16 + x] = inside ? new Color32((byte)(x * 16), 200, (byte)(y * 16), 255) : new Color32(0, 0, 0, 0);
			}
		}
		Set(texture, "Name", "disc"); Set(texture, "Width", 16); Set(texture, "Height", 16); Set(texture, "Pixels", pixels);
		var sprite = New("PackSprite");
		Set(sprite, "Name", "disc"); Set(sprite, "Texture", texture);
		Set(sprite, "X", 0); Set(sprite, "Y", 0); Set(sprite, "W", 16); Set(sprite, "H", 16);
		Set(sprite, "StrideX", 16); Set(sprite, "StrideY", 16); Set(sprite, "Columns", 1); Set(sprite, "Count", 1);
		Set(sprite, "Width", 1.0f); Set(sprite, "Height", 1.0f); Set(sprite, "Anchor", (byte)1);

		var meshes = ListOf(Nested("PackMesh"));
		var sprites = ListOf(Nested("PackSprite"));
		sprites.Add(sprite);
		var nodeNames = new SortedDictionary<string, uint>(StringComparer.Ordinal);

		// The prefab, as above.
		var prefab = New("PackPrefab");
		Set(prefab, "Name", "lamp_post");
		((IList)Get(prefab, "Sprites")).Add(sprite);
		((IList)Get(prefab, "Lights")).Add(Light());
		nodeNames["Spawn Point"] = Hash("Spawn Point");
		int group = Node(prefab, "Spawn Point", 0, Placement(new Vector3(0, 0.5f, 0), About(Vector3.up, 30.0f), new Vector3(1, 1, 1)), Hash("Spawn Point"), 0, 0);
		for (int i = -1; i <= 1; ++i) { Node(prefab, $"Disc {i}", group, Placement(new Vector3(i * 1.2f, 0, 0), Quaternion.identity, Vector3.one), 0, 2, 0); }
		Node(prefab, "Sun", group, Placement(Vector3.zero, About(Vector3.right, 50.0f), Vector3.one), 0, 4, 0);

		// The scene, as above.
		var environment = New("PackPrefab");
		((IList)Get(environment, "Sprites")).Add(sprite);
		((IList)Get(environment, "Cameras")).Add(Camera(60.0f, 0.3f, 100.0f));
		((IList)Get(environment, "Lights")).Add(Light());
		nodeNames["Main Camera"] = Hash("Main Camera");
		int camera = Node(environment, "Main Camera", 0, Placement(new Vector3(0, 1, -6), About(Vector3.right, 20.0f), Vector3.one), Hash("Main Camera"), 3, 0);
		Node(environment, "Left", 0, Placement(new Vector3(-1.5f, 0, 0), Quaternion.identity, Vector3.one), 0, 2, 0);
		Node(environment, "Far", 0, Placement(new Vector3(0, 0, 6), Quaternion.identity, new Vector3(1, 2, 1)), 0, 2, 0);
		Node(environment, "Right", 0, Placement(new Vector3(1.5f, 0, 0), Quaternion.identity, Vector3.one), 0, 2, 0, 1);
		Node(environment, "Sun", 0, Placement(Vector3.zero, About(Vector3.right, 50.0f), Vector3.one), 0, 4, 0);
		var scene = New("PackScene");
		Set(scene, "Name", "yard"); Set(scene, "Environment", environment); Set(scene, "Camera", camera);
		Set(scene, "Background", new Color32(40, 60, 90, 255));
		Set(scene, "Fog", true); Set(scene, "FogColor", new Color32(40, 60, 90, 255)); Set(scene, "FogNear", 4.0f); Set(scene, "FogFar", 9.0f);

		var prefabs = ListOf(Nested("PackPrefab"));
		prefabs.Add(prefab);
		prefabs.Add(environment);
		var scenes = ListOf(Nested("PackScene"));
		scenes.Add(scene);
		var result = E.GetMethod("BuildPack", Any).Invoke(null, new object[] { meshes, sprites, prefabs, scenes, nodeNames, "HARNESS", Path.GetFileName(args[1]) });
		var pack = (byte[])result.GetType().GetField("Item1").GetValue(result);
		var ids = (string)result.GetType().GetField("Item2").GetValue(result);
		File.WriteAllBytes(args[1], pack);
		File.WriteAllText(args[2], ids);
		Console.WriteLine($"{pack.Length} bytes");
		return 0;
	}
}
