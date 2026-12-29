using System;
using System.Collections.Generic;
using System.Globalization;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// What is in a pack, as text for its inspector (PackImporterEditor): the assets that it finds by an id, and
	/// those that only others refer to. It uses the bindings and nothing of the editor's, so that InspectorCheck.cs
	/// can check it outside Unity.
	/// </summary>
	internal sealed unsafe class PackContents
	{
		/// <summary>One asset: its name, or its id if that isn't known, and what matters of it.</summary>
		public readonly struct Item
		{
			public readonly string name, details;

			public Item(string name, string details)
			{
				this.name = name;
				this.details = details;
			}
		}

		/// <summary>The assets of one type, by name.</summary>
		public sealed class Group
		{
			public string title;
			public List<Item> items;
		}

		/// <summary>A group for each type that the pack has any of.</summary>
		public readonly List<Group> groups = new ();

		private readonly SR.Assets _pack;
		private readonly IReadOnlyDictionary<uint, string> _names;

		/// <summary>Reads a pack, which isn't needed after it.</summary>
		/// <param name="names">Names for ids, for a pack that holds none: those of its ids header (ExportMesh.NamesOf()).</param>
		public PackContents(SR.Assets pack, IReadOnlyDictionary<uint, string> names)
		{
			_pack = pack;
			_names = names;

			var scenes = Named<SR.Scene>();
			var prefabs = Named<SR.Prefab>();
			var meshes = Named<SR.Mesh>();
			var sprites = Named<SR.Sprite>();
			var sheets = Named<SR.SpriteSheet>();
			var materials = Named<SR.Material>();
			var fonts = Named<SR.Font>();
			var textures = new Assets<SR.Backbuffer>();
			for (uint i = 0; i < pack.Count(SR.AssetType.Texture); ++i)
			{
				uint id;
				var texture = SR.Backbuffer.Of((SR.Native.sr_backbuffer_t*)SR.Native.sr_assets_at(pack.native, SR.AssetType.Texture, i, &id));
				textures.Add(texture, NameOf(id));
			}

			// What those refer to, each type before what it refers to in turn.
			void AddHeld(SR.Ref<SR.Prefab> prefab)
			{
				if (!prefab.exists) return;
				for (int i = 0; i < prefab.value.meshesCount; ++i) { meshes.Add(prefab.value.meshes[i], null); }
				for (int i = 0; i < prefab.value.spritesCount; ++i) { sprites.Add(prefab.value.sprites[i], null); }
				for (int i = 0; i < prefab.value.particlesCount; ++i) { sprites.Add(prefab.value.particles[i].emitter.sprite, null); }
			}
			foreach (var prefab in prefabs.all) { AddHeld(prefab); }
			foreach (var scene in scenes.all)
			{
				AddHeld(scene.value.environment);
				if (scene.value.backgroundImage.exists) { textures.Add(scene.value.backgroundImage, null); }
			}
			foreach (var mesh in meshes.all)
			{
				for (int i = 0; i < mesh.value.submeshesCount; ++i)
				{
					var material = mesh.value.submeshes[i].material;
					if (material.exists) { materials.Add(material, null); }
				}
			}
			foreach (var sprite in sprites.all) { sheets.Add(sprite.value.sheet, null); }
			foreach (var material in materials.all) { if (material.value.diffuseMap.exists) { textures.Add(material.value.diffuseMap, null); } }
			foreach (var sheet in sheets.all) { textures.Add(sheet.value.image, null); }
			foreach (var font in fonts.all)
			{
				if (font.value.format != SR.FontDataFormat.ConcatBitmaps) { textures.Add(SR.Backbuffer.Of((SR.Native.sr_backbuffer_t*)font.value.data), null); }
			}

			AddGroup("Scenes", scenes, scene => Details(scene.value));
			AddGroup("Prefabs", prefabs, prefab => Details(prefab.value, false));
			AddGroup("Meshes", meshes, mesh => Details(mesh.value));
			AddGroup("Sprites", sprites, sprite => Details(sprite.value));
			AddGroup("Sprite Sheets", sheets, sheet => Details(sheet.value));
			AddGroup("Textures", textures, Details);
			AddGroup("Materials", materials, material => Details(material.value, textures));
			AddGroup("Animation Clips", Named<SR.AnimationClip>(), clip => Details(clip.value));
			AddGroup("Fonts", fonts, font => Details(font.value));
		}

		// The assets of a type, each once, with its name, or null for one that has no id.
		private sealed class Assets<T>
		{
			public readonly List<T> all = new ();
			public readonly Dictionary<T, string> names = new ();

			public void Add(T asset, string name)
			{
				if (names.TryAdd(asset, name)) { all.Add(asset); }
			}
		}

		private Assets<SR.Ref<T>> Named<T>() where T : unmanaged
		{
			var named = new Assets<SR.Ref<T>>();
			for (int i = 0; i < _pack.Count<T>(); ++i)
			{
				var asset = _pack.At<T>(i, out uint id);
				named.Add(asset, NameOf(id));
			}
			return named;
		}

		private string NameOf(uint id) => _pack.Name(id) ?? (_names.TryGetValue(id, out var name) ? name : $"0x{id:x8}");

		private void AddGroup<T>(string title, Assets<T> assets, Func<T, string> details)
		{
			if (assets.all.Count == 0) return;
			var items = assets.all.ConvertAll(asset => new Item(assets.names[asset] ?? "(no id)", details(asset)));
			// Those without a name last: '~' is after every letter and digit.
			static string Order(Item item) => item.name.StartsWith("0x") || item.name.StartsWith("(") ? "~" + item.name : item.name;
			items.Sort((a, b) =>
			{
				int order = string.Compare(Order(a), Order(b), StringComparison.OrdinalIgnoreCase);
				return order != 0 ? order : string.CompareOrdinal(a.details, b.details);
			});
			groups.Add(new Group { title = title, items = items });
		}

		// The details -----------------------------------------------------------------------------

		private static string Number(long value) => value.ToString("N0", CultureInfo.InvariantCulture);
		private static string Number(SR.Fixed value) => ((float)value).ToString("0.##", CultureInfo.InvariantCulture);
		private static string Count(long count, string one, string several = null) => $"{Number(count)} {(count == 1 ? one : several ?? one + "s")}";

		// Those that aren't null, with commas between them.
		private static string Join(params string[] parts) => string.Join(", ", Array.FindAll(parts, part => part != null));

		// How many there are, or null for none.
		private static string Any(long count, string one, string several = null) => count > 0 ? Count(count, one, several) : null;

		private static long Triangles(in SR.Mesh mesh)
		{
			long triangles = 0;
			for (int i = 0; i < mesh.submeshesCount; ++i) { triangles += mesh.submeshes[i].stripsCount - 2 * mesh.submeshes[i].stripLengthsCount; }
			return triangles;
		}

		private static string Details(in SR.Scene scene)
		{
			return Join(scene.environment.exists ? Details(scene.environment.value, true) : "empty", scene.fog.exists ? "fog" : null);
		}

		// The triangles are those that its nodes draw, a mesh's counted for each node that holds it.
		private static string Details(in SR.Prefab prefab, bool ofScene)
		{
			long triangles = 0;
			for (int i = 0; i < prefab.nodesCount; ++i)
			{
				ref var node = ref prefab.nodes[i];
				if (node.kind == SR.NodeKind.Mesh) { triangles += Triangles(prefab.meshes[node.@object].value); }
			}
			// The first node is the group that holds an instance.
			return Join(Count(Math.Max(prefab.nodesCount - 1, 0), "node"), Any(triangles, "triangle"), Any(prefab.lightsCount, "light"), Any(prefab.camerasCount, "camera"),
				Any(prefab.particlesCount, "particle system"), Any(prefab.animationsCount, "animation"), ofScene && prefab.camerasCount == 0 ? "no camera" : null);
		}

		private static string Details(in SR.Mesh mesh)
		{
			return Join(Count(mesh.verticesCount, "vertex", "vertices"), Count(Triangles(mesh), "triangle"), mesh.submeshesCount > 1 ? Count(mesh.submeshesCount, "submesh", "submeshes") : null,
				mesh.skin.exists ? Count(mesh.skin.value.bonesCount, "bone") : null, Any(mesh.clipsCount, "clip"));
		}

		private static string Details(in SR.Sprite sprite)
		{
			int frames = Math.Max((int)sprite.sheet.value.count, 1);
			bool inPixels = sprite.size.x == 0 && sprite.size.y == 0;
			return Join(inPixels ? "at its size in pixels" : $"{Number(sprite.size.x)} x {Number(sprite.size.y)} units", frames > 1 ? Count(frames, "frame") : null);
		}

		private static string Details(in SR.SpriteSheet sheet)
		{
			bool whole = sheet.w == 0;
			return $"{Count(Math.Max((int)sheet.count, 1), "frame")} of {(whole ? sheet.image.width : sheet.w)} x {(whole ? sheet.image.height : sheet.h)}";
		}

		private static string Details(SR.Backbuffer texture)
		{
			bool Is(SR.BackbufferType flag) => (texture.type & flag) != 0;
			var kind = !Is(SR.BackbufferType.Pixmap) ? "1 bit a pixel" : Is(SR.BackbufferType.Alpha) ? "alpha" : Is(SR.BackbufferType.Keyed) ? "keyed" : null;
			return Join($"{texture.width} x {texture.height}", kind, texture.mipmapsCount > 0 ? "mipmaps" : null);
		}

		private static string Details(in SR.Material material, Assets<SR.Backbuffer> textures)
		{
			var map = material.diffuseMap;
			var texture = !map.exists ? "no texture" : textures.names[map] != null ? $"texture {textures.names[map]}" : $"texture of {map.width} x {map.height}";
			return Join(texture, (material.compositing & SR.Compositing.BlendAdd) != 0 ? "added" : material.Blends() ? "blended" : null);
		}

		private static string Details(in SR.AnimationClip clip)
		{
			// A looping clip lasts until its first frame comes again, and another until its last.
			int steps = clip.loops ? clip.framesCount : clip.framesCount - 1;
			var seconds = clip.frameTimes.exists ? clip.frameTimes[steps] : (SR.Fixed)steps / clip.framesPerSecond;
			return Join($"{Number(seconds)} s", clip.loops ? "loops" : null, Count(clip.framesCount, "key frame"));
		}

		private static string Details(in SR.Font font) => $"{Count(font.last - font.first + 1, "glyph")}, {Count(font.yAdvance, "pixel")} a line";
	}
}
