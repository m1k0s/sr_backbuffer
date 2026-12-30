// Checks the C# bindings (package/Runtime) and their library (native/build.sh) without Unity, on Mono:
//
//   mono BindingsCheck.exe LIBRARY PACK VIEW SECONDS
//
// - Every struct is laid out in C# as in C.
// - PACK's first scene, SECONDS into its animations, is VIEW's: the .ppm that make_pack.py --view PACK
//   VIEW --time SECONDS --xrgb8888 drew, in a pixmap and in what SR.Display draws into, on 1 thread and more.
//   Compiled with SR_PIXEL_RGB565, for that format's LIBRARY, it is what --view draws without --xrgb8888.
// - 3D that is queued there looks as it does drawn at once, whatever is changed or disposed of meanwhile.
// - The 2D calls' arguments reach the library in their order, by what they draw.
// - What a caller does wrong is an exception, and the library works on after it: a failed assert, one
//   under a callback or on another thread, an object disposed of twice or used after it, a number that
//   doesn't fit.
// - Drawing allocates nothing for the garbage collector.
//
// PACK is PackCheck.cs's, and HarnessAssets the ids that it wrote in C#. Prints what is wrong, and exits with 1 for anything.
//
// It is compiled for the system that it runs on (UNITY_EDITOR_OSX, _WIN or _LINUX), as the editor's
// loading of the library is. PlayerCheck.cs runs it in Unity's editor too, and in players, whose
// library is their own. A released one's has no asserts.

using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using SR;
using Color32 = UnityEngine.Color32;

internal static unsafe class BindingsCheck
{
	// Where make_pack.c draws the first scene on its sheet, and the steps that it plays it in: as in
	// native/check.py.
	private const int Left = 8, Top = 8 + 2 * 21, Width = 992, Height = 661, Step = 4096 / 32;

	private static int _wrong;

	private static void Expect<T>(string what, T value, T wanted)
	{
		if (EqualityComparer<T>.Default.Equals(value, wanted)) { return; }
		Console.Error.WriteLine($"BindingsCheck: {what}: {value}, not {wanted}");
		++_wrong;
	}

	private static void Throws<T>(string what, string says, Action action) where T : Exception
	{
		try { action(); }
		catch (T e)
		{
			if (!e.Message.Contains(says)) { Expect($"{what} says", e.Message, says); }
			return;
		}
		catch (Exception e)
		{
			Expect(what, e.ToString(), typeof(T).Name);
			return;
		}
		Expect(what, "no exception", typeof(T).Name);
	}

#if !DEVELOPMENT_BUILD && !UNITY_EDITOR
	private const bool HasAsserts = false;
#else
	private const bool HasAsserts = true;
#endif

#if SR_PIXEL_RGB565
	private const string Format = "RGB565";
#else
	private const string Format = "XRGB8888";
#endif

	// A call that breaks its contract, which only asserts catch.
	private static void Asserts(string what, string says, Action action)
	{
		if (HasAsserts) { Throws<AssertException>(what, says, action); }
	}

	internal static int Main(string[] args)
	{
#if !UNITY_2022_3_OR_NEWER // Outside Unity.
		Library.path = Path.GetFullPath(args[0]);
#endif
		var pack = File.ReadAllBytes(args[1]);
		ChecksLayouts();
		ChecksValues();
		ChecksDrawing();
		ChecksScene(pack, args[2], (int)Math.Round(float.Parse(args[3], System.Globalization.CultureInfo.InvariantCulture) * 4096));
		ChecksNodes(pack);
		ChecksMistakes(pack);
		ChecksQueue(pack);
#if !ENABLE_IL2CPP
		ChecksGarbage(pack);    // IL2CPP can't count what is allocated: it stops the program.
#endif
#if UNITY_EDITOR
		ChecksClosing(pack);
#endif
		if (_wrong == 0) { Console.WriteLine($"the C# bindings draw the same {Width} x {Height} pixels in {Format}, and refuse what they should"); }
		return _wrong == 0 ? 0 : 1;
	}

	private static void ChecksLayouts()
	{
		var c = Library.Layouts();
		var cs = Layouts.Get();
		Expect("how many sizes and offsets there are", cs.Count, c.Length);
		for (int i = 0; i < c.Length; ++i) { Expect(cs[i].Item1, cs[i].Item2, c[i]); }
	}

