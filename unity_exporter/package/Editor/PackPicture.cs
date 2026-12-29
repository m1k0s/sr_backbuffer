using System;
using UnityEngine;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// Draws a pack's thumbnail with the library: its first scene, or else several of its prefabs, of its meshes, or
	/// of its images. It uses the bindings and nothing of the editor's, so that InspectorCheck.cs can check it outside
	/// Unity.
	/// </summary>
	internal static unsafe class PackPicture
	{
		// The assets of a pack without a scene are in a square grid of at most this many a side.
		private const int MostColumns = 3;

		// The picture is drawn this many times larger each way, then averaged, which smooths its edges.
		private const int Oversampling = 2;

		// Half a second, by when particles have been born, in steps as short as a game's.
		private const int Steps = 16;
		private const float StepSeconds = 1.0f / 32.0f;

		// As pack_viewer starts: its background, and its camera in front, a little to the side and above, as
		// models face -z.
		private static readonly Color32 Background = new (30, 34, 46, 255);
		private const float Yaw = -150.0f, Pitch = 20.0f, FieldOfView = 50.0f;

		/// <summary>Draws a pack's picture.</summary>
		/// <param name="size">How many pixels it has each way.</param>
		/// <returns>Its pixels as a Texture2D has them, the bottom row first, or null for a pack with nothing to see.</returns>
		public static Color32[] Draw(SR.Assets pack, int size)
		{
			int side = size * Oversampling;
			var picture = new SR.Backbuffer(side, side);
			try
			{
				picture.Clear(Background);
				if (!DrawScene(pack, picture) && !DrawGrid(pack, picture)) return null;
				return Smaller(picture, size);
			}
			finally { picture.Dispose(); }
		}

		// The average of the pixels that each one covers, bottom row first.
		private static Color32[] Smaller(SR.Backbuffer picture, int size)
		{
			var pixels = new Color32[size * size];
			const int Covered = Oversampling * Oversampling;
			for (int y = 0; y < size; ++y)
			{
				for (int x = 0; x < size; ++x)
				{
					int r = Covered / 2, g = Covered / 2, b = Covered / 2;
					for (int i = 0; i < Oversampling; ++i)
					{
						var row = picture.Row(y * Oversampling + i);
						for (int j = 0; j < Oversampling; ++j)
						{
							Color32 color = row[x * Oversampling + j];
							r += color.r;
							g += color.g;
							b += color.b;
						}
					}
					pixels[(size - 1 - y) * size + x] = new Color32((byte)(r / Covered), (byte)(g / Covered), (byte)(b / Covered), 255);
				}
			}
			return pixels;
		}

		// Worlds ----------------------------------------------------------------------------------

		private static bool DrawScene(SR.Assets pack, SR.Backbuffer into)
		{
			if (pack.Count<SR.Scene>() == 0) return false;
			var world = new SR.World(pack.At<SR.Scene>(0, out _));
			try
			{
				// One that clears nothing draws over the game's picture, which isn't here.
				if (world.clear != SR.SceneClear.Color) { world.backgroundColor = Background; }
				DrawWorld(world, into);
			}
			finally { world.Dispose(); }
			return true;
		}

		private static void DrawPrefab(SR.Ref<SR.Prefab> prefab, SR.Backbuffer into)
		{
			bool lit = false;
			for (int i = 0; i < prefab.value.lightsCount; ++i) { lit |= prefab.value.lights[i].type != SR.NodeLightType.Ambient; }
			DrawAlone(world => world.Instantiate(prefab), lit, into);
		}

		// Draws what add adds to an empty world, with pack_viewer's lights unless it is lit already.
		private static void DrawAlone(Action<SR.World> add, bool lit, SR.Backbuffer into)
		{
			var lights = stackalloc SR.NodeLight[2];
			lights[0] = new SR.NodeLight { type = SR.NodeLightType.Directional, color = new SR.Color(1, 1, 1) };
			lights[1] = new SR.NodeLight { type = SR.NodeLightType.Ambient, color = new SR.Color(0.2f, 0.2f, 0.2f) };
			var world = new SR.World(default);
			try
			{
				world.backgroundColor = Background;
				add(world);
				if (!lit)
				{
					var sun = world.AddLight(new SR.Ref<SR.NodeLight>(&lights[0]));
					sun.placement.rotation = SR.Quaternion.Multiply(SR.Quaternion.Rotation(Yaw + 30.0f, 0, 1, 0), SR.Quaternion.Rotation(-Pitch - 20.0f, 1, 0, 0));
					world.AddLight(new SR.Ref<SR.NodeLight>(&lights[1]));
				}
				DrawWorld(world, into);
			}
			finally { world.Dispose(); }
		}

		// Draws a world through its own camera, or if it has none through one that sees all of it.
		private static void DrawWorld(SR.World world, SR.Backbuffer into)
		{
			var zBuffer = new SR.ZBuffer(into.width, into.height);
			try
			{
				world.clear = SR.SceneClear.Color;
				for (int i = 0; i < Steps; ++i) { world.Advance(StepSeconds); }
				world.Draw(into, zBuffer, world.camera.exists ? null : CameraAround(world, into));
			}
			finally { zBuffer.Dispose(); }
		}

		private static Vector3 Float(in SR.Vector3 v) => new ((float)v.x, (float)v.y, (float)v.z);

		// The camera that has all that can be seen of a world in its picture, and as large as fits.
		private static SR.Camera CameraAround(SR.World world, SR.Backbuffer into)
		{
			var low = Vector3.positiveInfinity;
			var high = Vector3.negativeInfinity;
			bool skip;
			for (var node = world.root; node.exists; node = world.root.Next(node, skip))
			{
				skip = !node.visible;
				if (skip || !BoxOf(node, out var center, out var extents)) continue;
				var transform = node.Transform();
				for (int corner = 0; corner < 8; ++corner)
				{
					var sign = new Vector3((corner & 1) != 0 ? 1.0f : -1.0f, (corner & 2) != 0 ? 1.0f : -1.0f, (corner & 4) != 0 ? 1.0f : -1.0f);
					var point = center + Vector3.Scale(extents, sign);
					var placed = Float(transform.Point(new SR.Vector3(point.x, point.y, point.z)));
					low = Vector3.Min(low, placed);
					high = Vector3.Max(high, placed);
				}
			}
			if (low.x > high.x) { low = high = Vector3.zero; }

			const float Radians = Mathf.PI / 180.0f;
			float sinYaw = Mathf.Sin(Yaw * Radians), cosYaw = Mathf.Cos(Yaw * Radians), sinPitch = Mathf.Sin(Pitch * Radians), cosPitch = Mathf.Cos(Pitch * Radians);
			var right = new Vector3(cosYaw, 0.0f, -sinYaw);
			var up = new Vector3(-sinPitch * sinYaw, cosPitch, -sinPitch * cosYaw);
			var back = new Vector3(cosPitch * sinYaw, sinPitch, cosPitch * cosYaw);

			// As near as has each corner of the box inside the edges, with a little room.
			var middle = (low + high) / 2.0f;
			var half = (high - low) / 2.0f;
			float radius = Mathf.Max(half.magnitude, 0.01f), away = 0.0f, slope = Mathf.Tan(FieldOfView / 2.0f * Radians) * 0.92f;
			for (int corner = 0; corner < 8; ++corner)
			{
				var reach = Vector3.Scale(half, new Vector3((corner & 1) != 0 ? 1.0f : -1.0f, (corner & 2) != 0 ? 1.0f : -1.0f, (corner & 4) != 0 ? 1.0f : -1.0f));
				float aside = Mathf.Max(Mathf.Abs(Vector3.Dot(reach, right)), Mathf.Abs(Vector3.Dot(reach, up)));
				away = Mathf.Max(away, aside / slope + Vector3.Dot(reach, back));
			}
			away = Mathf.Max(away, radius / 4.0f);
			float near = Mathf.Max(away - radius, away / 64.0f, 1.0f / 64.0f);
			var eye = middle + back * away;
			return new SR.Camera
			{
				transform = SR.Transform.LookAt(new SR.Vector3(eye.x, eye.y, eye.z), new SR.Vector3(middle.x, middle.y, middle.z), new SR.Vector3(up.x, up.y, up.z)),
				projection = SR.Projection.Perspective(FieldOfView, 1, near, away + radius * 2.0f),
				halfWidth = into.width / 2.0f,
				halfHeight = into.height / 2.0f,
			};
		}

		// The box around what a node draws, in the node's space, or false if it draws nothing.
		private static bool BoxOf(SR.Node node, out Vector3 center, out Vector3 extents)
		{
			center = extents = Vector3.zero;
			switch (node.kind)
			{
				case SR.NodeKind.Mesh:
				{
					ref var mesh = ref node.mesh.value;
					center = Float(mesh.positionsCenter);
					extents = Float(mesh.positionsExtents);
					return true;
				}
				case SR.NodeKind.Sprite:
				{
					// As wide every way, as it faces the camera wherever that is.
					ref var sprite = ref node.sprite.value;
					extents = Vector3.one * Mathf.Max((float)sprite.size.x, (float)sprite.size.y) / 2.0f;
					if (sprite.anchor == SR.Anchor.Bottom) { center.y = (float)sprite.size.y / 2.0f; }
					return true;
				}
				case SR.NodeKind.Particles:
				{
					// Where they are born and what they cross in their lives, but for what accelerates them.
					ref var emitter = ref node.Particles().emitter;
					center = Float(emitter.velocity) * ((float)emitter.lifetime / 2.0f);
					var size = emitter.sprite.value.size;
					var born = Float(emitter.positionVariation);
					extents = new Vector3(Mathf.Abs(center.x) + Mathf.Abs(born.x), Mathf.Abs(center.y) + Mathf.Abs(born.y), Mathf.Abs(center.z) + Mathf.Abs(born.z))
						+ Vector3.one * Mathf.Max((float)size.x, (float)size.y) / 2.0f;
					return true;
				}
				default: return false;
			}
		}

		// Several assets --------------------------------------------------------------------------

		// Draws the first few assets of the first of these types that the pack has, each in a square of its own.
		private static bool DrawGrid(SR.Assets pack, SR.Backbuffer into)
		{
			if (pack.Count<SR.Prefab>() is var prefabs and > 0) { Grid(into, prefabs, (i, cell) => DrawPrefab(pack.At<SR.Prefab>(i, out _), cell)); }
			else if (pack.Count<SR.Mesh>() is var meshes and > 0) { Grid(into, meshes, (i, cell) => DrawAlone(world => world.AddMesh(pack.At<SR.Mesh>(i, out _)), false, cell)); }
			else if (pack.Count<SR.SpriteSheet>() is var sheets and > 0) { Grid(into, sheets, (i, cell) => DrawSheet(pack.At<SR.SpriteSheet>(i, out _), cell)); }
			else if (pack.Count<SR.Font>() is var fonts and > 0) { Grid(into, fonts, (i, cell) => DrawFont(pack.At<SR.Font>(i, out _), cell)); }
			else if (pack.Count(SR.AssetType.Texture) is var textures and > 0)
			{
				Grid(into, (int)textures, (i, cell) =>
				{
					uint id;
					DrawTexture(SR.Backbuffer.Of((SR.Native.sr_backbuffer_t*)SR.Native.sr_assets_at(pack.native, SR.AssetType.Texture, (uint)i, &id)), cell);
				});
			}
			else return false;
			return true;
		}

		private static void Grid(SR.Backbuffer into, int count, Action<int, SR.Backbuffer> draw)
		{
			int columns = 1;
			while (columns < MostColumns && columns * columns < count) { ++columns; }
			count = Math.Min(count, columns * columns);
			int side = into.width / columns, rows = (count + columns - 1) / columns;
			var cell = new SR.Backbuffer(side, side);
			try
			{
				for (int i = 0; i < count; ++i)
				{
					cell.Clear(Background);
					draw(i, cell);
					into.DrawImage(i % columns * side, (into.height - rows * side) / 2 + i / columns * side, side, side, cell, default);
				}
			}
			finally { cell.Dispose(); }
		}

		// Where an image goes in the middle of a square: in whole multiples of its size, if it is smaller.
		private static RectInt Fit(int width, int height, SR.Backbuffer into)
		{
			float scale = into.width * 0.9f / Mathf.Max(width, height);
			if (scale >= 1.0f) { scale = Mathf.Floor(scale); }
			int w = Mathf.Max((int)(width * scale), 1), h = Mathf.Max((int)(height * scale), 1);
			return new RectInt((into.width - w) / 2, (into.height - h) / 2, w, h);
		}

		private static void DrawSheet(SR.Ref<SR.SpriteSheet> sheet, SR.Backbuffer into)
		{
			bool whole = sheet.value.w == 0;
			var place = Fit(whole ? sheet.value.image.width : sheet.value.w, whole ? sheet.value.image.height : sheet.value.h, into);
			into.DrawSprite(place.x, place.y, sheet, 0, place.width, place.height, color: UnityEngine.Color.white);
		}

		private static void DrawTexture(SR.Backbuffer texture, SR.Backbuffer into)
		{
			var place = Fit(texture.width, texture.height, into);
			into.DrawImage(place.x, place.y, place.width, place.height, texture, UnityEngine.Color.white);
		}

		// Draws the first of a few texts that a font has every glyph of.
		private static void DrawFont(SR.Ref<SR.Font> font, SR.Backbuffer into)
		{
			var text = " ";
			foreach (var sample in new[] { "Abc", "ABC", "123" })
			{
				if (Array.TrueForAll(sample.ToCharArray(), c => c >= font.value.first && c <= font.value.last)) { text = sample; break; }
			}
			font.value.TextSize(text, out int width, out int height);
			var drawn = new SR.Backbuffer(Math.Max(width, 1), Math.Max(height, 1));
			try
			{
				drawn.Clear(Background);
				drawn.DrawText(text, 0, font.value.baseline, font, UnityEngine.Color.white);
				DrawTexture(drawn, into);
			}
			finally { drawn.Dispose(); }
		}
	}
}
