using System;
using System.IO;

// The methods that make_bindings.py leaves to be written: C's take a void* or a buffer that no rule
// can type.
namespace SR
{
	public unsafe partial struct Backbuffer
	{
		/// <summary>
		/// A row of a pixmap's pixels, to read or to write. It isn't cut to the scissor, and it lasts as long as
		/// the pixmap. What is queued in an SR.Texture's backbuffer is drawn first: ask for the row again after
		/// drawing more 3D, which is only queued.
		/// </summary>
		/// <param name="y">The row, from 0 at the top.</param>
		public readonly Span<Pixel> Row(int y)
		{
			if ((live->type & BackbufferType.Pixmap) == 0) { throw new InvalidOperationException("Only a pixmap's pixels can be read by the row."); }
			if (live->display != null && live->display->deferred != IntPtr.Zero) { Native.sr_unity_draw_queued(); }
			return new Span<Pixel>(live->buffer.pointer + Library.Index(y, height) * live->pitch, width);
		}
	}

	public unsafe partial struct ZBuffer
	{
		/// <summary>
		/// Copies a rectangle's depths out, row by row: 0 where nothing wrote one, and otherwise the greater the
		/// nearer. Only 0 can be relied on exactly.
		/// </summary>
		/// <param name="depths">Where to write them: at least width * height.</param>
		public readonly void Read(int x, int y, int width, int height, Span<ushort> depths)
		{
			if ((long)width * height > depths.Length) { throw new ArgumentException($"It has room for {depths.Length} depths and needs {(long)width * height}.", nameof(depths)); }
			Native.sr_unity_draw_queued();
			fixed (ushort* first = depths) { Native.sr_3d_z_buffer_read(live, x, y, width, height, first); }
		}
	}

	public unsafe partial struct Assets : IDisposable
	{
		/// <summary>Loads an asset pack, such as a .srpack file's bytes, which are copied.</summary>
		/// <exception cref="InvalidDataException">The pack is damaged, or not for this version. The message says why.</exception>
		public static Assets Load(ReadOnlySpan<byte> pack) => Load(pack, "Assets");

		internal static Assets Load(ReadOnlySpan<byte> pack, string kind)
		{
			byte* error = stackalloc byte[Library.StackSize];
			Native.sr_assets_t* loaded;
			fixed (byte* bytes = pack) { loaded = Native.sr_unity_assets_load(bytes, (uint)pack.Length, error, Library.StackSize); }
			if (loaded == null) { throw new InvalidDataException($"The pack doesn't load: {Library.Text(error)}"); }
			return Of(Library.Created(loaded, kind));
		}

		/// <summary>Unloads the pack. None of its assets, nor a world that holds one, can be used after it.</summary>
		public void Dispose()
		{
			var disposed = native;
			native = null;
			if (!Library.Disposing(disposed, "Assets")) { return; }
			try { Native.sr_unity_draw_queued(); }
			finally { Native.sr_unity_assets_unload(disposed); }
		}

		/// <summary>
		/// The asset of a type that has a name's hash: a Mesh, Sprite, SpriteSheet, Material, AnimationClip, Font,
		/// Prefab or Scene. The exporter writes the ids as constants. Look an asset up once and keep it.
		/// </summary>
		/// <returns>The asset, which lasts as long as the pack.</returns>
		/// <exception cref="ArgumentException">The pack has no such asset.</exception>
		public readonly Ref<T> Get<T>(uint id) where T : unmanaged
		{
			return Find<T>(id, out var asset) ? asset : throw new ArgumentException($"The pack has no {typeof(T).Name} whose id is 0x{id:x8}.", nameof(id));
		}

		/// <summary>The asset of a type that has a name, as Get() with an id gives it.</summary>
		public readonly Ref<T> Get<T>(ReadOnlySpan<char> name) where T : unmanaged
		{
			return Find<T>(Hash(name), out var asset) ? asset : throw new ArgumentException($"The pack has no {typeof(T).Name} called '{name.ToString()}'.", nameof(name));
		}

		/// <summary>Finds an asset as Get() does, and returns whether the pack has it.</summary>
		public readonly bool Find<T>(uint id, out Ref<T> asset) where T : unmanaged
		{
			asset = new Ref<T>((T*)Native.sr_assets_get(live, TypeOf<T>(), id));
			return asset.exists;
		}