	private static void ChecksValues()
	{
		Fixed half = 0.5f;
		Expect("a half", half.bits, 2048);
		Expect("a third, rounded", ((Fixed)(-1.0f / 3.0f)).bits, -1365);
		Expect("a float too large", (Fixed)1e9f, Fixed.MaxValue);
		Expect("a product", 3 * half, 1.5f);
		Expect("a quotient", (Fixed)(-3) / 2, -1.5f);
		Expect("rounding down", (int)(Fixed)(-0.25f), -1);
		Throws<OverflowException>("an int too large", "", () => { Fixed _ = 1 << 20; });
		Fixed.Trig(90, out var sine, out var cosine);
		Expect("the sine of 90", sine, 1);
		Expect("the cosine of 90", cosine, 0);
		Expect("1 / sqrt(4)", Fixed.ReciprocalSqrt(4), 0.5f);
		Fixed[] a = { 0, 10 }, b = { 1, 20 }, between = new Fixed[2];
		Fixed.LinearInterpolate(a, b, half, between);
		Expect("between 10 and 20", between[1], 15);
		Pixel orange = new Color32(255, 128, 0, 255);
#if SR_PIXEL_RGB565
		Expect("a pixel", orange.bits, (ushort)0xfc00);
		Expect("a pixel's green", ((Color32)orange).g, (byte)130);
		int changed = 0;
		for (int bits = 0; bits <= ushort.MaxValue; ++bits) { if ((Pixel)(Color32)new Pixel((ushort)bits) != new Pixel((ushort)bits)) { ++changed; } }
		Expect("pixels that a Color32 changes", changed, 0);
#else
		Expect("a pixel", orange.bits, 0xff8000u);
		Expect("a pixel's green", ((Color32)orange).g, (byte)128);
#endif
		byte red, green, blue;
		Native.sr_unpack_pixel(orange, &red, &green, &blue);
		Expect("a pixel's channels in C", (red & 0xf8, green, blue), (0xf8, (byte)128, (byte)0));
		Expect("a name's hash", Assets.Hash("a"), 0xe40c292cu);
		Expect("a longer name than the stack holds", Assets.Hash(new string('a', 1000)), HashOf(new string('a', 1000)));

		// Unity's z is away from the viewer: what is before a camera there is at -z here.
		var ahead = SR.Convert.ToSR(UnityEngine.Vector3.forward);
		Expect("forward", (ahead.x, ahead.y, ahead.z), ((Fixed)0, (Fixed)0, (Fixed)(-1)));
		var turn = new UnityEngine.Quaternion(0.18257419f, 0.36514837f, 0.5477226f, 0.73029674f);
		var place = UnityEngine.Matrix4x4.Translate(new UnityEngine.Vector3(1, 2, 3)) * UnityEngine.Matrix4x4.Rotate(turn)
			* UnityEngine.Matrix4x4.Scale(new UnityEngine.Vector3(1, 2, 0.5f)); // TRS() is Unity's own C++.
		var placed = SR.Convert.ToSR(place);
		var point = new UnityEngine.Vector3(0.25f, -4, 2);
		var both = SR.Convert.ToUnity(placed.Point(SR.Convert.ToSR(point)));
		Near("a converted transform", both, place.MultiplyPoint3x4(point));
		Near("a transform converted back", SR.Convert.ToUnity(placed).MultiplyPoint3x4(point), place.MultiplyPoint3x4(point));
		var rotated = Transform.FromPlacement(new Placement { rotation = SR.Convert.ToSR(turn), scale = new Vector3(1, 1, 1) });
		Near("a converted rotation", SR.Convert.ToUnity(rotated.Direction(SR.Convert.ToSR(point))), turn * point);
		Near("a rotation converted back", SR.Convert.ToUnity(SR.Convert.ToSR(turn)) * point, turn * point);
	}

	private static uint HashOf(string text)
	{
		uint hash = 2166136261;
		foreach (char c in text) { hash = unchecked((hash ^ c) * 16777619); }
		return hash;
	}

	private static void Near(string what, UnityEngine.Vector3 value, UnityEngine.Vector3 wanted)
	{
		if ((value - wanted).magnitude > 0.01f) { Expect(what, value, wanted); }
	}

