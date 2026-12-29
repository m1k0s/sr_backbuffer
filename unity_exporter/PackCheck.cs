// Runs MeshExporter.cs's pack writer outside Unity, for check.sh: writes a pack of a prefab and a
// scene made by hand, as Export Asset Pack writes them, and its ids header, for make_pack.py --view
// to load and draw. The pack holds names, which are checked here, and a pack without them must hold
// none. The exporter's types are private, so it reaches them by reflection, and makes
// nothing that needs Unity's native code: no GameObjects, and rotations made by hand.
//
//   mono PackCheck.exe EXPORTER.dll PACK IDS
//
// The scene: a camera 6 back along Unity's -z, turned 20 degrees down about x, looking down +z
// at a sprite left of the origin, which shows above the middle as the camera looks down; one
// right of it, hidden; one far behind it, past the fog's end. The prefab: a tagged group, turned
// 30 degrees about y, holding three sprites in a row and a light; and an animation on the group of
// two clips, "idle", at rest, and "spin", which turns the group about y and hides the middle sprite
// for half of its second, looping. The last sprite is half faded at rest, and fades out and back in as
// the group spins. A second animation, on the first sprite, has an "idle" too, which
// the names must tell from the first's. Above the group is a square of a tiled material: a texture
// whose top left quarter (as drawn) is red, top right green, bottom left blue and bottom right white,
// tiled 3 across and 2 up and offset by a quarter across, so each row starts halfway through red
// or blue, and the top left texel is red. Right of it is a square that must look the same, its own
// texture coordinates tiling the texture, from below 0. "spin" scrolls the first square's texture,
// and flips the second's by half of it, a stepped channel. Left of them, one above the other, are a
// square of a texture that fades out to its right, blended, and the same one added; both are in a layer
// before the second square's, which the pack raises them to. Under the group is a fire, of added sprites
// that rise, whose rate a third animation raises, and right of it sparks thrown up along Unity's +z
// tilted up, which come towards the camera of make_pack.py --view if its z is mirrored wrongly.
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

	// Prints what the exporter logs: Unity's own handler is native code.
	sealed class ConsoleLog : ILogHandler
	{
		public void LogFormat(LogType type, UnityEngine.Object context, string format, params object[] args) => Console.WriteLine(format, args);
		public void LogException(Exception e, UnityEngine.Object context) => Console.Error.WriteLine(e);
	}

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

	// The names a pack holds, each with its id, in the pack's order.
	static List<(uint, string)> Names(byte[] pack)
	{
		var names = new List<(uint, string)>();
		int At(int offset) => (int)BitConverter.ToUInt32(pack, offset);
		int count = At(12), sections = At(16);
		for (int s = 0; s < count; ++s)
		{
			int section = sections + s * 20;
			if (BitConverter.ToUInt16(pack, section) != 9) { continue; } // SR_ASSETS_TYPE_NAMES
			for (int i = 0; i < At(section + 4); ++i)
			{
				int record = At(section + 8) + i * 12;
				names.Add(((uint)At(record), System.Text.Encoding.UTF8.GetString(pack, At(record + 4), At(record + 8))));
			}
		}
		return names;
	}

	// Unity's tiling and offset of an axis, as the exporter converts them.
	static (int scale, int offset, bool outside) Move(Type exporter, float tiling, float offset, bool topDown) =>
		((int, int, bool))exporter.GetMethod("TexCoordMove", Any).Invoke(null, new object[] { tiling, offset, topDown });

	// Whether converted tilings and offsets sample the point that Unity's do, to a step of fixed
	// point each for the scale and the offset, and are outside 0 to 1 when they should be.
	static bool ChecksMoves(Type exporter)
	{
		foreach (var (tiling, offset, outside) in new[] { (1.0f, 0.0f, false), (3.0f, 0.0f, true), (0.5f, 0.5f, false), (0.3f, 0.7f, false),
			(1.0f, 0.25f, true), (-1.0f, 1.0f, false), (-2.0f, 0.1f, true), (0.0f, 0.4f, false), (4.0f, -7.3f, true) })
		{
			foreach (var topDown in new[] { false, true })
			{
				var move = Move(exporter, tiling, offset, topDown);
				for (int i = 0; i <= 8; ++i)
				{
					double unity = i / 8.0, exported = topDown ? 1.0 - unity : unity;
					double sampled = (exported * move.scale + move.offset) / 4096.0;
					if (topDown) { sampled = 1.0 - sampled; }
					if (Math.Abs(sampled - (unity * tiling + offset)) > 2.0 / 4096.0 || move.scale == 0 || move.outside != outside)
					{
						Console.Error.WriteLine($"PackCheck: tiling {tiling} and offset {offset}{(topDown ? " along v" : "")} take {unity} to {sampled}, scale {move.scale}, outside {move.outside}");
						return false;
					}
				}
			}
		}
		return true;
	}

	static object Cell(object texture, int x, int y, int w, int h, int pivotX, int pivotY, int offsetX, int offsetY, int wholeW, int wholeH)
	{
		var pixels = New("PackFrame");
		foreach (var (field, value) in new[] { ("X", x), ("Y", y), ("W", w), ("H", h), ("OffsetX", offsetX), ("OffsetY", offsetY) }) { Set(pixels, field, value); }
		var cell = New("SpriteCell");
		Set(cell, "Name", $"cell_{x}_{y}"); Set(cell, "Texture", texture); Set(cell, "Pixels", pixels); Set(cell, "PixelsPerUnit", 8.0f);
		foreach (var (field, value) in new[] { ("W", wholeW), ("H", wholeH), ("PivotX", pivotX), ("PivotY", pivotY) }) { Set(cell, field, value); }
		return cell;
	}

	// Sheets as text: name, whole frame, size, anchor, then the grid, or each frame of the table.
	static string Sheets(IList sheets, bool trimmed)
	{
		var lines = new List<string>();
		foreach (var sheet in sheets)
		{
			var frames = (IList)(trimmed ? E.GetMethod("TableOf", Any).Invoke(null, new[] { sheet }) : Get(sheet, "Frames"));
			var line = FormattableString.Invariant($"{Get(sheet, "Name")} {Get(sheet, "W")}x{Get(sheet, "H")} {Get(sheet, "Width")}x{Get(sheet, "Height")} {Get(sheet, "Anchor")}:");
			if (frames == null) { line += $" grid {Get(sheet, "X")} {Get(sheet, "Y")} {Get(sheet, "StrideX")} {Get(sheet, "StrideY")} {Get(sheet, "Columns")} {Get(sheet, "Count")}"; }
			else { foreach (var f in frames) { line += $" {Get(f, "X")},{Get(f, "Y")} {Get(f, "W")}x{Get(f, "H")} at {Get(f, "OffsetX")},{Get(f, "OffsetY")};"; } }
			lines.Add(line);
		}
		return string.Join(" | ", lines);
	}

	// Whether sprites' pivots, trimmed rects and empty edges become the sheets that they should.
	static bool ChecksSheets(Type exporter)
	{
		// 32 by 32, empty but for a pixel at 3, 5 and a block of 4 by 2 at 20, 6.
		var texture = Activator.CreateInstance(exporter.GetNestedType("SimpleTexture"));
		var pixels = new Color32[32 * 32];
		pixels[5 * 32 + 3] = new Color32(9, 9, 9, 255);
		for (int i = 0; i < 8; ++i) { pixels[(6 + i / 4) * 32 + 20 + i % 4] = new Color32(200, 9, 9, 255); }
		Set(texture, "Width", 32); Set(texture, "Height", 32); Set(texture, "Pixels", pixels);
		bool right = true;
		void Expect(string what, string found, string expected)
		{
			if (found == expected) return;
			Console.Error.WriteLine($"PackCheck: {what}: {found}, not {expected}");
			right = false;
		}
		IList Made(params object[] cells)
		{
			var list = ListOf(Nested("SpriteCell"));
			foreach (var c in cells) { list.Add(c); }
			var into = ListOf(Nested("PackSprite"));
			E.GetMethod("GridSheet", Any).Invoke(null, new object[] { "sheet", list, into });
			return into;
		}
		// A sprite of 16 by 10 with its pivot, in half pixels from its top left, at its centre, its bottom, its
		// top left corner, 2 pixels below it and a pixel up from its bottom.
		Expect("a central pivot", Sheets(Made(Cell(texture, 0, 0, 16, 10, 16, 10, 0, 0, 16, 10)), false), "cell_0_0 16x10 2x1.25 0: grid 0 0 16 10 1 1");
		Expect("a pivot at the bottom", Sheets(Made(Cell(texture, 0, 0, 16, 10, 16, 20, 0, 0, 16, 10)), false), "cell_0_0 16x10 2x1.25 1: grid 0 0 16 10 1 1");
		Expect("a pivot at a corner", Sheets(Made(Cell(texture, 0, 0, 16, 10, 0, 0, 0, 0, 16, 10)), false), "cell_0_0 32x20 4x2.5 0: 0,0 16x10 at 16,10;");
		Expect("a pivot below", Sheets(Made(Cell(texture, 0, 0, 16, 10, 16, 24, 0, 0, 16, 10)), false), "cell_0_0 16x12 2x1.5 1: 0,0 16x10 at 0,0;");
		Expect("a pivot above the bottom", Sheets(Made(Cell(texture, 0, 0, 16, 10, 16, 18, 0, 0, 16, 10)), false), "cell_0_0 16x18 2x2.25 0: 0,0 16x10 at 0,0;");
		// An odd size's centre is a half pixel.
		Expect("a central pivot of an odd size", Sheets(Made(Cell(texture, 0, 0, 7, 5, 7, 5, 0, 0, 7, 5)), false), "cell_0_0 7x5 0.875x0.625 0: grid 0 0 7 5 1 1");
		// 16 by 10 that an atlas trimmed to the 4 by 2 at 20, 6, 3 from its left and 8 from its top.
		Expect("a trimmed sprite", Sheets(Made(Cell(texture, 20, 6, 4, 2, 16, 20, 3, 8, 16, 10)), true), "cell_20_6 16x10 2x1.25 1: 20,6 4x2 at 3,8;");
		// A grid of 2, trimmed as it is written, and with a pivot each, which are at one place of the frames.
		var grid = new[] { Cell(texture, 0, 0, 16, 10, 16, 20, 0, 0, 16, 10), Cell(texture, 16, 0, 16, 10, 16, 20, 0, 0, 16, 10) };
		Expect("a grid", Sheets(Made(grid), false), "sheet 16x10 2x1.25 1: grid 0 0 16 10 2 2");
		Expect("a grid's empty edges", Sheets(Made(grid), true), "sheet 16x10 2x1.25 1: 3,5 1x1 at 3,5; 20,6 4x2 at 4,6;");
		Set(grid[1], "PivotX", 20);
		Expect("a grid's pivots", Sheets(Made(grid), true), "sheet 20x10 2.5x1.25 1: 3,5 1x1 at 5,5; 20,6 4x2 at 4,6;");
		Set(grid[1], "PivotX", 21);
		Expect("a grid's whole and half pivots", Sheets(Made(grid), true), "sheet 20x10 2.5x1.25 1: 3,5 1x1 at 5,5; 20,6 4x2 at 4,6;");
		// A clip's sprites, wherever they are and in its order, with a frame of none between them.
		IList shown = ListOf(Nested("SpriteCell")), clip = ListOf(Nested("PackSprite"));
		foreach (var c in new[] { Cell(texture, 16, 0, 16, 10, 16, 20, 0, 0, 16, 10), null, Cell(texture, 0, 2, 9, 7, 9, 14, 0, 0, 9, 7) }) { shown.Add(c); }
		clip.Add(E.GetMethod("SheetOf", Any).Invoke(null, new object[] { "clip", shown }));
		Expect("a clip's sprites", Sheets(clip, false), "clip 16x10 2x1.25 1: 16,0 16x10 at 0,0; 0,0 0x0 at 0,0; 0,2 9x7 at 4,3;");
		Expect("a clip's sprites' empty edges", Sheets(clip, true), "clip 16x10 2x1.25 1: 20,6 4x2 at 4,6; 0,0 0x0 at 0,0; 3,5 1x1 at 7,6;");
		// Smooth, a pixel more each way.
		var smooth = Made(Cell(texture, 0, 0, 16, 10, 16, 20, 0, 0, 16, 10));
		Set(smooth[0], "Smooth", true);
		Expect("a smooth sprite", Sheets(smooth, true), "cell_0_0 16x10 2x1.25 1: 2,4 3x3 at 2,4;");
		// Without pixels; and black, which is empty only when added without depth.
		Expect("a sprite without pixels", Sheets(Made(Cell(texture, 0, 16, 8, 8, 8, 8, 0, 0, 8, 8)), true), "cell_0_16 8x8 1x1 0: 0,0 0x0 at 0,0;");
		for (int i = 0; i < pixels.Length; ++i) { pixels[i].a = 255; }
		pixels[5 * 32 + 3] = new Color32(9, 0, 0, 255);
		var black = Made(Cell(texture, 0, 0, 16, 10, 16, 20, 0, 0, 16, 10));
		Expect("black", Sheets(black, true), "cell_0_0 16x10 2x1.25 1: grid 0 0 16 10 1 1");
		Set(black[0], "Compositing", (byte)8);
		Expect("black added with depth", Sheets(black, true), "cell_0_0 16x10 2x1.25 1: grid 0 0 16 10 1 1");
		Set(black[0], "Compositing", (byte)10);
		Expect("black added", Sheets(black, true), "cell_0_0 16x10 2x1.25 1: 3,5 1x1 at 3,5;");
		return right;
	}

	// The tiled squares' texture, as above.
	static object Quarters(Type exporter)
	{
		var texture = Activator.CreateInstance(exporter.GetNestedType("SimpleTexture"));
		var pixels = new Color32[16 * 16];
		for (int i = 0; i < pixels.Length; ++i)
		{
			bool right = i % 16 >= 8, bottom = i / 16 >= 8;
			pixels[i] = new Color32((byte)(right == bottom ? 255 : 0), (byte)(right ? 255 : 0), (byte)(bottom ? 255 : 0), 255);
		}
		Set(texture, "Name", "quarters"); Set(texture, "Width", 16); Set(texture, "Height", 16); Set(texture, "Pixels", pixels);
		// Its mipmaps, each of one grey, as the quarters' average is and to tell them apart.
		for (int size = 8, grey = 120; size > 0; size /= 2, grey += 8)
		{
			var level = new Color32[size * size];
			Array.Fill(level, new Color32((byte)grey, (byte)grey, (byte)grey, 255));
			((List<Color32[]>)Get(texture, "Mipmaps")).Add(level);
		}
		return texture;
	}

	// A square of a texture, 1.5 a side, facing Unity's +z, the side that make_pack.py --view
	// sees, with strips built. Along u and v, its material's tiling and offset, as Unity has them,
	// and its coordinates' range, as exported (v from the top).
	static object Square(Type exporter, string name, object texture, (float, float)[] tilings, (float low, float high)[] ranges, TextureWrapMode wrap, out object material)
	{
		material = Activator.CreateInstance(exporter.GetNestedType("SimpleMaterial"));
		Set(material, "Name", name); Set(material, "DiffuseMap", texture); Set(material, "Emissive", Vector3.one);
		for (int i = 0; i < 2; ++i)
		{
			var move = Move(exporter, tilings[i].Item1, tilings[i].Item2, i == 1);
			((TextureWrapMode[])Get(material, "Wrap"))[i] = wrap;
			((bool[])Get(material, "Repeats"))[i] = move.outside && wrap == TextureWrapMode.Repeat;
			((int[])Get(material, "TexCoordScale"))[i] = move.scale;
			((int[])Get(material, "TexCoordOffset"))[i] = move.offset;
		}

		var meshType = exporter.GetNestedType("SimpleMesh");
		var mesh = Activator.CreateInstance(meshType);
		Set(mesh, "Name", name);
		var track = exporter.GetNestedType("Track");
		object Track(Vector3 v) => Activator.CreateInstance(track, new object[] { new[] { v } });
		var vertexType = meshType.GetNestedType("Submesh").GetNestedType("Vertex");
		var corners = new object[4];
		((IDictionary)Get(mesh, "NormalPool")).Add(Track(new Vector3(0, 0, -1)), 0);
		((IDictionary)Get(mesh, "ColorPool")).Add(new Color32(255, 255, 255, 255), 0);
		for (int i = 0; i < 4; ++i)
		{
			// Counter-clockwise from the bottom left as seen from its front, right-handed; v from the top.
			float u = i == 1 || i == 2 ? 1 : 0, v = i < 2 ? 1 : 0;
			((IDictionary)Get(mesh, "VertexPool")).Add(Track(new Vector3(0.75f - u * 1.5f, 0.75f - v * 1.5f, 0)), i);
			((IDictionary)Get(mesh, "TexCoordPool")).Add(new Vector2(u > 0 ? ranges[0].high : ranges[0].low, v > 0 ? ranges[1].high : ranges[1].low), i);
			corners[i] = Activator.CreateInstance(vertexType);
			Set(corners[i], "vertex", i); Set(corners[i], "texCoord", i);
		}
		var submesh = Activator.CreateInstance(meshType.GetNestedType("Submesh"));
		Set(submesh, "Material", material);
		var triangles = (IList)Get(submesh, "Triangles");
		var triangle = typeof(ValueTuple<,,>).MakeGenericType(vertexType, vertexType, vertexType);
		triangles.Add(Activator.CreateInstance(triangle, corners[0], corners[1], corners[2]));
		triangles.Add(Activator.CreateInstance(triangle, corners[0], corners[2], corners[3]));
		((IList)Get(mesh, "Submeshes")).Add(submesh);
		exporter.GetMethod("BuildStrips", Any).Invoke(null, new[] { mesh });
		return mesh;
	}

	// Whether channels are told to jump alone, sampled as the exporter samples them: beside each jump,
	// a step of fixed point apart, or up to 3 at the end of a clip.
	static bool ChecksJumps()
	{
		const float Step = 1.0f / 4096.0f;
		var onlyJumps = Nested("PrefabBuilder").GetMethod("OnlyJumps", Any);
		foreach (var (what, times, values, jumps) in new[] {
			("flips", new[] { 0.0f, 0.25f, 0.5f - Step, 0.5f, 0.75f, 1.0f }, new[] { 0, 0, 0, 2048, 2048, 2048 }, true),
			("flips at its end", new[] { 0.0f, 0.5f, 1.0f - 3.0f * Step, 1.0f }, new[] { 0, 0, 0, 2048 }, true),
			("is still", new[] { 0.0f, 0.5f, 1.0f }, new[] { 7, 7, 7 }, true),
			("has one sample", new[] { 0.0f }, new[] { 7 }, true),
			("scrolls", new[] { 0.0f, 0.5f, 1.0f }, new[] { 0, 2048, 4096 }, false),
			("scrolls, then jumps", new[] { 0.0f, 0.5f - Step, 0.5f, 1.0f }, new[] { 0, 2048, 0, 0 }, false),
			("moves between two samples", new[] { 0.0f, 1.0f / 30.0f, 2.0f / 30.0f }, new[] { 0, 0, 1 }, false) })
		{
			var samples = new List<int[]>();
			foreach (var value in values) { samples.Add(new[] { 5, value }); }
			if ((bool)onlyJumps.Invoke(null, new object[] { new List<float>(times), samples }) != jumps)
			{
				Console.Error.WriteLine($"PackCheck: a channel that {what} is {(jumps ? "blended" : "stepped")}");
				return false;
			}
		}
		return true;
	}

	// Whether a texture's alpha comes out as what its shader does with it: the use it is given, the
	// one it is exported with, and a pixel of { 200, 100, 0, alpha } then.
	static bool ChecksAlpha(Type exporter)
	{
		var uses = exporter.GetNestedType("TextureAlpha");
		foreach (var (use, alpha, exported, pixel) in new[] {
			("Keyed", 255, "Opaque", new Color32(200, 100, 0, 255)), ("Blended", 255, "Opaque", new Color32(200, 100, 0, 255)),
			("Keyed", 128, "Keyed", new Color32(200, 100, 0, 128)), ("Opaque", 128, "Opaque", new Color32(200, 100, 0, 255)),
			("Blended", 128, "Blended", new Color32(200, 100, 0, 128)), ("Blended", 0, "Keyed", new Color32(200, 100, 0, 0)),
			("Added", 128, "Added", new Color32(100, 50, 0, 255)) })
		{
			var pixels = new[] { new Color32(9, 9, 9, 255), new Color32(200, 100, 0, (byte)alpha) };
			var used = exporter.GetMethod("ApplyAlpha", Any).Invoke(null, new[] { pixels, Enum.Parse(uses, use) }).ToString();
			var c = pixels[1];
			if (used != exported || c.r != pixel.r || c.g != pixel.g || c.b != pixel.b || c.a != pixel.a)
			{
				Console.Error.WriteLine($"PackCheck: a texture of alpha {alpha}, {use}, is exported {used}, {c.r} {c.g} {c.b} {c.a}");
				return false;
			}
		}
		// And in its mipmaps, by the use the whole texture has.
		foreach (var (use, alpha, pixel) in new[] {
			("Keyed", 127, new Color32(200, 100, 0, 0)), ("Keyed", 128, new Color32(200, 100, 0, 255)), ("Opaque", 0, new Color32(200, 100, 0, 255)),
			("Blended", 60, new Color32(200, 100, 0, 60)), ("Added", 128, new Color32(100, 50, 0, 255)) })
		{
			var pixels = new[] { new Color32(200, 100, 0, (byte)alpha) };
			exporter.GetMethod("ApplyMipmapAlpha", Any).Invoke(null, new[] { pixels, Enum.Parse(uses, use) });
			var c = pixels[0];
			if (c.r != pixel.r || c.g != pixel.g || c.b != pixel.b || c.a != pixel.a)
			{
				Console.Error.WriteLine($"PackCheck: a mipmap's pixel of alpha {alpha}, {use}, is exported {c.r} {c.g} {c.b} {c.a}");
				return false;
			}
		}
		return true;
	}

	// A texture whose alpha falls from 255 at its left to 15 at its right.
	static object Fading(Type exporter)
	{
		var texture = Activator.CreateInstance(exporter.GetNestedType("SimpleTexture"));
		var pixels = new Color32[16 * 16];
		for (int i = 0; i < pixels.Length; ++i) { pixels[i] = new Color32(255, 200, 80, (byte)(255 - i % 16 * 16)); }
		Set(texture, "Name", "fading"); Set(texture, "Width", 16); Set(texture, "Height", 16); Set(texture, "Pixels", pixels);
		return texture;
	}

	// A pack's record of an asset, by its section and index.
	static int Record(byte[] pack, int type, int index)
	{
		int sections = (int)BitConverter.ToUInt32(pack, 16) + type * 20;
		return (int)BitConverter.ToUInt32(pack, sections + 8) + index * BitConverter.ToUInt16(pack, sections + 2);
	}

	static object Packed(string name, object mesh)
	{
		var packed = New("PackMesh");
		Set(packed, "Name", name); Set(packed, "Mesh", mesh);
		Set(packed, "Order", E.GetMethod("OrderVertices", Any).Invoke(null, new[] { mesh }));
		return packed;
	}

	// Whether meshes' own texture coordinates are exported from 0 to their scale, sampling what
	// they did: the same point of the texture, or on one that repeats, any whole turns from it. The
	// same range is taken along u and v, untiled along v.
	static bool ChecksRanges(Type exporter, object texture)
	{
		const TextureWrapMode Repeat = TextureWrapMode.Repeat, Clamp = TextureWrapMode.Clamp;
		foreach (var (low, high, tiling, wrap, scale, repeats) in new[] {
			(0.0f, 1.0f, 1.0f, Repeat, 1, false), (0.25f, 0.75f, 1.0f, Clamp, 1, false), // Left as they are.
			(-0.0001f, 1.0001f, 1.0f, Repeat, 1, false), // Rounding.
			(0.0f, 4.0f, 1.0f, Repeat, 4, true), (-1.5f, 1.25f, 1.0f, Repeat, 4, true), (-7.75f, -7.25f, 1.0f, Repeat, 1, false),
			(5.0f, 6.0f, 1.0f, Repeat, 1, false), (0.0f, 1.5f, 1.0f, Clamp, 2, false),
			(-1.0f, 0.0f, 0.5f, Repeat, 2, false), // Moved by 2 turns, which the tiling makes 1.
			(-3.0f, -2.0f, 2.0f, Repeat, 1, false) })
		{
			var mesh = Square(exporter, "range", texture, new[] { (tiling, 0.0f), (1.0f, 0.0f) }, new[] { (low, high), (low, high) }, wrap, out var material);
			var exported = (Vector2[])mesh.GetType().GetProperty("TexCoords").GetValue(mesh);
			var vertices = (IList)Get(mesh, "LockstepVertices");
			var right = (int)Get(mesh, "TexCoordsScale") == scale && ((bool[])Get(material, "Repeats"))[1] == repeats && vertices.Count == 4;
			foreach (var vertex in vertices)
			{
				int corner = (int)Get(vertex, "vertex");
				var t = exported[(int)Get(vertex, "texCoord")];
				for (int i = 0; i < 2; ++i)
				{
					bool far = i == 0 ? corner == 1 || corner == 2 : corner < 2;
					double moved = (t[i] - (far ? high : low)) * (i == 0 ? tiling : 1.0f);
					if (wrap == Repeat) { moved -= Math.Round(moved); }
					right &= t[i] >= 0.0f && t[i] <= scale && Math.Abs(moved) < 1.0 / 4096.0;
				}
			}
			if (!right)
			{
				Console.Error.WriteLine($"PackCheck: texture coordinates from {low} to {high}, tiled {tiling}, {wrap}: exported as {string.Join(", ", exported)}, scale {Get(mesh, "TexCoordsScale")}, repeating {((bool[])Get(material, "Repeats"))[1]}");
				return false;
			}
		}
		return true;
	}

	static int Main(string[] args)
	{
		var assembly = Assembly.LoadFrom(args[0]);
		E = assembly.GetType("SrBackbuffer.Editor.ExportMesh");
		var exporter = assembly.GetType("SrBackbuffer.Editor.MeshExporter");
		Debug.unityLogger.logHandler = new ConsoleLog();
		var quarters = Quarters(exporter);
		if (!ChecksMoves(exporter) || !ChecksSheets(exporter) || !ChecksRanges(exporter, quarters) || !ChecksJumps() || !ChecksAlpha(exporter)) { return 1; }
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
		Set(((IList)Get(prefab, "Nodes"))[group + 3], "Fade", (byte)128);
		Node(prefab, "Sun", group, Placement(Vector3.zero, About(Vector3.right, 50.0f), Vector3.one), 0, 4, 0);

		// The second square's v runs down the texture, so -1 to 1 is the first's 2 tiles.
		var squares = new[] {
			Packed("tiled", Square(exporter, "tiled", quarters, new[] { (3.0f, 0.25f), (2.0f, 0.0f) }, new[] { (0.0f, 1.0f), (0.0f, 1.0f) }, TextureWrapMode.Repeat, out _)),
			Packed("spread", Square(exporter, "spread", quarters, new[] { (1.0f, 0.0f), (1.0f, 0.0f) }, new[] { (-1.75f, 1.25f), (-1.0f, 1.0f) }, TextureWrapMode.Repeat, out var spreadMaterial)),
			Packed("blended", Square(exporter, "blended", Fading(exporter), new[] { (1.0f, 0.0f), (1.0f, 0.0f) }, new[] { (0.0f, 1.0f), (0.0f, 1.0f) }, TextureWrapMode.Clamp, out var blendedMaterial)),
			Packed("added", Square(exporter, "added", Fading(exporter), new[] { (1.0f, 0.0f), (1.0f, 0.0f) }, new[] { (0.0f, 1.0f), (0.0f, 1.0f) }, TextureWrapMode.Clamp, out var addedMaterial)) };
		var uses = exporter.GetNestedType("TextureAlpha");
		Set(Get(blendedMaterial, "DiffuseMap"), "Alpha", Enum.Parse(uses, "Blended"));
		var addedTexture = Get(addedMaterial, "DiffuseMap");
		Set(addedTexture, "Alpha", exporter.GetMethod("ApplyAlpha", Any).Invoke(null, new[] { Get(addedTexture, "Pixels"), Enum.Parse(uses, "Added") }));
		Set(spreadMaterial, "Layer", 10);
		foreach (var (blending, compositing, layer) in new[] { (blendedMaterial, 2, -20), (addedMaterial, 2 | 8, 0) }) // SR_3D_DEPTH_WRITE_OFF, SR_3D_BLEND_ADD
		{
			Set(blending, "Compositing", (byte)compositing); Set(blending, "Culling", (byte)2); Set(blending, "Layer", layer);
			Set(blending, "AfterOpaque", true); Set(blending, "AlphaFades", true); Set(blending, "Alpha", 0.75f);
		}
		var spreadOffset = (int[])Get(spreadMaterial, "TexCoordOffset");
		int tiled = 0, spread = 0;
		for (int i = 0; i < squares.Length; ++i)
		{
			meshes.Add(squares[i]);
			((IList)Get(prefab, "Meshes")).Add(squares[i]);
			int square = Node(prefab, $"Square {i}", 0, Placement(i < 2 ? new Vector3(i * 1.7f, 2.2f, 0) : new Vector3(-1.7f, 2.2f + (i - 2) * 1.7f, 0), Quaternion.identity, Vector3.one), 0, 1, i);
			if (i == 0) { tiled = square; } else if (i == 1) { spread = square; }
		}

		// Whole turns off the texture coordinates are put back by the offset, scaled.
		var move = Nested("PrefabBuilder").GetMethod("MovedTexCoord", Any);
		(int, int) Moved(float tiling, float offset, bool topDown, int turns) => ((int, int))move.Invoke(null, new object[] { tiling, offset, topDown, turns });
		if (Moved(3.0f, 0.25f, false, 0) != (12288, 1024) || Moved(3.0f, 0.25f, false, -2) != (12288, 1024 - 2 * 12288) || Moved(2.0f, 0.5f, true, 1) != (8192, 4096 - 8192 - 2048 + 8192))
		{
			Console.Error.WriteLine("PackCheck: MovedTexCoord gives a wrong scale or offset");
			return 1;
		}

		// Its animation, as above: the group's rotation, the middle sprite's visibility, the last's
		// fade and the squares' texture offsets, key frames as the exporter samples them
		// (PlacementValues).
		var animation = New("PackAnimation");
		Set(animation, "Node", group);
		var channels = (IList)Get(animation, "Channels");
		channels.Add((group, (byte)1, (byte)0));
		channels.Add((group + 2, (byte)3, (byte)0));
		channels.Add((group + 3, (byte)4, (byte)0));
		channels.Add((tiled, (byte)13, (byte)0));
		channels.Add((spread, (byte)(13 | 0x80), (byte)0)); // SR_3D_NODE_CHANNEL_STEPPED.
		var values = E.GetMethod("PlacementValues", Any);
		var frames = (IList)Get(animation, "Frames");
		void Frame(float degrees, bool shows, int fade, float scroll, int flip)
		{
			var v = (int[])values.Invoke(null, new object[] { Placement(new Vector3(0, 0.5f, 0), About(Vector3.up, 30.0f + degrees), Vector3.one), null });
			frames.Add(new[] { v[3], v[4], v[5], v[6], shows ? 1 : 0, fade, Moved(3.0f, 0.25f + scroll, false, 0).Item2, Moved(2.0f, 0.0f, true, 0).Item2,
				spreadOffset[0] + flip, spreadOffset[1] });
		}
		var clipType = exporter.GetNestedType("SimpleClip");
		object Clip(string name, int first, float[] times, bool loops)
		{
			var clip = Activator.CreateInstance(clipType);
			Set(clip, "Name", name); Set(clip, "FirstFrame", first); Set(clip, "Duration", 1.0f); Set(clip, "Loops", loops);
			Set(clip, "FramesPerSecond", 4.0f); Set(clip, "EvenlySpaced", false); Set(clip, "SampledCount", times.Length);
			foreach (var time in times) { ((List<float>)Get(clip, "FrameTimes")).Add(time); }
			return clip;
		}
		Frame(0.0f, true, 128, 0.0f, 0);
		for (int i = 0; i < 4; ++i) { Frame(i * 90.0f, i != 2, i == 2 ? 255 : 128, i * 0.25f, i < 2 ? 0 : 2048); }
		var clips = (IList)Get(animation, "Clips");
		clips.Add(Clip("idle", 0, new[] { 0.0f }, false));
		clips.Add(Clip("spin", 1, new[] { 0.0f, 0.25f, 0.5f, 0.75f }, true));
		Set(animation, "ClipNames", new List<string> { "idle", "spin" });
		((IList)Get(prefab, "Animations")).Add(animation);
		var second = New("PackAnimation");
		Set(second, "Node", group + 1);
		((IList)Get(second, "Channels")).Add((group + 1, (byte)3, (byte)0));
		((IList)Get(second, "Frames")).Add(new[] { 1 });
		((IList)Get(second, "Clips")).Add(Clip("idle", 0, new[] { 0.0f }, false));
		Set(second, "ClipNames", new List<string> { "idle" });
		((IList)Get(prefab, "Animations")).Add(second);

		// Its particles, as above. The fire's rate is raised from 10 to 40 a second.
		var flame = New("PackSprite");
		Set(flame, "Name", "flame"); Set(flame, "Texture", addedTexture);
		Set(flame, "W", 16); Set(flame, "H", 16); Set(flame, "StrideX", 16); Set(flame, "StrideY", 16); Set(flame, "Columns", 1); Set(flame, "Count", 1);
		Set(flame, "Width", 0.4f); Set(flame, "Height", 0.4f); Set(flame, "Compositing", (byte)(2 | 8)); Set(flame, "AfterOpaque", true); Set(flame, "Layer", -20);
		sprites.Add(flame);
		var fire = New("PackParticles");
		Set(fire, "Sprite", flame); Set(fire, "Rate", 10.0f); Set(fire, "MostRate", 40.0f); Set(fire, "Lifetime", 1.0f); Set(fire, "LifetimeVariation", 0.25f);
		Set(fire, "PositionVariation", new Vector3(0.1f, 0, 0.1f)); Set(fire, "Velocity", new Vector3(0, 1, 0)); Set(fire, "ScaleDeath", 0.25f); Set(fire, "FadeDeath", (byte)255);
		var sparks = New("PackParticles");
		Set(sparks, "Sprite", flame); Set(sparks, "Lifetime", 1.0f); Set(sparks, "Burst", 20); Set(sparks, "MaxParticles", 12); Set(sparks, "Velocity", new Vector3(0, 2, 1));
		Set(sparks, "VelocityVariation", new Vector3(0.5f, 0.5f, 0.5f)); Set(sparks, "Acceleration", new Vector3(0, -2, 0)); Set(sparks, "Flips", true);
		((IList)Get(prefab, "Particles")).Add(fire);
		((IList)Get(prefab, "Particles")).Add(sparks);
		int fireNode = Node(prefab, "Fire", 0, Placement(new Vector3(0, -0.8f, 0), Quaternion.identity, Vector3.one), 0, 5, 0);
		Node(prefab, "Sparks", 0, Placement(new Vector3(1.5f, -0.8f, 0), Quaternion.identity, Vector3.one), 0, 5, 1);
		var burning = New("PackAnimation");
		Set(burning, "Node", fireNode);
		((IList)Get(burning, "Channels")).Add((fireNode, (byte)17, (byte)0));
		((IList)Get(burning, "Frames")).Add(new[] { 40 * 4096 });
		((IList)Get(burning, "Clips")).Add(Clip("burn", 0, new[] { 0.0f }, false));
		Set(burning, "ClipNames", new List<string> { "burn" });
		((IList)Get(prefab, "Animations")).Add(burning);

		// The scene, as above. Its sun and its camera are animated, as a pack must take.
		var environment = New("PackPrefab");
		((IList)Get(environment, "Sprites")).Add(sprite);
		((IList)Get(environment, "Cameras")).Add(Camera(60.0f, 0.3f, 100.0f));
		((IList)Get(environment, "Lights")).Add(Light());
		nodeNames["Main Camera"] = Hash("Main Camera");
		int camera = Node(environment, "Main Camera", 0, Placement(new Vector3(0, 1, -6), About(Vector3.right, 20.0f), Vector3.one), Hash("Main Camera"), 3, 0);
		Node(environment, "Left", 0, Placement(new Vector3(-1.5f, 0, 0), Quaternion.identity, Vector3.one), 0, 2, 0);
		Node(environment, "Far", 0, Placement(new Vector3(0, 0, 6), Quaternion.identity, new Vector3(1, 2, 1)), 0, 2, 0);
		Node(environment, "Right", 0, Placement(new Vector3(1.5f, 0, 0), Quaternion.identity, Vector3.one), 0, 2, 0, 1);
		int sun = Node(environment, "Sun", 0, Placement(Vector3.zero, About(Vector3.right, 50.0f), Vector3.one), 0, 4, 0);
		var third = New("PackAnimation");
		Set(third, "Node", sun);
		((IList)Get(third, "Channels")).Add((sun, (byte)14, (byte)0));
		((IList)Get(third, "Channels")).Add((camera, (byte)15, (byte)0));
		((IList)Get(third, "Channels")).Add((camera, (byte)16, (byte)0));
		((IList)Get(third, "Frames")).Add(new[] { 4096, 3891, 3277, 60 * 4096, 1229, 100 * 4096 });
		((IList)Get(third, "Clips")).Add(Clip("day", 0, new[] { 0.0f }, false));
		Set(third, "ClipNames", new List<string> { "day" });
		((IList)Get(environment, "Animations")).Add(third);
		var scene = New("PackScene");
		Set(scene, "Name", "yard"); Set(scene, "Environment", environment); Set(scene, "Camera", camera);
		Set(scene, "Background", new Color32(40, 60, 90, 255));
		Set(scene, "Fog", true); Set(scene, "FogColor", new Color32(40, 60, 90, 255)); Set(scene, "FogNear", 4.0f); Set(scene, "FogFar", 9.0f);

		// An untagged node named with an id, as with names, which the ids header leaves out.
		var untagged = new SortedDictionary<string, uint>(StringComparer.Ordinal) { { "Left", Hash("Left") } };
		var prefabs = ListOf(Nested("PackPrefab"));
		prefabs.Add(prefab);
		prefabs.Add(environment);
		var scenes = ListOf(Nested("PackScene"));
		scenes.Add(scene);
		(byte[], string) Build(bool names) => ((byte[], string))E.GetMethod("BuildPack", Any).Invoke(null,
			new object[] { meshes, sprites, prefabs, scenes, nodeNames, untagged, "HARNESS", Path.GetFileName(args[1]), names });
		var (plain, plainIds) = Build(false);
		var (pack, ids) = Build(true);
		if (Names(plain).Count != 0) { Console.Error.WriteLine("PackCheck: a pack without names holds some"); return 1; }
		if (ids != plainIds) { Console.Error.WriteLine("PackCheck: names change the ids header"); return 1; }
		var expected = new List<string> { "disc", "quarters", "tiled", "spread", "lamp_post", "lamp_post/idle", "lamp_post/spin", "lamp_post/2/idle", "lamp_post/burn", "flame", "yard", "yard/day", "Left", "blended", "added", "fading", "fading_2", "Main Camera", "Spawn Point" };
		expected.Sort((a, b) => Hash(a).CompareTo(Hash(b)));
		var held = Names(pack);
		if (string.Join("\n", held.ConvertAll(n => $"{n.Item1:x8} {n.Item2}")) != string.Join("\n", expected.ConvertAll(n => $"{Hash(n):x8} {n}")))
		{
			Console.Error.WriteLine($"PackCheck: the pack's names are {string.Join(", ", held.ConvertAll(n => n.Item2))}, not {string.Join(", ", expected)}");
			return 1;
		}
		// The blended texture is an alpha pixmap, the added one a plain one, and their materials come
		// after the second square's, 10 and 30 for -20 and 0, a quarter transparent.
		int blendedTexture = Record(pack, 0, 1), addedRecord = Record(pack, 0, 2), texels = (int)BitConverter.ToUInt32(pack, blendedTexture + 12);
		var kinds = $"{pack[blendedTexture + 6]} {pack[blendedTexture + 7]} {BitConverter.ToUInt16(pack, blendedTexture + 4)}, {pack[addedRecord + 6]} {pack[addedRecord + 7]} {BitConverter.ToUInt16(pack, addedRecord + 4)}, {pack[texels + 4 * 15 + 2]}";
		if (kinds != "3 0 64, 0 0 32, 15") { Console.Error.WriteLine($"PackCheck: the fading textures' kinds, flags and pitches, and a texel's alpha, are {kinds}"); return 1; }
		// The quarters' mipmaps follow its pixels: a pixel each of the first and the last, big-endian 565.
		int quartersRecord = Record(pack, 0, 0), levels = (int)BitConverter.ToUInt32(pack, quartersRecord + 12) + 16 * 16 * 2;
		var mipmaps = $"{BitConverter.ToUInt16(pack, quartersRecord + 10)} {BitConverter.ToUInt16(pack, blendedTexture + 10)}, {pack[levels]:x2}{pack[levels + 1]:x2} {pack[levels + 84 * 2]:x2}{pack[levels + 84 * 2 + 1]:x2}";
		if (mipmaps != "4 0, 7bcf 9492") { Console.Error.WriteLine($"PackCheck: the textures' mipmaps, and two of their pixels, are {mipmaps}"); return 1; }
		var states = new List<string>();
		for (int i = 0; i < 4; ++i)
		{
			int material = Record(pack, 3, i);
			states.Add($"{pack[material + 56]} {pack[material + 60]} {(sbyte)pack[material + 62]} {BitConverter.ToInt32(pack, material + 40)}");
		}
		if (string.Join(", ", states) != "0 0 0 0, 0 0 10 0, 2 2 10 1024, 10 2 30 1024")
		{
			Console.Error.WriteLine($"PackCheck: the materials' compositing, culling, layers and transparency are {string.Join(", ", states)}");
			return 1;
		}
		// Particles: their sprites' index, compositing and layer, raised as the materials' are, then each one's
		// capacity, burst, flags and mirrored velocity along z.
		int particles = (int)BitConverter.ToUInt32(pack, Record(pack, 7, 0) + 36), flameRecord = Record(pack, 2, 1);
		var emitters = $"{BitConverter.ToUInt16(pack, Record(pack, 7, 0) + 40)} {pack[flameRecord + 13]} {(sbyte)pack[flameRecord + 16]}";
		for (int i = 0; i < 2; ++i)
		{
			int at = particles + i * 96;
			emitters += $", {BitConverter.ToUInt32(pack, at)} {BitConverter.ToUInt16(pack, at + 76)} {BitConverter.ToUInt16(pack, at + 78)} {pack[at + 82]} {BitConverter.ToInt32(pack, at + 36)}";
		}
		if (emitters != "2 10 10, 1 50 0 0 0, 1 12 20 1 -4096") { Console.Error.WriteLine($"PackCheck: the particles are {emitters}"); return 1; }
		// The disc's sheet: a table of the 14 by 14 pixels that it covers, for which the record's x is -1.
		int disc = Record(pack, 1, 0), table = (int)BitConverter.ToUInt32(pack, disc + 20);
		var sheet = "";
		for (int i = 0; i < 8; ++i) { sheet += $"{BitConverter.ToInt16(pack, disc + 4 + i * 2)} "; }
		for (int i = 0; i < 6; ++i) { sheet += $" {BitConverter.ToInt16(pack, table + i * 2)}"; }
		if (sheet != "-1 0 16 16 0 0 0 1  1 1 14 14 1 1") { Console.Error.WriteLine($"PackCheck: the disc's sheet and its table are {sheet}"); return 1; }
		File.WriteAllBytes(args[1], pack);
		File.WriteAllText(args[2], ids);
		// As a pack called harness, for BindingsCheck.cs to be compiled with.
		File.WriteAllText(Path.ChangeExtension(args[2], ".cs"), (string)E.GetMethod("ConstantsOf", Any).Invoke(null, new object[] { ids, "harness" }));
		// The header's names, which the inspector shows for a pack that holds none: as they are but for case
		// and what an identifier can't have, and none of nodes, clips' indices or bones.
		var folder = Path.GetDirectoryName(Path.GetFullPath(args[1]));
		File.WriteAllText(Path.Combine(folder, "harness_assets.h"), ids);
		var read = (Dictionary<uint, string>)E.GetMethod("NamesOf", Any).Invoke(null, new object[] { Path.Combine(folder, "harness.srpack") });
		var assets = new List<string> { "disc", "quarters", "tiled", "spread", "lamp_post", "flame", "yard", "blended", "added", "fading", "fading_2" };
		foreach (var name in assets)
		{
			if (!read.TryGetValue(Hash(name), out var got) || got != name) { Console.Error.WriteLine($"PackCheck: the ids header's name for '{name}' is {got ?? "missing"}"); return 1; }
		}
		if (read.Count != assets.Count) { Console.Error.WriteLine($"PackCheck: the ids header has {read.Count} names, not {assets.Count}: {string.Join(", ", read.Values)}"); return 1; }
		Console.WriteLine($"{pack.Length} bytes");
		return 0;
	}
}