		/// <summary>The texture that has an id, a pixmap or a bitmap, as Get() gives the other types. It is the pack's to dispose of.</summary>
		public readonly Backbuffer GetTexture(uint id)
		{
			var texture = Backbuffer.Of((Native.sr_backbuffer_t*)Native.sr_assets_get(live, AssetType.Texture, id));
			return texture.exists ? texture : throw new ArgumentException($"The pack has no texture whose id is 0x{id:x8}.", nameof(id));
		}

		/// <summary>The texture that has a name, as GetTexture() with an id gives it.</summary>
		public readonly Backbuffer GetTexture(ReadOnlySpan<char> name) => GetTexture(Hash(name));

		/// <summary>How many assets of a type have ids. Others are reached only through these.</summary>
		public readonly int Count<T>() where T : unmanaged => (int)Count(TypeOf<T>());

		/// <summary>The asset at an index among those of its type, which are in the order of their ids.</summary>
		/// <param name="index">From 0 to one less than Count().</param>
		public readonly Ref<T> At<T>(int index, out uint id) where T : unmanaged
		{
			uint found = 0;
			var asset = new Ref<T>((T*)Native.sr_assets_at(live, TypeOf<T>(), checked((uint)index), &found));
			id = found;
			return asset.exists ? asset : throw new ArgumentOutOfRangeException(nameof(index));
		}

		private static AssetType TypeOf<T>()
		{
			if (typeof(T) == typeof(Mesh)) { return AssetType.Mesh; }
			if (typeof(T) == typeof(Sprite)) { return AssetType.Sprite; }
			if (typeof(T) == typeof(SpriteSheet)) { return AssetType.Sheet; }
			if (typeof(T) == typeof(Material)) { return AssetType.Material; }
			if (typeof(T) == typeof(AnimationClip)) { return AssetType.Clip; }
			if (typeof(T) == typeof(Font)) { return AssetType.Font; }
			if (typeof(T) == typeof(Prefab)) { return AssetType.Prefab; }
			if (typeof(T) == typeof(Scene)) { return AssetType.Scene; }
			throw new ArgumentException($"A pack has no assets of the type {typeof(T)}. Its textures are GetTexture()'s.");
		}
	}

	public unsafe partial struct Font
	{
		/// <summary>A small font that is always there: Minogram, 6 by 10 pixels, by frostyfreeze (CC0).</summary>
		public static Ref<Font> BuiltIn => new (Native.sr_unity_font());
	}

	public unsafe partial struct World
	{
		/// <summary>Adds a group: a node with nothing of its own, to move or hide others with.</summary>
		/// <param name="parent">The node to put it under, or default for the root.</param>
		public readonly Node AddGroup(Node parent = default) => Add(NodeKind.Group, null, parent);

		/// <summary>Adds a node that holds a mesh, which must stay valid as long as the node.</summary>
		public readonly Node AddMesh(Ref<Mesh> mesh, Node parent = default) => Add(NodeKind.Mesh, mesh.Live(nameof(mesh)), parent);

		/// <summary>Adds a node that holds a sprite, which must stay valid as long as the node.</summary>
		public readonly Node AddSprite(Ref<Sprite> sprite, Node parent = default) => Add(NodeKind.Sprite, sprite.Live(nameof(sprite)), parent);

		/// <summary>Adds a node that holds a camera, for the world's camera to be. The camera must stay valid as long as the node.</summary>
		public readonly Node AddCamera(Ref<NodeCamera> camera, Node parent = default) => Add(NodeKind.Camera, camera.Live(nameof(camera)), parent);

		/// <summary>Adds a node that holds a light, which must stay valid as long as the node.</summary>
		public readonly Node AddLight(Ref<NodeLight> light, Node parent = default) => Add(NodeKind.Light, light.Live(nameof(light)), parent);

		/// <summary>Adds a node that holds a particle system. Of what describes it, only the sprite must stay valid.</summary>
		public readonly Node AddParticles(in NodeParticles particles, Node parent = default)
		{
			fixed (NodeParticles* copied = &particles) { return Add(NodeKind.Particles, copied, parent); }
		}