	private static void ChecksDrawing()
	{
		Pixel red = new (255, 0, 0), green = new (0, 255, 0), black = default;
		var screen = new Backbuffer(40, 30);
		Expect("the size", (screen.width, screen.height), (40, 30));
		screen.Clear(black);
		screen.FillRect(3, 5, 7, 2, red);
		Expect("a rect", Count(screen, red), 14);
		Expect("its corners", (screen.Row(5)[3], screen.Row(6)[9], screen.Row(7)[9]), (red, red, black));
		screen.DrawPixel(39, 29, green);
		Expect("a pixel in the corner", screen.Row(29)[39], green);
		screen.Scissor(0, 0, 4, 30);
		screen.Clear(green);
		Expect("the scissor", Count(screen, green), 4 * 30 + 1);
		Expect("what is in the scissor", (screen.ScissorCheckRect(1, 1, 2, 2), screen.ScissorCheckRect(1, 1, 9, 2)), (Draw.CheckedAll, Draw.CheckedAll & ~Draw.CheckedRight));
		screen.ScissorReset();
		screen.Clear(black);
		screen.DrawPolyline(new Point[] { new (0, 0), new (5, 0), new (5, 5) }, red);
		Expect("a line of 3 points", Count(screen, red), 11);
		screen.Clear(black);
		screen.FillPolygon(stackalloc Point[] { new (10, 10), new (20, 10), new (20, 20), new (10, 20) }, red);
		Expect("a polygon", (screen.Row(15)[15], screen.Row(9)[15], screen.Row(15)[25]), (red, black, black));
		screen.Clear(black);
		// So many arguments that the colour isn't in a register.
		screen.DrawCurve(0, 20, 10, 20, 20, 20, 30, 20, green);
		Expect("a curve", (Count(screen, green), screen.Row(20)[0], screen.Row(20)[30]), (31, green, green));
		screen.Clear(black);
		screen.DrawText("Hi", 2, 3, Font.BuiltIn, red);
		int drawn = Count(screen, red);
		Font.BuiltIn.value.TextSize("Hi", out int textWidth, out int textHeight);
		Expect("text's size", (textWidth, textHeight), (12, 10));
		Expect("whether text was drawn", drawn > 10, true);
		screen.DrawText("a character that Latin-1 hasn't is a ?: \u4e00", 0, 0, Font.BuiltIn, red);

		var copy = new Backbuffer(80, 60);
		copy.Clear(black);
		copy.DrawImage(0, 0, 80, 60, screen, default);
		Expect("an image at twice the size", Count(copy, red), 4 * Count(screen, red));
		var masked = Backbuffer.Bitmap(8, 8);
		Throws<InvalidOperationException>("a bitmap's rows", "pixmap", () => masked.Row(0));
		masked.Dispose();
		copy.Dispose();

		screen.Dispose();

		// As a texture holds them: the bottom row first, and opaque.
		var shown = new Shown(40, 30);
		shown.backbuffer.Clear(black);
		shown.backbuffer.DrawPixel(1, 0, green);
		shown.Present();
		Expect("a texture's pixels", (shown.pixels[29 * 40 + 1], shown.pixels[0]), (0xff00ff00u, 0xff000000u));
		Throws<InvalidOperationException>("disposing of a display's backbuffer", "isn't yours", () => shown.backbuffer.Dispose());
		shown.Dispose();
	}

	// What SR.Display is but for its Texture2D, which is Unity's own C++.
	private sealed class Shown
	{
		public readonly Backbuffer backbuffer;
		public readonly uint[] pixels;
		private readonly Native.sr_display_t* _display;

		public Shown(int width, int height)
		{
			_display = Native.sr_unity_display_create((ushort)width, (ushort)height);
			backbuffer = _display->backbuffer;
			pixels = new uint[width * height];
		}

		public void Present()
		{
			fixed (uint* first = pixels) { Native.sr_unity_display_present(_display, first); }
		}

		public void Dispose() => Native.sr_display_destroy(_display);

		// How many of the pixels presented aren't a pixmap's.
		public int Unlike(Backbuffer wanted)
		{
			int unlike = 0;
			for (int y = 0; y < wanted.height; ++y)
			{
				var row = wanted.Row(y);
				int first = (wanted.height - 1 - y) * wanted.width;
				for (int x = 0; x < wanted.width; ++x)
				{
					Color32 color = row[x];
					if (pixels[first + x] != (0xff000000 | (uint)color.r << 16 | (uint)color.g << 8 | color.b)) { ++unlike; }
				}
			}
			return unlike;
		}
	}

	private static int Count(Backbuffer screen, Pixel color)
	{
		int count = 0;
		for (int y = 0; y < screen.height; ++y)
		{
			foreach (var pixel in screen.Row(y)) { if (pixel == color) { ++count; } }
		}
		return count;
	}

