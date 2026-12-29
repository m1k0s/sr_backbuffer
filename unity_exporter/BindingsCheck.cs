// Checks the C# bindings (package/Runtime) and their library (native/build.sh) without Unity, on Mono:
//
//   mono BindingsCheck.exe LIBRARY PACK VIEW SECONDS
//
// - Every struct is laid out in C# as in C.
// - PACK's first scene, SECONDS into its animations, is VIEW's: the .ppm that make_pack.py --view PACK
//   VIEW --time SECONDS --xrgb8888 drew.
// - The 2D calls' arguments reach the library in their order, by what they draw.
// - What a caller does wrong is an exception, and the library works on after it: a failed assert, one
//   under a callback, an object disposed of twice or used after it, a number that doesn't fit.
// - Drawing allocates nothing for the garbage collector.
//
// PACK is PackCheck.cs's, and HarnessAssets the ids that it wrote in C#. Prints what is wrong, and exits with 1 for anything.
//
// PlayerCheck.cs runs it in players too, whose library is their own. A released one's has no asserts.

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

#if UNITY_STANDALONE_OSX && !DEVELOPMENT_BUILD
	private const bool HasAsserts = false;
#else
	private const bool HasAsserts = true;
#endif

	// A call that breaks its contract, which only asserts catch.
	private static void Asserts(string what, string says, Action action)
	{
		if (HasAsserts) { Throws<AssertException>(what, says, action); }
	}

	internal static int Main(string[] args)
	{
#if !UNITY_STANDALONE_OSX
		Library.path = Path.GetFullPath(args[0]);
#endif
		var pack = File.ReadAllBytes(args[1]);
		ChecksLayouts();
		ChecksValues();
		ChecksDrawing();
		ChecksScene(pack, args[2], (int)Math.Round(float.Parse(args[3], System.Globalization.CultureInfo.InvariantCulture) * 4096));
		ChecksNodes(pack);
		ChecksMistakes(pack);
#if !ENABLE_IL2CPP
		ChecksGarbage(pack);    // IL2CPP can't count what is allocated: it stops the program.
#endif
#if !UNITY_STANDALONE_OSX
		ChecksClosing(pack);
#endif
		if (_wrong == 0) { Console.WriteLine($"the C# bindings draw the same {Width} x {Height} pixels, and refuse what they should"); }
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
		Expect("a pixel", orange.bits, 0xff8000u);
		Expect("a pixel's green", ((Color32)orange).g, (byte)128);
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
		Throws<InvalidOperationException>("disposing of a texture's backbuffer", "isn't yours", () => shown.backbuffer.Dispose());
		shown.Dispose();
	}

	// What SR.Texture is but for its Texture2D, which is Unity's own C++.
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

	private static void ChecksGarbage(byte[] bytes)
	{
		var pack = Assets.Load(bytes);
		var world = new World(pack.Get<Scene>("yard"));
		var screen = new Backbuffer(16, 16);
		var depths = new ZBuffer(16, 16);
		void Frame()
		{
			world.Advance(0.01f);
			world.Draw(screen, depths);
			screen.DrawText("a frame", 0, 0, Font.BuiltIn, new Pixel(255, 255, 255));
			world.root.Find("Main Camera").placement.position.x += 0.01f;
		}
		Frame();
		long before = GC.GetAllocatedBytesForCurrentThread();
		for (int i = 0; i < 100; ++i) { Frame(); }
		Expect("the garbage of 100 frames, in bytes", GC.GetAllocatedBytesForCurrentThread() - before, 0);
		world.Dispose();
		screen.Dispose();
		depths.Dispose();
		pack.Dispose();
	}

#if !UNITY_STANDALONE_OSX
	[DllImport("/usr/lib/libSystem.B.dylib")] private static extern IntPtr dlopen(string path, int mode);
	private const int NoLoad = 0x10;    // Only if it is loaded already.

	// As before a script reload, with things left undisposed of.
	private static void ChecksClosing(byte[] bytes)
	{
		var pack = Assets.Load(bytes);
		var world = new World(pack.Get<Scene>("yard"));
		var screen = new Backbuffer(1000, 1000);
		Library.Close();
		Expect("what is left after closing", Library.Undisposed(), null);
		// Otherwise a rebuilt one would never be loaded.
		Expect("whether the library is gone", dlopen(Library.path, NoLoad), IntPtr.Zero);
		pack = Assets.Load(bytes);
		Expect("a pack after it", pack.Count<Scene>(), 1);
		pack.Dispose();
		Library.Close();
		GC.KeepAlive((world, screen));
	}
#endif
}
