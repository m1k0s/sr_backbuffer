// Checks what a .srpack's inspector shows (package/Editor/PackContents.cs) and its thumbnail (PackPicture.cs)
// without Unity, on Mono, compiled with those two files:
//
//   mono InspectorCheck.exe LIBRARY PACK OTHER_PACKS...
//
// PACK is PackCheck.cs's, whose contents are Wanted and whose scene shows one disc, above the middle and left of
// it. Each of the others must have contents and a picture too: one of meshes alone and one of fonts are drawn in
// another way than a scene.
//
//   mono InspectorCheck.exe LIBRARY --show PACK PICTURE.ppm
//
// prints what is in any pack, and draws its thumbnail, to look at.

using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using SrBackbuffer.Editor;
using Color32 = UnityEngine.Color32;

internal static class InspectorCheck
{
	private const int Size = 256;

	private const string Wanted = @"Scenes (1)
  yard: 5 nodes, 1 light, 1 camera, 1 animation, fog
Prefabs (1)
  lamp_post: 11 nodes, 8 triangles, 1 light, 2 particle systems, 3 animations
Meshes (4)
  added: 4 vertices, 2 triangles
  blended: 4 vertices, 2 triangles
  spread: 4 vertices, 2 triangles
  tiled: 4 vertices, 2 triangles
Sprites (2)
  disc: 1 x 1 units
  flame: 0.4 x 0.4 units
Sprite Sheets (2)
  disc: 1 frame of 16 x 16
  flame: 1 frame of 16 x 16
Textures (4)
  disc: 16 x 16, keyed
  fading: 16 x 16, alpha
  fading_2: 16 x 16
  quarters: 16 x 16, mipmaps
Materials (4)
  added: texture fading_2, added
  blended: texture fading, blended
  spread: texture quarters
  tiled: texture quarters
Animation Clips (5)
  lamp_post/2/idle: 0 s, 1 key frame
  lamp_post/burn: 0 s, 1 key frame
  lamp_post/idle: 0 s, 1 key frame
  lamp_post/spin: 1 s, loops, 4 key frames
  yard/day: 0 s, 1 key frame
";

	private static int _wrong;

	private static void Expect(string what, string value, string wanted)
	{
		if (value == wanted) return;
		Console.Error.WriteLine($"InspectorCheck: {what}:\n{value}\nnot:\n{wanted}");
		++_wrong;
	}

	private static string Text(PackContents contents)
	{
		var text = new StringBuilder();
		foreach (var group in contents.groups)
		{
			text.Append($"{group.title} ({group.items.Count})\n");
			foreach (var item in group.items) { text.Append($"  {item.name}: {item.details}\n"); }
		}
		return text.ToString();
	}

	// How much of a picture isn't of the colour in its corner, in hundredths.
	private static int Covered(Color32[] pixels)
	{
		int covered = 0;
		foreach (var pixel in pixels) { if (!pixel.Equals(pixels[0])) { ++covered; } }
		return covered * 100 / pixels.Length;
	}

	private static void WritePpm(string path, Color32[] pixels)
	{
		using var file = File.Create(path);
		var header = Encoding.ASCII.GetBytes($"P6\n{Size} {Size}\n255\n");
		file.Write(header, 0, header.Length);
		for (int y = Size - 1; y >= 0; --y)
		{
			for (int x = 0; x < Size; ++x)
			{
				var pixel = pixels[y * Size + x];
				file.Write(new[] { pixel.r, pixel.g, pixel.b }, 0, 3);
			}
		}
	}

	private static (string text, Color32[] pixels) Read(string path, Dictionary<uint, string> names)
	{
		var pack = SR.Assets.Load(File.ReadAllBytes(path));
		try { return (Text(new PackContents(pack, names)), PackPicture.Draw(pack, Size)); }
		finally { pack.Dispose(); }
	}

	private static int Main(string[] args)
	{
		SR.Library.path = Path.GetFullPath(args[0]);
		var none = new Dictionary<uint, string>();
		if (args[1] == "--show")
		{
			var (shown, picture) = Read(args[2], none);
			Console.Write(shown);
			if (picture != null) { WritePpm(args[3], picture); }
			return 0;
		}

		var (text, pixels) = Read(args[1], none);
		Expect("the pack's contents are", text, Wanted.Replace("\r", ""));
		// Its rows are Unity's, the bottom one first.
		const int Left = 72, Top = 68;
		bool Drawn(int x, int y) => !pixels[(Size - 1 - y) * Size + x].Equals(pixels[0]);
		Expect("whether the disc is where it should be, mirrored and upside down", $"{Drawn(Left, Top)} {Drawn(Size - 1 - Left, Top)} {Drawn(Left, Size - 1 - Top)}", "True False False");
		for (int i = 2; i < args.Length; ++i)
		{
			var (other, drawn) = Read(args[i], none);
			var file = Path.GetFileName(args[i]);
			if (other.Length == 0) { Expect($"{file}'s contents", "none", "some"); }
			int covered = drawn != null ? Covered(drawn) : 0;
			if (covered < 5) { Expect($"{file}'s picture", $"{covered}% covered", "5% or more"); }
			// A pack without names takes those that it is given, and shows an id without one.
			int id = other.IndexOf("0x", StringComparison.Ordinal);
			if (id < 0) continue;
			var hex = other.Substring(id, 10);
			var (named, _) = Read(args[i], new Dictionary<uint, string> { { Convert.ToUInt32(hex, 16), "given" } });
			if (!named.Contains("  given: ") || named.Contains(hex)) { Expect($"{file} with a name for {hex}", named, "that name in place of the id"); }
		}
		var left = SR.Library.Undisposed();
		if (left != null) { Expect("what wasn't disposed of", left, "nothing"); }
		if (_wrong == 0) { Console.WriteLine($"the inspector lists the pack's contents, and draws {args.Length - 1} packs' thumbnails"); }
		return _wrong == 0 ? 0 : 1;
	}
}