	private static void ChecksScene(byte[] bytes, string view, int seconds)
	{
		var pack = Assets.Load(bytes);
		var world = new World(pack.Get<Scene>("yard"));
		for (int at = 0; at < seconds; at += Step) { world.Advance(new Fixed(Math.Min(Step, seconds - at))); }
		var screen = new Backbuffer(Width, Height);
		var depths = new ZBuffer(Width, Height);
		world.Draw(screen, depths);
		var (sheetWidth, sheet) = ReadPpm(view);
		int wrong = 0;
		for (int y = 0; y < Height; ++y)
		{
			var row = screen.Row(y);
			for (int x = 0; x < Width; ++x)
			{
				int at = ((Top + y) * sheetWidth + Left + x) * 3;
				if (row[x] != new Pixel(sheet[at], sheet[at + 1], sheet[at + 2])) { ++wrong; }
			}
		}
		Expect("pixels unlike make_pack.py --view's", wrong, 0);
		int processors = Threads.count;
		foreach (int count in new[] { 1, 2, 12, 64 })
		{
			Threads.count = count;
			var shown = new Shown(Width, Height);
			world.Draw(shown.backbuffer, depths);
			shown.Present();
			Expect($"pixels drawn on {count} threads unlike those", shown.Unlike(screen), 0);
			shown.Dispose();
		}
		Threads.count = processors;

		// The three discs before the camera, whose hits are where they are: half a disc of 1 by 1 away at most.
		var picked = new HashSet<Node>();
		for (int y = 0; y < Height; y += 8)
		{
			for (int x = 0; x < Width; x += 8)
			{
				var hit = new Hit { t = Fixed.MaxValue };
				var node = world.Pick(x, y, ref hit);
				if (node != world.Pick(x, y)) { Expect("a pick with a hit", node.handle, world.Pick(x, y).handle); }
				if (!node.exists) { continue; }
				picked.Add(node);
				Expect("a hit's column", Math.Abs((float)(hit.point.x - node.Transform().t.x)) <= 0.51f, true);
			}
		}
		Expect("how many nodes are picked", picked.Count, 3);
		Span<ushort> read = new ushort[4];
		depths.Read(0, 0, 2, 2, read);
		Throws<ArgumentException>("depths without room", "needs 9", () => depths.Read(0, 0, 3, 3, new ushort[4]));
		world.Dispose();
		depths.Dispose();
		screen.Dispose();
		pack.Dispose();
	}

	// A binary PPM's size and its pixels, 3 bytes each, whose last bytes the file is.
	private static (int, byte[]) ReadPpm(string path)
	{
		var file = File.ReadAllBytes(path);
		var size = System.Text.Encoding.ASCII.GetString(file, 0, 32).Split(new[] { ' ', '\n' }, 4);
		int width = int.Parse(size[1]), bytes = width * int.Parse(size[2]) * 3;
		return (width, file.AsSpan(file.Length - bytes).ToArray());
	}

	private static void ChecksNodes(byte[] bytes)
	{
		var pack = Assets.Load(bytes);
		Expect("the pack's meshes", pack.Count<Mesh>(), 4);
		var names = new SortedSet<string>();
		for (int i = 0; i < pack.Count<Mesh>(); ++i)
		{
			var listed = pack.At<Mesh>(i, out uint id);
			names.Add(pack.Name(id));
			Expect("a listed mesh", listed, pack.Get<Mesh>(id));
		}
		Expect("their names", string.Join(" ", names), "added blended spread tiled");
		var mesh = pack.Get<Mesh>("tiled");
		Expect("its id in C#", mesh, pack.Get<Mesh>(HarnessAssets.MESH_TILED));
		Expect("a mesh's submeshes", mesh.value.submeshesCount > 0 && mesh.value.submeshes[0].material.exists, true);

		var world = new World(default);
		Expect("an empty world's root", (world.root.exists, world.root.firstChild.exists, world.camera.exists), (true, false, false));
		var group = world.AddGroup();
		var node = world.AddMesh(mesh, group);
		Expect("where a node is", (node.parent, group.firstChild, node.kind, group.parent), (group, node, NodeKind.Mesh, world.root));
		Expect("what it holds", node.mesh, mesh);
		group.placement.position = new Vector3(1, 2, 3);
		node.placement.position.y = 0.5f;
		Expect("a node's transform", node.Transform().t.y, 2.5f);
		Expect("a node not found", world.root.Find("nothing").exists, false);
		node.UnshareMaterial(0).value.transparency = 0.5f;
		Expect("a node's own material", (node.Material(0).value.transparency, mesh.value.submeshes[0].material.value.transparency), ((Fixed)0.5f, (Fixed)0));

		var lamp = world.Instantiate(pack.Get<Prefab>("lamp_post"));
		var spawn = lamp.Find(HarnessAssets.NODE_SPAWN_POINT);
		Expect("an instance's node", (lamp.parent, spawn.exists), (world.root, true));
		spawn.id = 77;
		Expect("a node with another id", (lamp.Find(77), lamp.Find("Spawn Point").exists), (spawn, false));
		spawn.Play(HarnessAssets.PREFAB_LAMP_POST_CLIP_SPIN, 0.25f);
		Expect("the clip that plays", spawn.Animator().value.clip, HarnessAssets.PREFAB_LAMP_POST_CLIP_SPIN);
		var other = new World(default);
		Throws<ArgumentException>("a node of another world", "another SR.World", () => other.AddGroup(group));
		var eye = other.AddGroup();
		Throws<InvalidOperationException>("a group's mesh", "holds a Group", () => { var _ = eye.mesh; });
		other.Dispose();
		Expect("a node of a world disposed of", CopyExists(eye), false);

		node.Remove();
		Expect("a removed node", node.exists, false);
		Throws<InvalidOperationException>("moving it", "removed", () => node.placement.position = default);
		world.Dispose();
		pack.Dispose();
	}