		private readonly Node Add(NodeKind kind, void* held, Node parent)
		{
			var node = new Node(this, Native.sr_3d_world_node_add(live, (uint)kind, held, ParentHandle(parent)));
			return node.handle != 0 ? node : throw new OutOfMemoryException("The world is full, or there was no memory for the node.");
		}

		internal readonly uint ParentHandle(Node parent) => parent.handle != 0 ? parent.HandleIn(this) : live->root;

		/// <summary>Finds the nearest node at a pixel of the last draw, as Pick() with a hit does.</summary>
		/// <param name="x">The column in the last draw's viewport. A whole number is a pixel's centre.</param>
		/// <param name="y">The row, from 0 at the top.</param>
		/// <param name="scope">Which nodes to pick: those whose scope shares a bit with it.</param>
		/// <returns>The node, or one that doesn't exist.</returns>
		public readonly Node Pick(Fixed x, Fixed y, uint scope = Native.SR_3D_NODE_SCOPE_ALL)
		{
			return new Node(this, Native.sr_3d_world_pick(live, scope, x, y, null));
		}

		/// <summary>
		/// Finds the nearest node at a pixel of the last draw, and where it was hit. Nodes are picked where that draw
		/// placed them, those with pickable set alone.
		/// </summary>
		/// <param name="hit">Its t is how far to search, Fixed.MaxValue for any distance. It is changed only if a
		/// nearer node is found, so that one passed through several worlds ends as the nearest of all.</param>
		public readonly Node Pick(Fixed x, Fixed y, ref Hit hit, uint scope = Native.SR_3D_NODE_SCOPE_ALL)
		{
			fixed (Hit* changed = &hit) { return new Node(this, Native.sr_3d_world_pick(live, scope, x, y, changed)); }
		}
	}

	/// <summary>
	/// Something in a world: what it holds, where it is and what is under it. It is a handle, so it can be kept
	/// after its node is removed, and then doesn't exist.
	/// </summary>
	public unsafe partial struct Node
	{
		/// <summary>The world that it is in.</summary>
		public readonly World world;

		/// <summary>What it is in C, for Native's functions, or 0 for none.</summary>
		public readonly uint handle;

		public Node(World world, uint handle)
		{
			this.world = world;
			this.handle = handle;
		}

		/// <summary>Whether the node is still there: not once it was removed, nor for default.</summary>
		public readonly bool exists => handle != 0 && world.exists && Native.sr_3d_world_node(world.live, handle) != null;

		internal readonly Native.sr_3d_world_node_t* live
		{
			get
			{
				var node = handle != 0 ? Native.sr_3d_world_node(world.live, handle) : null;
				return node != null ? node : throw new InvalidOperationException(handle != 0 ? "This SR.Node was removed from its world." : "There is no SR.Node here: it is default, or one that wasn't found.");
			}
		}

		internal readonly uint HandleIn(World other)
		{
			return handle == 0 || world == other ? handle : throw new ArgumentException("The SR.Node is in another SR.World.");
		}

		/// <summary>Finds an instance's node by its name's id, as Find() with an id does.</summary>
		/// <param name="name">The name of a GameObject whose tag gave its node an id.</param>
		public readonly Node Find(ReadOnlySpan<char> name) => Find(Assets.Hash(name));

		/// <summary>The mesh that a mesh's node holds, which every node of it shares.</summary>
		public readonly Ref<Mesh> mesh => new ((Mesh*)Held(NodeKind.Mesh));

		/// <summary>The sprite that a sprite's node holds, which every node of it shares.</summary>
		public readonly Ref<Sprite> sprite => new ((Sprite*)Held(NodeKind.Sprite));

		/// <summary>The camera that a camera's node holds: its own after UnshareCamera(), and until then its prefab's.</summary>
		public readonly Ref<NodeCamera> camera => new ((NodeCamera*)Held(NodeKind.Camera));

		/// <summary>The light that a light's node holds: its own after UnshareLight(), and until then its prefab's.</summary>
		public readonly Ref<NodeLight> light => new ((NodeLight*)Held(NodeKind.Light));

		private readonly void* Held(NodeKind kind)
		{
			var node = live;
			return node->kind == kind ? node->@object : throw new InvalidOperationException($"The SR.Node holds a {node->kind}, not a {kind}.");
		}
	}
}