	// Its world's handle is a copy of the one that was disposed of.
	private static bool CopyExists(Node node)
	{
		try { return node.exists; }
		catch (ObjectDisposedException) { return false; }
	}

	private delegate void DrawCallback(Native.sr_backbuffer_t* backbuffer, void* data);

	private static Backbuffer _bitmap;

	// What IL2CPP lets C call is static, and says so.
	[AOT.MonoPInvokeCallback(typeof(DrawCallback))]
	private static void DrawsWrongly(Native.sr_backbuffer_t* backbuffer, void* data)
	{
		Asserts("an assert in a callback", "bitmap", () => _bitmap.DrawPolyline(new Point[2], default));
	}

	private static void ChecksMistakes(byte[] bytes)
	{
		var pack = Assets.Load(bytes);
		var mesh = pack.Get<Mesh>("tiled");
		var screen = new Backbuffer(64, 64);
		var depths = new ZBuffer(64, 64);
		Asserts("a near plane of 0", "assertion failed: near", () => Projection.Perspective(60, 1, 0, 10));
		var camera = new Camera { transform = Transform.Identity(), projection = Projection.Perspective(60, 1, 1, 10), halfWidth = 32, halfHeight = 32 };
		var lighting = new Lighting { ambient = new Color(1, 1, 1) };
		var model = Transform.Identity();
		model.Translate(0, 0, -3);
		screen.Clear(depths, default);
		screen.DrawMesh(depths, camera, lighting, mesh, null, model);
		screen.DrawMesh(depths, camera, lighting, mesh, null, model, new Material { diffuse = new Color(1, 0, 0) }, fade: 0.5f);
		var twoLights = lighting;
		twoLights.lights[1] = new Light { transform = Transform.Identity(), color = new Color(1, 1, 1) };
		Throws<IndexOutOfRangeException>("a fifth light", "", () => twoLights.lights[4] = default);
		Throws<ArgumentNullException>("no mesh", "SR.Ref<Mesh>", () => screen.DrawMesh(depths, camera, lighting, default, null, model));
		Throws<ArgumentOutOfRangeException>("a column that doesn't fit", "-32768 to 32767", () => screen.DrawPixel(40000, 0, default));
		Throws<ArgumentException>("a mesh that isn't there", "no Mesh called 'nothing'", () => pack.Get<Mesh>("nothing"));
		Throws<ArgumentException>("a type that no pack has", "GetTexture", () => pack.Get<Backbuffer>("tiled"));
		Throws<InvalidDataException>("a damaged pack", "doesn't load", () => Assets.Load(new byte[100]));

		// A bitmap has no lines, which sr_draw_polyline() asserts. What calls back into C# is entered twice,
		// and its own assert must still find its way back.
		var bitmap = _bitmap = Backbuffer.Bitmap(8, 8);
		DrawCallback inside = DrawsWrongly;
		Native.sr_draw_callback(screen.native, 0, 63, Marshal.GetFunctionPointerForDelegate(inside), null, 0);
		GC.KeepAlive(inside);
		Asserts("an assert after a callback", "bitmap", () => bitmap.DrawPolyline(new Point[2], default));

		// Of its own memory, large and small, and of others'.
		var big = new Backbuffer(1000, 1000);
		foreach (var disposed in new[] { bitmap, big })
		{
			var (first, copy) = (disposed, disposed);
			first.Dispose();
			Expect("a handle that disposed", first.exists, false);
			first.Dispose();
			Throws<InvalidOperationException>("no backbuffer", "no SR.Backbuffer", () => first.Clear(default));
			Throws<ObjectDisposedException>("a copy", "SR.Backbuffer", () => copy.Clear(default));
			Throws<InvalidOperationException>("disposing twice", "disposed of already", () => copy.Dispose());
		}
		var texture = mesh.value.submeshes[0].material.value.diffuseMap;
		Expect("a pack's texture", texture.width > 0, true);
		Throws<InvalidOperationException>("disposing of a pack's texture", "isn't yours", () => texture.Dispose());

		// Their memory is let go in the end.
		for (int i = 0; i < 2000; ++i)
		{
			new Backbuffer(1000, 1000).Dispose();
			new ZBuffer(8, 8).Dispose();
		}
		Expect("what isn't disposed of", Library.Undisposed(), "1 SR.Assets, 1 SR.Backbuffer, 1 SR.ZBuffer");
		screen.Dispose();
		depths.Dispose();
		pack.Dispose();
		Expect("what isn't disposed of now", Library.Undisposed(), null);
	}

	// Writes over what earlier calls left on the stack.
	private static int Overwrites()
	{
		var bytes = stackalloc byte[8192];
		for (int i = 0; i < 8192; ++i) { bytes[i] = 0xa5; }
		return bytes[4096];
	}

	private static void ChecksQueue(byte[] bytes)
	{
		const int Size = 64;
		Expect("how many threads there are at first", Threads.count, Math.Min(Environment.ProcessorCount, 64));
		Throws<ArgumentOutOfRangeException>("no threads", "from 1 to 64", () => Threads.count = 0);
		Throws<ArgumentOutOfRangeException>("too many threads", "from 1 to 64", () => Threads.count = 65);

		var pack = Assets.Load(bytes);
		var mesh = pack.Get<Mesh>("tiled");
		var screen = new Backbuffer(Size, Size);
		var depths = new ZBuffer(Size, Size);
		var shown = new Shown(Size, Size);
		var shownDepths = new ZBuffer(Size, Size);
		var camera = new Camera { transform = Transform.Identity(), projection = Projection.Perspective(60, 1, 1, 10), halfWidth = Size / 2, halfHeight = Size / 2 };
		var lighting = new Lighting { ambient = new Color(1, 1, 1) };
		var sprite = pack.At<Sprite>(0, out _);
		Pixel blue = new (0, 0, 255);

		// The mesh's front is towards -z: half a turn, to see it.
		Transform At(float x, float y)
		{
			var model = Transform.Identity();
			model.Translate(x, y, -4);
			model.RotateY(0, -1);
			return model;
		}

		// Each mesh and sprite in a material and a fog of its own, which are on the stack.
		void DrawAll(Backbuffer into, ZBuffer with)
		{
			into.Clear(with, blue);
			for (int i = 0; i < 40; ++i)
			{
				var color = new Color((40 - i) / 40.0f, i / 40.0f, 0.5f);
				var fog = new Fog { color = new ColorRGB { r = (byte)(i * 6), g = 90, b = 200 }, nearDistance = 2, farDistance = 5 + i / 8 };
				into.DrawMesh(with, camera, lighting, mesh, null, At(i % 8 * 0.5f - 2, i / 8 * 0.6f - 1.5f), new Material { diffuse = color }, fog: fog);
				if (i % 4 != 0) { continue; }
				var instances = stackalloc SpriteInstance[1];
				instances[0] = new SpriteInstance { sprite = sprite, position = new Vector3(i * 0.05f - 1, 1, -3) };
				into.DrawSprites(with, camera, new ReadOnlySpan<SpriteInstance>(instances, 1), fog);
			}
		}

		void DrawPlain(Backbuffer into, ZBuffer with, Ref<Mesh> plain)
		{
			into.Clear(with, blue);
			for (int i = 0; i < 40; ++i) { into.DrawMesh(with, camera, lighting, plain, null, At(i % 8 * 0.5f - 2, i / 8 * 0.6f - 1.5f)); }
		}

		DrawAll(screen, depths);
		Expect("whether the meshes show", Count(screen, blue) < Size * Size * 3 / 4, true);
		DrawAll(shown.backbuffer, shownDepths);
		Overwrites();
		shown.Present();
		Expect("pixels in a queued material and fog unlike those drawn at once", shown.Unlike(screen), 0);

		// Reading a row or depths draws what is queued, over what was there.
		shown.backbuffer.Clear(default(Pixel));
		DrawAll(shown.backbuffer, shownDepths);
		Expect("a row of what is queued", shown.backbuffer.Row(Size / 2).SequenceEqual(screen.Row(Size / 2)), true);
		DrawAll(shown.backbuffer, shownDepths);
		ushort[] read = new ushort[Size * Size], wanted = new ushort[Size * Size];
		shownDepths.Read(0, 0, Size, Size, read);
		depths.Read(0, 0, Size, Size, wanted);
		Expect("the depths of what is queued", read.AsSpan().SequenceEqual(wanted), true);

		// What it is drawn with can go once it is queued.
		DrawPlain(screen, depths, mesh);
		var brief = new ZBuffer(Size, Size);
		DrawPlain(shown.backbuffer, brief, mesh);
		brief.Dispose();
		shown.Present();
		Expect("pixels unlike them once the z-buffer is disposed of", shown.Unlike(screen), 0);
		var briefPack = Assets.Load(bytes);
		var briefMesh = briefPack.Get<Mesh>("tiled");
		DrawPlain(shown.backbuffer, shownDepths, briefMesh);
		briefPack.Dispose();
		*briefMesh.pointer = default;   // As its memory would be used again. It is still there: sr_unity.c keeps what is freed for a while.
		shown.Present();
		Expect("pixels unlike them once the pack is disposed of", shown.Unlike(screen), 0);

		// Queued in one that is the texture of what is drawn elsewhere.
		var portal = new Backbuffer(Size, Size);
		void DrawPortal(Backbuffer image)
		{
			portal.Clear(depths, default);
			var model = At(0, 0);
			model.t.z = -2;
			portal.DrawMesh(depths, camera, lighting, mesh, null, model, new Material { diffuse = new Color(1, 1, 1), diffuseMap = image });
		}
		DrawPortal(screen);
		var wantedPortal = new Pixel[Size * Size];
		for (int y = 0; y < Size; ++y) { portal.Row(y).CopyTo(wantedPortal.AsSpan(y * Size)); }
		shown.backbuffer.Clear(default(Pixel));
		DrawPlain(shown.backbuffer, shownDepths, mesh);
		DrawPortal(shown.backbuffer);
		bool same = true;
		for (int y = 0; y < Size; ++y) { same &= portal.Row(y).SequenceEqual(wantedPortal.AsSpan(y * Size, Size)); }
		Expect("whether a mesh shows what was queued in its texture", same, true);
		portal.Dispose();

		if (HasAsserts)
		{
			// Wrong only once it is drawn, by a job, among others that aren't.
			var broken = (Mesh*)Marshal.AllocHGlobal(sizeof(Mesh));
			*broken = mesh.value;
			broken->positionsRangeLog2 = 100;
			DrawPlain(screen, depths, mesh);
			int processors = Threads.count;
			foreach (int count in new[] { 1, 12 })
			{
				Threads.count = count;
				shown.Present();    // Its frames are on as many from here on.
				for (int frame = 0; frame < 20; ++frame)
				{
					shown.backbuffer.Scissor(8, 8, 40, 40);
					DrawPlain(shown.backbuffer, shownDepths, mesh);
					shown.backbuffer.DrawMesh(shownDepths, camera, lighting, new Ref<Mesh>(broken), null, At(0, 0));
					DrawPlainAfter();
					shown.backbuffer.ScissorReset();
					if (frame % 2 == 0) { Throws<AssertException>($"an assert in the queue on {count} threads", "positions_range_log2", () => shown.Present()); }
					else { Throws<AssertException>($"an assert in the queue at a 2D call on {count} threads", "positions_range_log2", () => shown.backbuffer.DrawPixel(0, 0, blue)); }
					Expect("the scissor after it", (shown.backbuffer.scissorX0, shown.backbuffer.scissorY0, shown.backbuffer.scissorX1, shown.backbuffer.scissorY1), (0, 0, Size - 1, Size - 1));
					DrawPlain(shown.backbuffer, shownDepths, mesh);
					shown.Present();
					Expect("pixels of the frame after it unlike those", shown.Unlike(screen), 0);
				}
			}
			Threads.count = processors;
			Marshal.FreeHGlobal((IntPtr)broken);

			// Or in a clear with nothing after it, which another scissor than the one now is queued with.
			var small = new ZBuffer(Size / 2, Size);
			shown.backbuffer.Scissor(8, 8, 40, 40);
			shown.backbuffer.Clear(shownDepths, blue, depth: small);
			shown.backbuffer.ScissorReset();
			Throws<AssertException>("an assert in a clear that is queued alone", "source->width", () => shown.Present());
			Expect("the scissor after that", (shown.backbuffer.scissorX0, shown.backbuffer.scissorY0, shown.backbuffer.scissorX1, shown.backbuffer.scissorY1), (0, 0, Size - 1, Size - 1));
			DrawPlain(shown.backbuffer, shownDepths, mesh);
			shown.Present();
			Expect("pixels of the frame after that unlike those", shown.Unlike(screen), 0);
			small.Dispose();
		}

		void DrawPlainAfter()
		{
			for (int i = 0; i < 40; ++i) { shown.backbuffer.DrawMesh(shownDepths, camera, lighting, mesh, null, At(i % 8 * 0.5f - 2, 0)); }
		}

		shown.Dispose();
		shownDepths.Dispose();
		screen.Dispose();
		depths.Dispose();
		pack.Dispose();
	}

	private static void ChecksGarbage(byte[] bytes)
	{
		var pack = Assets.Load(bytes);
		var world = new World(pack.Get<Scene>("yard"));
		var screen = new Backbuffer(16, 16);
		var depths = new ZBuffer(16, 16);
		var shown = new Shown(16, 16);
		void Frame()
		{
			world.Advance(0.01f);
			world.Draw(screen, depths);
			screen.DrawText("a frame", 0, 0, Font.BuiltIn, new Pixel(255, 255, 255));
			world.Draw(shown.backbuffer, depths);
			shown.Present();
			world.root.Find("Main Camera").placement.position.x += 0.01f;
		}
		Frame();
		long before = GC.GetAllocatedBytesForCurrentThread();
		for (int i = 0; i < 100; ++i) { Frame(); }
		Expect("the garbage of 100 frames, in bytes", GC.GetAllocatedBytesForCurrentThread() - before, 0);
		world.Dispose();
		shown.Dispose();
		screen.Dispose();
		depths.Dispose();
		pack.Dispose();
	}

#if UNITY_EDITOR
	// Whether a library is still loaded, and how many threads this process has.
#if UNITY_EDITOR_WIN
	[DllImport("kernel32", CharSet = CharSet.Unicode)] private static extern IntPtr GetModuleHandleW(string path);
	[DllImport("kernel32")] private static extern uint GetCurrentProcessId();
	[DllImport("kernel32")] private static extern IntPtr CreateToolhelp32Snapshot(uint what, uint process);
	[DllImport("kernel32")] private static extern int Thread32First(IntPtr snapshot, uint* entry);
	[DllImport("kernel32")] private static extern int Thread32Next(IntPtr snapshot, uint* entry);
	[DllImport("kernel32")] private static extern int CloseHandle(IntPtr handle);

	private static bool IsLoaded(string path) => GetModuleHandleW(path) != IntPtr.Zero;

	private static int ProcessThreads()
	{
		// A THREADENTRY32: its size is its first number and the thread's process its fourth.
		const uint Threads = 4, Numbers = 7;
		var entry = stackalloc uint[(int)Numbers];
		entry[0] = Numbers * sizeof(uint);
		var snapshot = CreateToolhelp32Snapshot(Threads, 0);
		int count = 0;
		for (int more = Thread32First(snapshot, entry); more != 0; more = Thread32Next(snapshot, entry)) { if (entry[3] == GetCurrentProcessId()) { ++count; } }
		CloseHandle(snapshot);
		return count;
	}
#elif UNITY_EDITOR_LINUX
	[DllImport("libdl.so.2")] private static extern IntPtr dlopen(string path, int mode);
	[DllImport("libdl.so.2")] private static extern int dlclose(IntPtr library);
	private const int Now = 2, NoLoad = 4;  // Only if it is loaded already.

	private static bool IsLoaded(string path) => Closed(dlopen(path, Now | NoLoad));

	private static int ProcessThreads() => Directory.GetDirectories("/proc/self/task").Length;
#else
	[DllImport("/usr/lib/libSystem.B.dylib")] private static extern IntPtr dlopen(string path, int mode);
	[DllImport("/usr/lib/libSystem.B.dylib")] private static extern int dlclose(IntPtr library);
	[DllImport("/usr/lib/libSystem.B.dylib")] private static extern int proc_pidinfo(int pid, int flavor, ulong argument, void* info, int size);
	[DllImport("/usr/lib/libSystem.B.dylib")] private static extern int getpid();
	private const int NoLoad = 0x10;        // Only if it is loaded already.

	private static bool IsLoaded(string path) => Closed(dlopen(path, NoLoad));

	private static int ProcessThreads()
	{
		// proc_taskinfo's pti_threadnum.
		const int TaskInfo = 4, Size = 96, At = 84;
		var info = stackalloc byte[Size];
		return proc_pidinfo(getpid(), TaskInfo, 0, info, Size) == Size ? *(int*)(info + At) : throw new InvalidOperationException("proc_pidinfo() fails.");
	}
#endif

#if !UNITY_EDITOR_WIN
	// Whether there was a library. dlopen() counts as one more use of it, which would keep it loaded.
	private static bool Closed(IntPtr library) => library != IntPtr.Zero && dlclose(library) == 0;
#endif

	// As before script reloads, with things left undisposed of, 3D queued and threads started.
	private static void ChecksClosing(byte[] bytes)
	{
		Library.Close();
#if UNITY_2022_3_OR_NEWER
		// Unity's own threads come and go.
		void ExpectThreads(string what, int wanted) { }
#else
		// The system still counts a thread for some milliseconds after it has been joined.
		System.Threading.Thread.Sleep(100);
		int threads = ProcessThreads();
		void ExpectThreads(string what, int wanted)
		{
			for (int wait = 0; wait < 1000 && ProcessThreads() - threads != wanted; ++wait) { System.Threading.Thread.Sleep(1); }
			Expect(what, ProcessThreads() - threads, wanted);
		}
#endif
		for (int i = 0; i < 3; ++i)
		{
			Threads.count = 8;
			var pack = Assets.Load(bytes);
			Expect("a pack after closing", pack.Count<Scene>(), 1);
			var world = new World(pack.Get<Scene>("yard"));
			var depths = new ZBuffer(1000, 1000);
			var shown = new Shown(1000, 1000);
			world.Draw(shown.backbuffer, depths);
			shown.Present();
			world.Draw(shown.backbuffer, depths);
			ExpectThreads("the threads that drawing on 8 started", 7);
			var loaded = Library.loaded;
			Expect("whether the library is loaded", IsLoaded(loaded), true);
			Library.Close();
			ExpectThreads("those left after closing", 0);
			Expect("what is left after closing", Library.Undisposed(), null);
			// Otherwise a rebuilt one would never be loaded.
			Expect("whether the library is loaded after closing", IsLoaded(loaded), false);
			Expect("whether its file is there, but for Windows' copy", File.Exists(loaded), loaded == Library.path);
		}
	}
#endif
}
