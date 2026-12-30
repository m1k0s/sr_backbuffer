// Made by unity_exporter/native/make_bindings.py from the library's headers: don't edit it.
using System;
using System.Runtime.InteropServices;
#if SR_PIXEL_RGB565
using PixelBits = System.UInt16;
#else
using PixelBits = System.UInt32;
#endif

namespace SR
{
	/// <summary>
	/// The library's functions under their C names, with C's pointers, for what the methods don't offer. Each throws an
	/// <see cref="AssertException"/> if an assert fails in it. Every allocator is the bindings' own, so none is a parameter,
	/// and an args struct's is ignored. What takes a function takes its address, which must stay valid while it is used.
	/// </summary>
	public static unsafe partial class Native
	{
#if SR_PIXEL_RGB565
		internal const uint Hash = 0xb700a3b0;
#else
		internal const uint Hash = 0x54e15035;
#endif
		internal const int FunctionsCount = 191;

		/// <summary>The library's major version. It changes when a release breaks code or data written for the one
		/// before.</summary>
		public const int SR_BACKBUFFER_VERSION_MAJOR = 1;
		/// <summary>The library's minor version. It changes when a release adds to the API without breaking it, which
		/// includes a field at the end of a structure.</summary>
		public const int SR_BACKBUFFER_VERSION_MINOR = 1;
		/// <summary>The library's patch version. It changes when a release only fixes bugs.</summary>
		public const int SR_BACKBUFFER_VERSION_PATCH = 0;
		/// <summary>The library's version as one number, 0xMMmmpp: major, minor and patch a byte each. Compare it to
		/// require a version:</summary>
		public const int SR_BACKBUFFER_VERSION = 65792;
		/// <summary>The most edges of a polygon that can cross any one row in Backbuffer.FillPolygon() and
		/// Native.sr_interpolate_polygon(), 64 by default. A convex polygon has 2 on every row, so any number of points
		/// fits. A polygon with up to this many points is drawn fastest; one with more costs a pass over its points for
		/// each row that an edge starts on. A polygon keeps arrays of this size on the stack: about 32 bytes per edge, 40
		/// antialiased.</summary>
		public const int SR_MAX_POLY_EDGES_PER_ROW = 64;
		/// <summary>The most attributes a vertex can have besides x and y in Native.sr_interpolate_triangle(),
		/// Native.sr_interpolate_polygon() and Native.sr_set_up_triangle(), which keep arrays of this size. 9 by default
		/// and at least 8. sr_3d.h needs at least 9: a perspective-correct material with specular whose texture has
		/// mipmaps uses them all.</summary>
		public const int SR_ATTRIBUTES_MAX_SIZE = 9;
#if SR_PIXEL_RGB565
		public const int SR_ALPHA_TEXEL_SHIFT = 16;
#else
		public const int SR_ALPHA_TEXEL_SHIFT = 24;
#endif
		/// <summary>Number of fractional bits in the 1/z value stored in a z-buffer entry (sr_3d_depth_t): 14 by default.
		/// Depths closer than 2^(Native.SR_3D_DEPTH_BITS - 16) units (0.25 at 14) saturate to the nearest value. At
		/// distance z, the smallest distinguishable depth difference is about z^2 / 2^Native.SR_3D_DEPTH_BITS units.
		/// Increase this value if the scene's near plane is further away. The maximum is 22. Orthographic projection
		/// spreads depth across all entries, regardless of this setting (Projection.Orthographic()).</summary>
		public const int SR_3D_DEPTH_BITS = 14;
		/// <summary>The most lights a mesh is lit with at once (Lighting.lights), besides the ambient light. 4 by
		/// default. Each one makes Lighting 88 bytes larger, whether it is used or not.</summary>
		public const int SR_3D_MAX_LIGHTS = 4;
		/// <summary>The most submeshes a mesh can have (Mesh.submeshesCount): a bit each in Backbuffer.DrawMesh()'s
		/// submeshes.</summary>
		public const int SR_3D_MESH_MAX_SUBMESHES = 32;
		/// <summary>The number of fractional bits in a Skin key frame's rotations: 16384 stands for 1.</summary>
		public const int SR_3D_SKIN_ROTATION_SHIFT = 14;
		/// <summary>The number of fractional bits in a Skin key frame's scales: 4096 stands for 1, so a scale reaches
		/// just under 8.</summary>
		public const int SR_3D_SKIN_SCALE_SHIFT = 12;
		/// <summary>How many int16_t entries a Skin key frame holds for each bone: a rotation (4), a translation (3) and
		/// a uniform scale (1).</summary>
		public const int SR_3D_SKIN_BONE_SIZE = 8;
		/// <summary>The number of fractional bits in a Quaternion's members, which are 2.30 fixed point.</summary>
		public const int SR_3D_QUATERNION_SHIFT = 30;
		/// <summary>1 in a Quaternion's members.</summary>
		public const int SR_3D_QUATERNION_ONE = 1073741824;
		/// <summary>A scope with every bit set, so that it meets every scope but a live node's of 0. A stored scope of 0
		/// is this one.</summary>
		public const uint SR_3D_NODE_SCOPE_ALL = 4294967295;
		/// <summary>A handle that names no node. It is 0, so a zeroed handle is none.</summary>
		public const int SR_3D_WORLD_NODE_NONE = 0;
		/// <summary>Node.bone of a node that hangs from its parent, not from a bone.</summary>
		public const int SR_3D_WORLD_NODE_NO_BONE = 255;
		/// <summary>The most threads that Native.sr_unity_set_threads() takes.</summary>
		public const int SR_UNITY_THREADS_MAX = 64;

		/// <summary>Known only by its address.</summary>
		public struct sr_3d_particle_motion_t { }

		/// <summary>Known only by its address.</summary>
		public struct sr_3d_triangle_list_t { }

		/// <summary>Known only by its address.</summary>
		public struct sr_assets_t { }

		/// <summary>Known only by its address.</summary>
		public struct sr_recorder_t { }

		/// <summary>Why a pack didn't load, as far as a program would act on it: see Native.sr_assets_error_t.</summary>
		public enum sr_assets_error_kind_t : uint
		{
			/// <summary>The pack loaded.</summary>
			None = 0,
			/// <summary>The bytes aren't a pack's or aren't 4-byte aligned, or the pack's header is damaged.</summary>
			NotAPack = 1,
			/// <summary>The pack was written in a format version that this build can't read, which is in
			/// Native.sr_assets_error_t.value.</summary>
			Version = 2,
			/// <summary>The pack was written for another SR_FIXED_SHIFT, which is in
			/// Native.sr_assets_error_t.value.</summary>
			FixedShift = 3,
			/// <summary>The pack is longer than the bytes given. Its size is in Native.sr_assets_error_t.value.</summary>
			Truncated = 4,
			/// <summary>The block couldn't be allocated.</summary>
			Memory = 5,
			/// <summary>A section of the pack, or an asset in it, fails a check: Native.sr_assets_error_t says
			/// which.</summary>
			Invalid = 6,
		}

		/// <summary>What a display's backbuffer asks a library to do with a deferred draw (sr_deferred_draw_t).</summary>
		public enum sr_deferred_mode_t : uint
		{
			/// <summary>Draw it, then forget it.</summary>
			Draw = 0,
			/// <summary>Forget it without drawing it, as the frame is being discarded.</summary>
			Discard = 1,
			/// <summary>Do work that writes no pixels, then keep the draw deferred. Native.sr_display_wait() requests this
			/// before waiting so the work overlaps sending the previous frame.</summary>
			Prepare = 2,
		}

		/// <summary>How a display's screen is turned, for the display's own functions. The library doesn't use
		/// it.</summary>
		public enum sr_display_rotation_t : uint
		{
			/// <summary>Not turned.</summary>
			_0 = 0,
			/// <summary>Turned 90 degrees.</summary>
			_90 = 90,
			/// <summary>Turned 180 degrees.</summary>
			_180 = 180,
			/// <summary>Turned 270 degrees.</summary>
			_270 = 270,
		}

		/// <summary>Allocator usage, in bytes, as reported by Native.sr_allocator_usage(). used and peak include only
		/// blocks allocated through this allocator. size and largest describe the memory it allocates from; for a shared
		/// heap, they describe the whole heap.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_allocator_usage_t
		{
			/// <summary>All the memory it allocates from, used and free; 0 if it can't tell.</summary>
			public nuint size;
			/// <summary>Its blocks not yet freed, each at least the size asked for.</summary>
			public nuint used;
			/// <summary>The largest block it could allocate now; 0 if it can't tell.</summary>
			public nuint largest;
			/// <summary>The most used has been; 0 if it can't tell.</summary>
			public nuint peak;
		}

		/// <summary>An allocator supplied by the caller. The library uses it for all allocations instead of malloc, so
		/// memory can come from internal RAM, PSRAM or DMA-capable RAM. The library may call allocate and free from the
		/// worker threads used by sr_run_parallel_t.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_allocator_t
		{
			/// <summary>Passed to allocate, free and usage: the allocator's own state, if it has any.</summary>
			public void* data;
			/// <summary>Returns a block of at least the size given, aligned as malloc's are, or null if it can't.</summary>
			public IntPtr allocate;
			/// <summary>Frees a block that allocate returned.</summary>
			public IntPtr free;
			/// <summary>Fills in what the allocator holds and returns true, or returns false if it can't tell. null if it
			/// never can.</summary>
			public IntPtr usage;
		}

		/// <summary>A probe: where it is, and what it has counted since the last Native.sr_probes_reset(). Each
		/// SR_PROBE_BEGIN() has one of its own.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_probe_t
		{
			/// <summary>The name given to SR_PROBE_BEGIN().</summary>
			public byte* name;
			/// <summary>The function its SR_PROBE_BEGIN() is in.</summary>
			public byte* function;
			/// <summary>The source file its SR_PROBE_BEGIN() is in, as the compiler was given it.</summary>
			public byte* file;
			/// <summary>The line its SR_PROBE_BEGIN() is on.</summary>
			public uint line;
			/// <summary>Its index in Native.sr_probe(), from its first run on. It is SR_PROBES_MAX or more if
			/// Native.sr_probe() doesn't list it.</summary>
			public uint index;
			/// <summary>SR_PROBE_TICKS() counted, as of the Native.sr_probe() call that returned it.</summary>
			public ulong ticks;
			/// <summary>How many times it has run.</summary>
			public uint calls;
			/// <summary>Internal: not 0 once a thread has started giving it its index.</summary>
			public uint claimed;
			/// <summary>Internal: the low half of the ticks counted.</summary>
			public uint ticks_low;
			/// <summary>Internal: the high half of the ticks counted.</summary>
			public uint ticks_high;
		}

		/// <summary>One run of a probe, from its SR_PROBE_BEGIN() to its end. It is on the stack of the thread that runs
		/// it.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_probe_scope_t
		{
			/// <summary>The probe, or null once the run has ended.</summary>
			public sr_probe_t* probe;
			/// <summary>SR_PROBE_TICKS() when the run started, in SR_PROBES builds.</summary>
			public uint start;
			/// <summary>For the hooks to keep what they like in from sr_probe_hook_begin() to sr_probe_hook_end(). It starts
			/// as zeros.</summary>
			public Ulong2 hook;
		}

		/// <summary>An image, and the scissor rectangle that clips drawing into it: a pixmap, which holds a colour for
		/// each pixel, or a bitmap, which holds a bit.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_backbuffer_t
		{
			/// <summary>The pixels, row by row. A banded display's backbuffer has none: it records.</summary>
			public Ref<byte> buffer;
			/// <summary>The width in pixels.</summary>
			public ushort width;
			/// <summary>The height in pixels.</summary>
			public ushort height;
			/// <summary>How far apart rows are: in bytes, or in bits for BackbufferType.BitmapMsb. Set it for the caller's
			/// pixels with wider rows (see new Backbuffer(...)).</summary>
			public ushort pitch;
			/// <summary>The scissor's left column. Set the scissor with Backbuffer.Scissor().</summary>
			public short scissor_x0;
			/// <summary>The scissor's top row.</summary>
			public short scissor_y0;
			/// <summary>The scissor's right column, inclusive.</summary>
			public short scissor_x1;
			/// <summary>The scissor's bottom row, inclusive.</summary>
			public short scissor_y1;
			/// <summary>What it holds and whose its memory is.</summary>
			public BackbufferType type;
			/// <summary>A keyed pixmap's chroma key (BackbufferType.Keyed): pixels with exactly this value are not drawn.
			/// Defaults to SR_PIXEL_MAGENTA and is ignored for opaque pixmaps. This is the last field initialised
			/// positionally by generated images, including fonts.</summary>
			public Pixel key;
			/// <summary>Internal: a band pixmap's first row. 0 otherwise.</summary>
			public short band_first_row;
			/// <summary>Internal: how many rows a band pixmap holds. 0 otherwise.</summary>
			public ushort band_row_count;
			/// <summary>Changes when the library creates the backbuffer and each time something is drawn into it. Increment
			/// it after changing pixels by other means. A banded display redraws an image only if its version or drawing
			/// parameters change; nk_backbuffer_changed() uses the same rule. Set to 0 for a backbuffer you define yourself,
			/// or by Native.sr_backbuffer_identify().</summary>
			public uint version;
			/// <summary>The display whose backbuffer it is, or null.</summary>
			public sr_display_t* display;
			/// <summary>Internal: a number no other backbuffer has, so that one created at a destroyed one's address is told
			/// from it whatever their versions. 0 for a backbuffer of your own until
			/// Native.sr_backbuffer_identify().</summary>
			public uint serial;
			/// <summary>How many smaller copies of the image follow its rows in buffer (see new Backbuffer(...)), or 0 for
			/// none. Setting it to 0 draws the image without them.</summary>
			public byte mipmaps_count;
		}

		/// <summary>New Backbuffer(...)'s last argument and the optional ones after it, given by name. Those left out are
		/// zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_pixmap_create_args_t
		{
			/// <summary>The allocator for the pixels when pixmap_data is null, such as DMA-capable memory a display can send
			/// from: new Backbuffer(...)'s last positional argument.</summary>
			public sr_allocator_t pixel_allocator;
			/// <summary>Whether the buffer has room for the image's mipmaps after its pixels. False by default.</summary>
			public bool mipmapped;
		}

		/// <summary>The last argument of the outline calls, Backbuffer.DrawRect(), Backbuffer.DrawCircle(),
		/// Backbuffer.DrawRectRounded() and Backbuffer.DrawArc(), and the optional ones after it, given by name. Those
		/// left out are zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_draw_outline_args_t
		{
			/// <summary>The colour: the outline calls' last positional argument.</summary>
			public Pixel color;
			/// <summary>The outline's width in pixels, in from the shape's edge.</summary>
			public short thickness;
		}

		/// <summary>Backbuffer.DrawSprite()'s last argument and the optional ones after it, given by name. Those left out
		/// are zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_draw_sprite_args_t
		{
			/// <summary>The frame: Backbuffer.DrawSprite()'s last positional argument.</summary>
			public uint frame;
			/// <summary>The width to draw it at, or 0 for the frame's.</summary>
			public short w;
			/// <summary>The height to draw it at, or 0 for the frame's.</summary>
			public short h;
			/// <summary>Flip.X and Flip.Y, or 0.</summary>
			public Flip flags;
			/// <summary>The colour of a bitmap's set bits.</summary>
			public Pixel color;
		}

		/// <summary>A screen, the backbuffer its frames are drawn into, and the functions that send them to the screen.
		/// Create it with Native.sr_display_create().</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_display_t
		{
			/// <summary>The display's own data, for its functions. Starts cleared.</summary>
			public void* data;
			/// <summary>Draw each frame into this: a pixmap, or for a banded display a backbuffer that records. The
			/// display's.</summary>
			public Backbuffer backbuffer;
			/// <summary>How the screen is turned, for the display's functions. Starts as
			/// Native.sr_display_rotation_t._0.</summary>
			public sr_display_rotation_t rotation;
			/// <summary>0 for a display whose backbuffer holds the whole frame; for a banded display, how many rows a band
			/// has.</summary>
			public ushort band_rows;
			/// <summary>The allocator for the display and a banded display's recording.</summary>
			public sr_allocator_t allocator;
			/// <summary>The allocator for the backbuffer's pixels or the band pixmaps'.</summary>
			public sr_allocator_t pixel_allocator;
			/// <summary>Frees the display's own data, or null.</summary>
			public IntPtr destroy;
			/// <summary>Starts sending pixels to the screen.</summary>
			public IntPtr send;
			/// <summary>Waits for what send started, or null if send returns once its pixels have been sent.</summary>
			public IntPtr wait;
			/// <summary>The threads that work drawn into the backbuffer can share, such as sr_3d.h's meshes: set it once, as
			/// the platform makes the display. null, the default, for the calling thread alone.</summary>
			public IntPtr run;
			/// <summary>How many threads run runs jobs on, the calling one included: set it with run. The work is split to
			/// suit that many. 0, the default, if the number isn't known, which counts as 2.</summary>
			public uint run_threads;
			/// <summary>Internal: a banded display's band pixmaps, drawn into in turn.</summary>
			public sr_backbuffer_t* bands_0;
			/// <summary>Internal: a banded display's band pixmaps, drawn into in turn.</summary>
			public sr_backbuffer_t* bands_1;
			/// <summary>Internal: the band pixmap the next band is drawn into.</summary>
			public byte next_band;
			/// <summary>Internal: how many bytes of pixels the backbuffer, or each band pixmap, has room for.</summary>
			public uint pixel_capacity;
			/// <summary>Internal: whether a banded display's next frame draws and sends every band, changed or not.</summary>
			public bool redraw;
			/// <summary>Internal: a banded display's recording, which its backbuffer records into. null otherwise.</summary>
			public sr_recorder_t* recorder;
			/// <summary>Internal: what a library deferred into the backbuffer (Native.sr_backbuffer_defer()), or
			/// null.</summary>
			public IntPtr deferred;
			/// <summary>Internal: how many frames a banded display has presented, each discarding its recording, so that a
			/// library that recorded calls knows their data is done with even where their bands were skipped.</summary>
			public uint presents;
			/// <summary>Internal: a number no other display has, never 0, so that a library that remembers a display can tell
			/// it from one created later at its address.</summary>
			public uint serial;
			/// <summary>Internal: while a banded display presents, the first row of the bands that it draws, so that a
			/// library can get ready to draw in them, and no others, once.</summary>
			public short changed_first_row;
			/// <summary>Internal: the last row of those bands.</summary>
			public short changed_last_row;
			/// <summary>Internal: the function that a library's tentative calls are recorded with
			/// (Native.sr_draw_callback()), which is how the display recognises them: those recorded before the library knows
			/// which bands they draw in. null if this frame has none.</summary>
			public IntPtr tentative_draw;
			/// <summary>Internal: tells whether such a callback, given its data, draws anything within the scissor of a band
			/// pixmap. A banded display calls it just before it draws a band, and leaves out the callbacks that
			/// don't.</summary>
			public IntPtr tentative_draws_in_band;
			/// <summary>Internal: how many frames in a row every band that such callbacks were recorded in has changed, so
			/// that the library needn't work out which bands change while they all do.</summary>
			public uint all_changed_frames;
		}

		/// <summary>@defgroup sr_3d_z_buffer Z-buffer The depth of each pixel, for drawing meshes in any order.
		/// @{</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_z_buffer_t
		{
			/// <summary>Width * height entries, row by row, valid only in cleared segments.</summary>
			public Ref<ushort> depth;
			/// <summary>A mask per row: bit s is set once the row's segment s has been cleared.</summary>
			public Ref<uint> cleared;
			/// <summary>The width in pixels: the backbuffer's.</summary>
			public ushort width;
			/// <summary>The height in pixels.</summary>
			public ushort height;
			/// <summary>Segments are 1 &lt;&lt; segment_shift pixels wide: 32, or wider for rows over 1024 pixels, so that a
			/// row has at most 32.</summary>
			public byte segment_shift;
			/// <summary>The allocator it came from.</summary>
			public sr_allocator_t allocator;
			/// <summary>A backbuffer of its size with no pixels, its scissor the whole of it: what a null backbuffer draws
			/// into.</summary>
			public sr_backbuffer_t target;
			/// <summary>What it was cleared to (Backbuffer.Clear()'s depth), or null for far: a segment is cleared to the
			/// source's depth there.</summary>
			public ZBuffer source;
			/// <summary>Changes when it is cleared and when something is drawn or prepared with it, so that a banded display
			/// redraws what starts from it when it has changed.</summary>
			public uint version;
			/// <summary>A byte per row: nonzero once the row has been cleared to far since the z-buffer was cleared to its
			/// source (Backbuffer.Clear()'s zBufferOnly), so that it no longer starts from it. All 0 without a
			/// source.</summary>
			public Ref<byte> far_rows;
			/// <summary>Whether such a clear has been drawn or recorded, so that what is drawn from now on doesn't start from
			/// the source.</summary>
			public bool source_covered;
			/// <summary>A number no other z-buffer has, so that one created at a destroyed one's address is told from it
			/// whatever their versions.</summary>
			public uint serial;
			/// <summary>The serial of the banded display whose frame last recorded drawing with it
			/// (Native.sr_display_t.serial), or 0.</summary>
			public uint recording;
			/// <summary>That display's Native.sr_display_t.presents then: while it is the same, what was recorded is still to
			/// be drawn.</summary>
			public uint recording_presents;
		}

		/// <summary>Optional arguments for Backbuffer.Clear(). Clear to a colour, or to an image and its depth saved from
		/// an earlier frame, so that later frames need redraw only what moves.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_clear_args_t
		{
			/// <summary>The clear colour, used where there is no image or where a keyed image's key shows through.</summary>
			public Pixel color;
			/// <summary>Optional pixmap, drawn over the clear colour as Backbuffer.DrawImage() does. Keyed pixels show
			/// through. If it matches the backbuffer size, pixels within its scissor map directly to the same backbuffer
			/// pixels. Otherwise, its scissored area is stretched across the whole backbuffer using nearest-pixel
			/// sampling.</summary>
			public sr_backbuffer_t* image;
			/// <summary>Optional z-buffer, the same size as the target and cleared to far with the same projection. Its
			/// depths are copied lazily into the target z-buffer; null means far depth.</summary>
			public sr_3d_z_buffer_t* depth;
			/// <summary>Clear only the target z-buffer to far, leaving pixels unchanged, so the next pass draws over existing
			/// content. The colour is ignored; image and depth must be null. False by default; clears both colour and
			/// depth.</summary>
			public bool z_buffer_only;
		}

		/// <summary>Backbuffer.DrawMesh()'s last argument and the optional ones after it, given by name. Those left out
		/// are zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_draw_mesh_args_t
		{
			/// <summary>The mesh's model transform, from model space to world space: Backbuffer.DrawMesh()'s last positional
			/// argument.</summary>
			public Transform* model;
			/// <summary>The threads to prepare and draw the mesh on: 0 for its display's (Native.sr_display_t.run), or
			/// Native.sr_run_serial for the calling thread alone.</summary>
			public IntPtr run;
			/// <summary>The material to draw every submesh with in place of its own, such as a Compositing.ColorWriteOff one
			/// for a depth pre-pass, or null for their own. Submeshes without a material are still skipped.</summary>
			public Material* material;
			/// <summary>Materials to draw single submeshes with in place of their own: an array of Mesh.submeshesCount
			/// pointers, each null for the submesh's own. Or null, the default, for every submesh's own. The array and the
			/// materials are copied, so both can change once the call returns. The materials' textures are not copied.
			/// Ignored if material is given. Submeshes without a material are still skipped.</summary>
			public Material** materials;
			/// <summary>The fog to draw it in (Fog), or null for none. Like the material, it must stay as it is until the
			/// mesh is drawn: into a display's backbuffer, until the frame is presented.</summary>
			public Fog* fog;
			/// <summary>How far the mesh is faded out, every material's colour and opacity scaled together by 1 - fade: 0,
			/// the default, for not at all, to 1 for invisible, which draws nothing, depth included. A faded mesh blends over
			/// what is behind it (see Material).</summary>
			public Fixed fade;
			/// <summary>Which submeshes to draw, a bit each: bit i for submesh i. 0, the default, draws them all. Bits past
			/// the mesh's last submesh draw nothing.</summary>
			public uint submeshes;
		}

		/// <summary>Backbuffer.DrawSprites()'s last argument and the optional ones after it, given by name. Those left
		/// out are zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_draw_sprites_args_t
		{
			/// <summary>How many sprites there are: Backbuffer.DrawSprites()'s last positional argument.</summary>
			public uint count;
			/// <summary>The threads to draw them on: 0 for its display's (Native.sr_display_t.run), or Native.sr_run_serial
			/// for the calling thread alone.</summary>
			public IntPtr run;
			/// <summary>The fog to draw them in (Fog), or null for none, as Backbuffer.DrawMesh()'s fog.</summary>
			public Fog* fog;
		}

		/// <summary>A particle system: an emitter and its live particles. Make one with new Particles(...).</summary>
		/// <remarks><para>Particles stay where they are in the world when the emitter moves, so a moving emitter leaves a
		/// trail. The particles born in a time step all come from the emitter's place at the end of it: an emitter that
		/// moves far in each step leaves them in clumps.</para></remarks>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_particles_t
		{
			/// <summary>The emitter, which can be changed at any time. Every particle takes a change to its acceleration,
			/// scale_birth, scale_death and fades at the next Particles.Advance(). The other fields apply to the particles
			/// born afterwards.</summary>
			public ParticlesEmitter emitter;
			/// <summary>The emitter's place in the world, which can be changed at any time. It starts as the identity. It
			/// places and turns the particles born afterwards, and its scale applies to their positions and velocities, not
			/// to their sprites' size.</summary>
			public Transform transform;
			/// <summary>The live particles, from the oldest to the newest, for Backbuffer.DrawSprites(). They are written by
			/// the functions here. Read-only.</summary>
			public Ref<SpriteInstance> sprites;
			/// <summary>How many particles are alive. Set it to 0 to remove them all; don't change it otherwise.</summary>
			public uint count;
			/// <summary>The most particles that can be alive at once. Read-only.</summary>
			public uint capacity;
			/// <summary>Internal: what sprites doesn't hold of each particle.</summary>
			public sr_3d_particle_motion_t* motions;
			/// <summary>Internal: the fraction of a particle due to be born, in 1/2^24ths.</summary>
			public uint births;
			/// <summary>Internal: the state of the random numbers.</summary>
			public uint random;
			/// <summary>Internal: what the last change of velocity rounded off.</summary>
			public UShort3 remainders;
			/// <summary>Internal: the allocator it was created with.</summary>
			public sr_allocator_t allocator;
		}

		/// <summary>TriangleList.PrepareMeshes()'s last argument and the optional ones after it, given by name. Those
		/// left out are zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_prepare_meshes_args_t
		{
			/// <summary>How many instances there are: TriangleList.PrepareMeshes()'s last positional argument.</summary>
			public uint count;
			/// <summary>The threads to prepare on: 0 for its display's (Native.sr_display_t.run), or Native.sr_run_serial for
			/// the calling thread alone.</summary>
			public IntPtr run;
		}

		/// <summary>TriangleList.PrepareSprites()'s last argument and the optional ones after it, given by name. Those
		/// left out are zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_prepare_sprites_args_t
		{
			/// <summary>How many sprites there are: TriangleList.PrepareSprites()'s last positional argument.</summary>
			public uint count;
			/// <summary>The fog to draw them in, as Backbuffer.DrawMesh()'s fog, or null for none.</summary>
			public Fog* fog;
		}

		/// <summary>TriangleList.Draw()'s last argument and the optional ones after it, given by name. Those left out are
		/// zero, which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_draw_triangle_list_args_t
		{
			/// <summary>The target: TriangleList.Draw()'s last positional argument.</summary>
			public sr_backbuffer_t* backbuffer;
			/// <summary>The threads to draw the bands on: 0 for its display's (Native.sr_display_t.run), or
			/// Native.sr_run_serial for the calling thread alone.</summary>
			public IntPtr run;
		}

		/// <summary>What plays one animation of an instance. Internal: Node.Animator() gives its animator.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_animator_t
		{
			/// <summary>Its clips are the animation's, or those of the mesh whose skin it poses. Of one that follows, only
			/// its clips and the key frames that its blend holds are used.</summary>
			public Animator animator;
			/// <summary>What it plays, or null for one that is free.</summary>
			public Ref<PrefabAnimation> animation;
			/// <summary>What plays the next animation on the same node, or null.</summary>
			public sr_3d_world_animator_t* next;
			/// <summary>The index of the instance's group, which its prefab's nodes come after, or 0xffff for one that
			/// follows: it plays at the time of the node's first, whose group is its own.</summary>
			public ushort group;
			/// <summary>The index of the first node whose skin the node's animations pose, or 0xffff. One that follows has
			/// none.</summary>
			public ushort first_posed_skin;
		}

		/// <summary>A world node, returned by Node(). The caller may change its fields, except for fields animated by a
		/// clip (which World.Advance() overwrites), fields marked read-only and internal fields. The fields are ordered
		/// as a draw reads them, since a world is often larger than the cache. run is near the placement because
		/// World.Advance() reads the two together for every animated node.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_node_t
		{
			/// <summary>The pose of a mesh with a skin. The library's if an animation poses the skin.</summary>
			public Pose pose;
			/// <summary>What it is found by, or 0 for none.</summary>
			public uint id;
			/// <summary>Internal: the first index of the run it was made in, 0xffff once it is removed, or in a free run's
			/// first place the next free run's.</summary>
			public ushort run;
			/// <summary>Internal: the half of its handle that tells it from the nodes before and after it in its place. Never
			/// 0.</summary>
			public ushort generation;
			/// <summary>Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it. 0
			/// for none.</summary>
			public uint scope;
			/// <summary>To read: what it holds, by its kind, or null for a group. A light's or a camera's is the node's own
			/// copy once it has one (Node.UnshareLight(), Node.UnshareCamera()), as one that an animation changes does from
			/// the start. A particle node's is its particle system (Node.Particles()).</summary>
			public void* @object;
			/// <summary>Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the
			/// mesh at rest.</summary>
			public Placement placement;
			/// <summary>How far it is faded out, from 0 for opaque to 255 for invisible. Its ancestors fade it too: what each
			/// leaves of it is multiplied.</summary>
			public byte fade;
			/// <summary>False hides it and its subtree. They can still be picked, so each draw still works out where they
			/// are: clear pickable too to save that (World.Draw()).</summary>
			public bool visible;
			/// <summary>False excludes this node and its subtree from picking, regardless of visibility.</summary>
			public bool pickable;
			/// <summary>To read: what it holds, NodeKind.Group (0) to NodeKind.Particles.</summary>
			public NodeKind kind;
			/// <summary>To read: the bone of its parent's skin that it hangs from, or
			/// Native.SR_3D_WORLD_NODE_NO_BONE.</summary>
			public byte bone;
			/// <summary>Internal: while the world is drawn, how opaque its fade and its ancestors' leave it, to 255. 0 for a
			/// hidden one, and between draws.</summary>
			public byte drawn_alpha;
			/// <summary>Internal: whether the last draw set its world transform. Out of date under a node that it
			/// didn't.</summary>
			public bool placed;
			/// <summary>Internal: whether the last draw made its world transform anew, as it then does those under
			/// it.</summary>
			public bool moved;
			/// <summary>To read: its parent, or default for the world's root alone.</summary>
			public uint parent;
			/// <summary>To read: its first child, or default.</summary>
			public uint first_child;
			/// <summary>To read: its parent's next child, or default.</summary>
			public uint next_sibling;
			/// <summary>Internal: the placement that its world transform was made from, so that one that stays is kept. With
			/// a scale of 0 it is to be made anew.</summary>
			public Placement placed_from;
			/// <summary>To read: its transform to world space, as the last draw made it. One in a subtree both hidden and not
			/// pickable keeps an older one. Node.Transform() gives it as it is now.</summary>
			public Transform world;
			/// <summary>Internal: while the world is drawn, where its origin is along the camera's +z axis: less is further
			/// away.</summary>
			public Fixed drawn_depth;
			/// <summary>Internal: while the world is drawn, the index of the node to draw after it, or 0xffff. A light, which
			/// isn't drawn, keeps the next light's here.</summary>
			public ushort next_drawn;
			/// <summary>Internal: while the world is drawn, the layer and kind of what is drawn of it next.</summary>
			public byte drawn_rank;
			/// <summary>Internal: while the world is drawn, whether what is drawn of it next goes by its index if it is
			/// opaque, before what goes by its depth.</summary>
			public bool drawn_unsorted;
			/// <summary>Internal: what plays the first animation on it, or null.</summary>
			public sr_3d_world_animator_t* animator;
			/// <summary>A sprite's frame of its sheet.</summary>
			public ushort frame;
			/// <summary>Internal: the index of the first of its own copies, of its mesh's materials or of its light or
			/// camera, or 0xffff for none.</summary>
			public ushort first_copy;
			/// <summary>Internal: in a run's first place, how many nodes the run has.</summary>
			public ushort run_count;
			/// <summary>Internal: in a run's first place, how many of its nodes aren't removed. 0 for a free run.</summary>
			public ushort run_live;
			/// <summary>Internal: the index of the next node whose skin the same animator poses, or 0xffff. It outlives the
			/// node, as its place does.</summary>
			public ushort next_posed_skin;
			/// <summary>Internal: for a skin that an animator poses, the key frame that its blend holds.</summary>
			public ushort held_frame;
		}

		/// <summary>Items in blocks that never move, found through a table of pointers to them. Internal.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_pool_t
		{
			/// <summary>The table: each block's address.</summary>
			public void** chunks;
			/// <summary>How many blocks there are.</summary>
			public uint chunks_count;
			/// <summary>How many the table has room for.</summary>
			public uint chunks_capacity;
			/// <summary>How many bytes a block has.</summary>
			public uint chunk_size;
		}

		/// <summary>The nodes of a scene as a game changes them: see new World(...). The fields from camera to clear are
		/// the caller's to change, and are set from the scene to begin with. The others are to read, or the
		/// library's.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_t
		{
			/// <summary>The camera node that it is drawn through, or default.</summary>
			public uint camera;
			/// <summary>Every mesh's and sprite's fog, or null for none.</summary>
			public Ref<Fog> fog;
			/// <summary>Drawn behind everything, or null for none.</summary>
			public Backbuffer background_image;
			/// <summary>The background's red, green and blue, each 0 to 255.</summary>
			public ColorRGB background_color;
			/// <summary>What a frame clears first: SceneClear.None (0) to SceneClear.Color.</summary>
			public SceneClear clear;
			/// <summary>To read: the node that every other is under, a group: the environment's instance.</summary>
			public uint root;
			/// <summary>To read: the camera that the last draw drew through.</summary>
			public Camera drawn_camera;
			/// <summary>Internal: the scope of the last draw's camera. 0 before the first draw.</summary>
			public uint drawn_scope;
			/// <summary>Internal: where its memory comes from.</summary>
			public sr_allocator_t allocator;
			/// <summary>Internal: its nodes.</summary>
			public sr_3d_world_pool_t nodes;
			/// <summary>Internal: its nodes' animators.</summary>
			public sr_3d_world_pool_t animators;
			/// <summary>Internal: its nodes' own copies of materials, lights and cameras.</summary>
			public sr_3d_world_pool_t copies;
			/// <summary>Internal: its nodes' particle systems, and those kept for new nodes.</summary>
			public sr_3d_world_pool_t particles;
			/// <summary>Internal: how many particle nodes it has had, which gives each random numbers of its own.</summary>
			public uint particles_started;
			/// <summary>Internal: the first index of the first free run of nodes, or 0xffff.</summary>
			public ushort free_run;
			/// <summary>Internal: the lowest index of a light, or 0xffff.</summary>
			public ushort first_light;
		}

		/// <summary>Node.Reparent()'s last argument and the optional one after it, given by name. One left out is zero,
		/// which means its default.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_node_reparent_args_t
		{
			/// <summary>The node's new parent, which can't be the node or in its subtree: Node.Reparent()'s last positional
			/// argument.</summary>
			public uint parent;
			/// <summary>True to keep the node where it is in the world. False, the default, to keep its placement.</summary>
			public bool in_place;
		}

		/// <summary>Node.ReparentToBone()'s last argument and the optional one after it, given by name. One left out is
		/// zero, which means its default.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_node_reparent_to_bone_args_t
		{
			/// <summary>The bone of the new parent's skin to hang the node from: Node.ReparentToBone()'s last positional
			/// argument.</summary>
			public uint bone;
			/// <summary>True to keep the node where it is in the world. False, the default, to keep its placement.</summary>
			public bool in_place;
		}

		/// <summary>World.Draw()'s last argument and the optional ones after it, given by name. Those left out are zero,
		/// which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_3d_world_draw_args_t
		{
			/// <summary>The z-buffer, the backbuffer's size, or null for none: World.Draw()'s last positional
			/// argument.</summary>
			public sr_3d_z_buffer_t* z_buffer;
			/// <summary>A camera of the caller's own to draw through, which draws nodes of every scope but 0. null, the
			/// default, for the world's camera node.</summary>
			public Camera* camera;
			/// <summary>The threads to prepare and draw on: 0 for its display's (Native.sr_display_t.run), or
			/// Native.sr_run_serial for the calling thread alone.</summary>
			public IntPtr run;
		}

		/// <summary>Why Assets.Load() refused a pack: the first check that failed, and what failed it.
		/// Native.sr_assets_error_text() writes it as text. The fields from type on are only for
		/// Native.sr_assets_error_kind_t.Invalid.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_assets_error_t
		{
			/// <summary>What went wrong.</summary>
			public sr_assets_error_kind_t kind;
			/// <summary>The check that failed, in English, such as "more than 256 colors": a constant. null if the pack
			/// loaded.</summary>
			public byte* reason;
			/// <summary>The value that was refused, as the pack stores it (fixed point as its bits), or 0 where the reason
			/// has none. For an animation's channel, the channel's index.</summary>
			public int value;
			/// <summary>The type of the section, and so of the asset. AssetType.Names for the names.</summary>
			public AssetType type;
			/// <summary>The asset's index in its section, where unnamed assets count too, or -1 if the section itself is
			/// refused.</summary>
			public int index;
			/// <summary>The asset's id, or 0 if it has none.</summary>
			public uint id;
			/// <summary>The asset's name, or null if the pack doesn't store it. It points into the pack's bytes, and is valid
			/// while they are.</summary>
			public byte* name;
			/// <summary>The kind of part of the asset that was refused, such as "submesh" or "node": a constant. null for the
			/// asset itself.</summary>
			public byte* part;
			/// <summary>The part's index among the asset's parts of its kind.</summary>
			public uint part_index;
		}

		/// <summary>Assets.Load()'s last argument and the optional ones after it, given by name. Those left out are zero,
		/// which means their defaults.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_assets_load_args_t
		{
			/// <summary>The allocator the block comes from: Assets.Load()'s last positional argument.</summary>
			public sr_allocator_t allocator;
			/// <summary>Receives why the pack didn't load, or Native.sr_assets_error_kind_t.None if it did. null, the
			/// default, if it isn't needed.</summary>
			public sr_assets_error_t* error;
		}

		/// <summary>An asset to write, and its name.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_assets_entry_t
		{
			/// <summary>What it is, which says what asset points to.</summary>
			public AssetType type;
			/// <summary>Its name, whose Assets.Hash() is its id. A clip's is "&lt;mesh&gt;/&lt;clip&gt;" by
			/// convention.</summary>
			public byte* name;
			/// <summary>The struct: a Backbuffer for AssetType.Texture, and so on.</summary>
			public void* asset;
		}

		/// <summary>Optional arguments for Native.sr_assets_write_with_args().</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe partial struct sr_assets_write_args_t
		{
			/// <summary>True to store the names of the pack's ids for Assets.Name(): each entry's name and the names in
			/// extra_names. The default, false, stores no names.</summary>
			public bool names;
			/// <summary>More names to store, for ids that are not entries' ids, such as node ids. Each is stored under its
			/// Assets.Hash(). null for none.</summary>
			public byte** extra_names;
			/// <summary>The number of names in extra_names.</summary>
			public uint extra_names_count;
		}

		/// <summary>2 in a row, as a C array holds them.</summary>
		[StructLayout(LayoutKind.Sequential)]
		public unsafe struct Ulong2
		{
			private ulong _0, _1;
			public const int Length = 2;
			public ulong this[int index]
			{
				readonly get { fixed (ulong* first = &_0) { return first[Library.Index(index, Length)]; } }
				set { fixed (ulong* first = &_0) { first[Library.Index(index, Length)] = value; } }
			}
		}

		/// <summary>Reads what an allocator holds, for an app to show or log. The library never calls it.</summary>
		/// <param name="allocator">The allocator.</param>
		/// <param name="usage">Filled in with what it holds.</param>
		/// <returns>False, leaving usage as it was, if the allocator has no usage function or it can't tell.</returns>
		public static bool sr_allocator_usage(sr_allocator_t* allocator, sr_allocator_usage_t* usage)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_allocator_t*, sr_allocator_usage_t*, byte>)Library.Function(0))(&result, allocator, usage) != 0) { throw Library.Failed("sr_allocator_usage"); }
			return result != 0;
		}

		/// <summary>SR_FIXED_ROUND() as a function, so that n is evaluated once.</summary>
		/// <param name="n">The number.</param>
		/// <returns>The nearest whole number, in fixed point, with halves rounded away from zero.</returns>
		public static Fixed sr_fixed_round(Fixed n)
		{
			int result;
			if (((delegate* unmanaged[Cdecl]<int*, int, byte>)Library.Function(1))(&result, n.bits) != 0) { throw Library.Failed("sr_fixed_round"); }
			return new Fixed(result);
		}

		/// <summary>See Fixed.Trig().</summary>
		public static void sr_maths_trig(Fixed a, Fixed* sina, Fixed* cosa)
		{
			if (((delegate* unmanaged[Cdecl]<int, Fixed*, Fixed*, byte>)Library.Function(2))(a.bits, sina, cosa) != 0) { throw Library.Failed("sr_maths_trig"); }
		}

		/// <summary>See Fixed.ReciprocalSqrt().</summary>
		public static Fixed sr_maths_reciprocal_sqrt(Fixed n)
		{
			int result;
			if (((delegate* unmanaged[Cdecl]<int*, int, byte>)Library.Function(3))(&result, n.bits) != 0) { throw Library.Failed("sr_maths_reciprocal_sqrt"); }
			return new Fixed(result);
		}

		/// <summary>Returns the 32-bit FNV-1a hash of a string, to find something by a number rather than its name: an
		/// asset's id (sr_assets.h) is its name's.</summary>
		/// <param name="text">The string, null-terminated. Its bytes are hashed as they are.</param>
		/// <returns>The hash.</returns>
		public static uint sr_hash_string(byte* text)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, byte*, byte>)Library.Function(4))(&result, text) != 0) { throw Library.Failed("sr_hash_string"); }
			return result;
		}

		/// <summary>Packs 8-bit channels into an ARGB colour.</summary>
		/// <param name="r">Red.</param>
		/// <param name="g">Green.</param>
		/// <param name="b">Blue.</param>
		/// <param name="a">Alpha, 255 for opaque.</param>
		/// <returns>The colour.</returns>
		public static uint sr_pack_pixel_argb(byte r, byte g, byte b, byte a)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, byte, byte, byte, byte, byte>)Library.Function(5))(&result, r, g, b, a) != 0) { throw Library.Failed("sr_pack_pixel_argb"); }
			return result;
		}

		/// <summary>Unpacks an ARGB colour into 8-bit channels.</summary>
		/// <param name="p">The colour.</param>
		/// <param name="r">Red.</param>
		/// <param name="g">Green.</param>
		/// <param name="b">Blue.</param>
		/// <param name="a">Alpha.</param>
		public static void sr_unpack_pixel_argb(uint p, byte* r, byte* g, byte* b, byte* a)
		{
			if (((delegate* unmanaged[Cdecl]<uint, byte*, byte*, byte*, byte*, byte>)Library.Function(6))(p, r, g, b, a) != 0) { throw Library.Failed("sr_unpack_pixel_argb"); }
		}

		/// <summary>Unpacks an ARGB colour into fixed-point channels from 0 to 255.</summary>
		/// <param name="p">The colour.</param>
		/// <param name="r">Red.</param>
		/// <param name="g">Green.</param>
		/// <param name="b">Blue.</param>
		/// <param name="a">Alpha.</param>
		public static void sr_unpack_pixel_argb_fixed(uint p, Fixed* r, Fixed* g, Fixed* b, Fixed* a)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, Fixed*, Fixed*, byte>)Library.Function(7))(p, r, g, b, a) != 0) { throw Library.Failed("sr_unpack_pixel_argb_fixed"); }
		}

		/// <summary>Rotates bits right.</summary>
		/// <param name="x">The bits.</param>
		/// <param name="n">How far: 1 to 31.</param>
		/// <returns>X rotated right by n bits.</returns>
		public static uint sr_rotate_right(uint x, uint n)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, uint, uint, byte>)Library.Function(8))(&result, x, n) != 0) { throw Library.Failed("sr_rotate_right"); }
			return result;
		}

		/// <summary>Spreads a pixel out for blending, so that one multiply weighs all its channels. On 565 the channels
		/// move apart, as SR_COVERAGE_MASK shows. On XRGB8888 the pixel stays as it is.</summary>
		/// <param name="color">The pixel, or an alpha texel (sr_alpha_texel_t), whose alpha is ignored.</param>
		/// <returns>The spread colour, for Native.sr_spread_scale() and Native.sr_spread_add().</returns>
		public static uint sr_coverage_spread(uint color)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, uint, byte>)Library.Function(9))(&result, color) != 0) { throw Library.Failed("sr_coverage_spread"); }
			return result;
		}

		/// <summary>Weighs a spread colour, rounding each channel to the nearest. On 565 the weight is cut to
		/// SR_COVERAGE_BITS bits after offset is added to it, so that dithered offsets average to the weight given.
		/// Weights of 0 and 256 are exact whatever the offset. XRGB8888 weighs with all 8 bits and ignores the
		/// offset.</summary>
		/// <param name="spread">The colour, from Native.sr_coverage_spread() or Native.sr_spread_scale().</param>
		/// <param name="weight">0 for black to 256 for the colour as it is.</param>
		/// <param name="offset">The pixel's dither offset, from Native.sr_alpha_dither_offsets(): 0 to 31.</param>
		/// <returns>The weighed colour, still spread.</returns>
		public static uint sr_spread_scale(uint spread, uint weight, uint offset)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, uint, uint, uint, byte>)Library.Function(10))(&result, spread, weight, offset) != 0) { throw Library.Failed("sr_spread_scale"); }
			return result;
		}

		/// <summary>Adds two spread colours as Native.sr_spread_add() does, but returns the pixel in a word whose other
		/// bits are undefined. For code that only stores the pixel, this saves an instruction on 565, the one that clears
		/// them. Convert the word to Pixel before comparing it or packing it with anything else.</summary>
		/// <param name="a">A spread colour, from Native.sr_coverage_spread() or Native.sr_spread_scale().</param>
		/// <param name="b">Another.</param>
		/// <returns>The sum. Its low bits, as many as Pixel has, are the pixel.</returns>
		public static uint sr_spread_add_bits(uint a, uint b)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, uint, uint, byte>)Library.Function(11))(&result, a, b) != 0) { throw Library.Failed("sr_spread_add_bits"); }
			return result;
		}

		/// <summary>Adds two spread colours, saturating each channel, and packs the sum as a pixel.</summary>
		/// <param name="a">A spread colour, from Native.sr_coverage_spread() or Native.sr_spread_scale().</param>
		/// <param name="b">Another.</param>
		/// <returns>The sum, a pixel in the build's format.</returns>
		public static Pixel sr_spread_add(uint a, uint b)
		{
			PixelBits result;
			if (((delegate* unmanaged[Cdecl]<PixelBits*, uint, uint, byte>)Library.Function(12))(&result, a, b) != 0) { throw Library.Failed("sr_spread_add"); }
			return new Pixel(result);
		}

		/// <summary>The dither offsets that weigh a span's pixels with Native.sr_spread_scale(), so that its blends
		/// dither as the library's do. Pixel i of a span from column x on row y takes offsets[i &amp; 3]. Each is 0 to
		/// 31, and all are 0 when SR_DITHERING is 0.</summary>
		/// <param name="x">The span's first column.</param>
		/// <param name="y">Its row.</param>
		/// <param name="offsets">The offsets of its first four pixels, which then repeat.</param>
		public static void sr_alpha_dither_offsets(int x, int y, uint* offsets)
		{
			if (((delegate* unmanaged[Cdecl]<int, int, uint*, byte>)Library.Function(13))(x, y, offsets) != 0) { throw Library.Failed("sr_alpha_dither_offsets"); }
		}

		/// <summary>Blends an alpha texel over a pixel: texel + (1 - alpha) * pixel, each channel saturated. An alpha of
		/// 255 replaces the pixel. One of 0 adds the texel's colour to the pixel, so a texel with its alpha cleared is
		/// additive. Native.sr_blend_alpha_store() draws no texel of alpha 0.</summary>
		/// <param name="texel">The texel.</param>
		/// <param name="pixel">The pixel behind it.</param>
		/// <param name="offset">The pixel's dither offset, from Native.sr_alpha_dither_offsets().</param>
		/// <returns>The blended pixel.</returns>
		public static Pixel sr_blend_alpha_texel(uint texel, Pixel pixel, uint offset)
		{
			PixelBits result;
			if (((delegate* unmanaged[Cdecl]<PixelBits*, uint, PixelBits, uint, byte>)Library.Function(14))(&result, texel, pixel.bits, offset) != 0) { throw Library.Failed("sr_blend_alpha_texel"); }
			return new Pixel(result);
		}

		/// <summary>Draws an alpha texel over a pixel as Backbuffer.DrawImage() does. A texel of alpha 0 isn't drawn, and
		/// one of 255 is copied without reading the pixel. The rest blend as Native.sr_blend_alpha_texel() blends them,
		/// but on 565 a pixel can come out a step apart.</summary>
		/// <param name="dst">The pixel.</param>
		/// <param name="texel">The texel.</param>
		/// <param name="offset">The pixel's dither offset, from Native.sr_alpha_dither_offsets().</param>
		public static void sr_blend_alpha_store(Pixel* dst, uint texel, uint offset)
		{
			if (((delegate* unmanaged[Cdecl]<Pixel*, uint, uint, byte>)Library.Function(15))(dst, texel, offset) != 0) { throw Library.Failed("sr_blend_alpha_store"); }
		}

		/// <summary>Fades an alpha texel and fogs it. Its colour and alpha are weighed by keep. Then its colour moves by
		/// share towards the fog's colour times its new alpha, so a translucent texel stays as translucent in fog. An
		/// additive texel takes black fog, which fades it towards adding nothing.</summary>
		/// <remarks><para>The colour's weights are dithered as Native.sr_spread_scale() dithers them.</para></remarks>
		/// <param name="texel">The texel.</param>
		/// <param name="keep">How much of it stays: 0 for none to 256 for all.</param>
		/// <param name="fog">The fog's colour, a pixel.</param>
		/// <param name="share">The fog's share: 0 for none to 256 for all.</param>
		/// <param name="offset">The pixel's dither offset, from Native.sr_alpha_dither_offsets().</param>
		/// <returns>The faded and fogged texel.</returns>
		public static uint sr_alpha_texel_fade(uint texel, uint keep, Pixel fog, uint share, uint offset)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, uint, uint, PixelBits, uint, uint, byte>)Library.Function(16))(&result, texel, keep, fog.bits, share, offset) != 0) { throw Library.Failed("sr_alpha_texel_fade"); }
			return result;
		}

		/// <summary>Unpacks a pixel into 8-bit channels, with 0 in the low bits a channel of the format lacks.</summary>
		/// <param name="p">The pixel.</param>
		/// <param name="r">Red.</param>
		/// <param name="g">Green.</param>
		/// <param name="b">Blue.</param>
		public static void sr_unpack_pixel(Pixel p, byte* r, byte* g, byte* b)
		{
			if (((delegate* unmanaged[Cdecl]<PixelBits, byte*, byte*, byte*, byte>)Library.Function(17))(p.bits, r, g, b) != 0) { throw Library.Failed("sr_unpack_pixel"); }
		}

		/// <summary>Packs fixed-point channels into a pixel, clamping each to 0 to 255.</summary>
		/// <param name="r">Red.</param>
		/// <param name="g">Green.</param>
		/// <param name="b">Blue.</param>
		/// <returns>The pixel.</returns>
		public static Pixel sr_pack_pixel_fixed(Fixed r, Fixed g, Fixed b)
		{
			PixelBits result;
			if (((delegate* unmanaged[Cdecl]<PixelBits*, int, int, int, byte>)Library.Function(18))(&result, r.bits, g.bits, b.bits) != 0) { throw Library.Failed("sr_pack_pixel_fixed"); }
			return new Pixel(result);
		}

		/// <summary>Unpacks a pixel into fixed-point channels from 0 to 255.</summary>
		/// <param name="p">The pixel.</param>
		/// <param name="r">Red.</param>
		/// <param name="g">Green.</param>
		/// <param name="b">Blue.</param>
		public static void sr_unpack_pixel_fixed(Pixel p, Fixed* r, Fixed* g, Fixed* b)
		{
			if (((delegate* unmanaged[Cdecl]<PixelBits, Fixed*, Fixed*, Fixed*, byte>)Library.Function(19))(p.bits, r, g, b) != 0) { throw Library.Failed("sr_unpack_pixel_fixed"); }
		}

		/// <summary>Blends a colour with premultiplied alpha over a pixel: each channel becomes c * a + p * (1 -
		/// a).</summary>
		/// <param name="r_a">Red times alpha, fixed point from 0 to 255.</param>
		/// <param name="g_a">Green times alpha.</param>
		/// <param name="b_a">Blue times alpha.</param>
		/// <param name="inv_a">1 - alpha, fixed point from 0 to 256: 256 keeps the pixel and 0 replaces it.</param>
		/// <param name="src">The pixel to blend over.</param>
		/// <returns>The blended pixel.</returns>
		public static Pixel sr_pack_pixel_fixed_blend_premult_alpha(Fixed r_a, Fixed g_a, Fixed b_a, Fixed inv_a, Pixel src)
		{
			PixelBits result;
			if (((delegate* unmanaged[Cdecl]<PixelBits*, int, int, int, int, PixelBits, byte>)Library.Function(20))(&result, r_a.bits, g_a.bits, b_a.bits, inv_a.bits, src.bits) != 0) { throw Library.Failed("sr_pack_pixel_fixed_blend_premult_alpha"); }
			return new Pixel(result);
		}

		/// <summary>An sr_run_parallel_t implementation that runs jobs on the calling thread, in index order.</summary>
		/// <param name="job">The job.</param>
		/// <param name="data">The run's data.</param>
		/// <param name="count">How many times to run it.</param>
		public static void sr_run_serial(IntPtr job, void* data, uint count)
		{
			if (((delegate* unmanaged[Cdecl]<IntPtr, void*, uint, byte>)Library.Function(21))(job, data, count) != 0) { throw Library.Failed("sr_run_serial"); }
		}

		/// <summary>Starts a run of a probe. Normally, use SR_PROBE_BEGIN() instead.</summary>
		/// <param name="scope">The run, which this function fills in.</param>
		/// <param name="probe">The probe. It must stay valid for as long as the program runs.</param>
		public static void sr_probe_begin(sr_probe_scope_t* scope, sr_probe_t* probe)
		{
			if (((delegate* unmanaged[Cdecl]<sr_probe_scope_t*, sr_probe_t*, byte>)Library.Function(22))(scope, probe) != 0) { throw Library.Failed("sr_probe_begin"); }
		}

		/// <summary>Ends a run of a probe and counts it. Normally, use SR_PROBE_END() instead.</summary>
		/// <param name="scope">The run, which must not have ended.</param>
		public static void sr_probe_end(sr_probe_scope_t* scope)
		{
			if (((delegate* unmanaged[Cdecl]<sr_probe_scope_t*, byte>)Library.Function(23))(scope) != 0) { throw Library.Failed("sr_probe_end"); }
		}

		/// <summary>Gets a probe that has run, in the order probes first ran, in SR_PROBES builds, and brings its ticks
		/// up to date. Read probes only when none is running. In builds with SR_PROBE_HOOKS alone, probes are listed but
		/// count nothing.</summary>
		/// <param name="index">0 for the first probe.</param>
		/// <returns>The probe, or null past the last one listed (SR_PROBES_MAX), and always without SR_PROBES and
		/// SR_PROBE_HOOKS.</returns>
		public static sr_probe_t* sr_probe(uint index)
		{
			sr_probe_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_probe_t**, uint, byte>)Library.Function(24))(&result, index) != 0) { throw Library.Failed("sr_probe"); }
			return result;
		}

		/// <summary>Resets every probe's count to 0. Call this only when no probe is running. Probes remain
		/// listed.</summary>
		public static void sr_probes_reset()
		{
			if (((delegate* unmanaged[Cdecl]<byte>)Library.Function(25))() != 0) { throw Library.Failed("sr_probes_reset"); }
		}

		/// <summary>See Font.TextSize().</summary>
		public static void sr_font_text_size(Font* font, uint length, byte* text, short* w, short* h)
		{
			if (((delegate* unmanaged[Cdecl]<Font*, uint, byte*, short*, short*, byte>)Library.Function(26))(font, length, text, w, h) != 0) { throw Library.Failed("sr_font_text_size"); }
		}

		/// <summary>Gives a font that you define yourself an identity: a serial number that no other font has. Without an
		/// identity, a font in memory that held another font can be mistaken for the other one. A banded display then
		/// leaves text in the other font on the screen, and nk_backbuffer_changed() reports no change.</summary>
		/// <remarks><para>Call this function once for each font, after setting its other fields and before drawing with
		/// it. Call it again after changing the font's glyphs or their images, which the library does not notice
		/// otherwise. Do not call it every frame, because each call makes a banded display redraw the bands that show
		/// text in the font. A copy of the struct keeps the identity of the original: call this function for the copy if
		/// its glyphs or their images will differ.</para><para>Fonts from Assets.Load() already have an identity.
		/// Constant fonts, such as generated ones in program memory, do not need one. Threads may call this function at
		/// the same time for different fonts.</para></remarks>
		/// <param name="font">The font.</param>
		public static void sr_font_identify(Font* font)
		{
			if (((delegate* unmanaged[Cdecl]<Font*, byte>)Library.Function(27))(font) != 0) { throw Library.Failed("sr_font_identify"); }
		}

		/// <summary>Returns the address of a row's first pixel for code that writes pixels directly, such as a scanline
		/// function. Use this instead of buffer + pitch * y: a band pixmap stores only its own rows. A banded display's
		/// backbuffer has no pixels to write.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="y">The row, inside the scissor.</param>
		/// <returns>The address of the row's first pixel.</returns>
		public static byte* sr_backbuffer_row(sr_backbuffer_t* backbuffer, int y)
		{
			byte* result;
			if (((delegate* unmanaged[Cdecl]<byte**, sr_backbuffer_t*, int, byte>)Library.Function(28))(&result, backbuffer, y) != 0) { throw Library.Failed("sr_backbuffer_row"); }
			return result;
		}

		/// <summary>See Backbuffer.Bitmap().</summary>
		public static sr_backbuffer_t* sr_bitmap_create(ushort w, ushort h, byte* bitmap_data)
		{
			sr_backbuffer_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t**, ushort, ushort, byte*, byte>)Library.Function(29))(&result, w, h, bitmap_data) != 0) { throw Library.Failed("sr_bitmap_create"); }
			return result;
		}

		/// <summary>See new Backbuffer().</summary>
		public static sr_backbuffer_t* sr_pixmap_create_with_args(ushort w, ushort h, byte* pixmap_data, sr_pixmap_create_args_t* args)
		{
			sr_backbuffer_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t**, ushort, ushort, byte*, sr_pixmap_create_args_t*, byte>)Library.Function(30))(&result, w, h, pixmap_data, args) != 0) { throw Library.Failed("sr_pixmap_create_with_args"); }
			return result;
		}

		/// <summary>See Backbuffer.UpdateMipmaps().</summary>
		public static void sr_pixmap_update_mipmaps(sr_backbuffer_t* pixmap)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, byte>)Library.Function(31))(pixmap) != 0) { throw Library.Failed("sr_pixmap_update_mipmaps"); }
		}

		/// <summary>Returns one level of a pixmap's mipmaps as a pixmap of its own, to draw into or from. It shares the
		/// pixmap's pixels, so it is valid while they are, and it must not be passed to Backbuffer.Dispose(). Its scissor
		/// is the whole level.</summary>
		/// <remarks><para>After writing to a level, increment the version of the pixmap itself (Backbuffer.version) so
		/// that a banded display draws the image again. As with any other image, a level drawn into a display's
		/// backbuffer must stay valid until the frame is presented.</para></remarks>
		/// <param name="pixmap">The pixmap.</param>
		/// <param name="level">The level: 0 for the image itself, up to the pixmap's mipmaps_count for the
		/// smallest.</param>
		/// <returns>The level.</returns>
		public static sr_backbuffer_t sr_pixmap_mipmap(sr_backbuffer_t* pixmap, byte level)
		{
			sr_backbuffer_t result;
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, sr_backbuffer_t*, byte, byte>)Library.Function(32))(&result, pixmap, level) != 0) { throw Library.Failed("sr_pixmap_mipmap"); }
			return result;
		}

		/// <summary>Gives a backbuffer that you define yourself an identity: a serial number that no other backbuffer
		/// has, and a new version. Without an identity, an image in memory that held another image can be mistaken for
		/// the other one. A banded display then leaves the other image's pixels on the screen, and
		/// nk_backbuffer_changed() reports no change.</summary>
		/// <remarks><para>Call this function once for each image, after setting its other fields and before drawing from
		/// it. Do not call it every frame, because each call makes a banded display redraw the bands that show the image.
		/// After changing the pixels of the same image, increment its version instead (Backbuffer.version). A copy of the
		/// struct keeps the identity of the original: call this function for the copy if its pixels will
		/// differ.</para><para>Backbuffers from new Backbuffer(...) and Backbuffer.Bitmap(), and textures from
		/// Assets.Load(), already have an identity. Constant images, such as fonts and icons in program memory, do not
		/// need one. Threads may call this function at the same time for different backbuffers.</para></remarks>
		/// <param name="backbuffer">The backbuffer.</param>
		public static void sr_backbuffer_identify(sr_backbuffer_t* backbuffer)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, byte>)Library.Function(33))(backbuffer) != 0) { throw Library.Failed("sr_backbuffer_identify"); }
		}

		/// <summary>Returns the number of rows drawn at a time: a banded display's band_rows, or the full height for any
		/// other backbuffer. Bands run consecutively from row 0; the last may be shorter. Use this when splitting work by
		/// band, as sr_3d.h's triangle lists do.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <returns>The rows in a band.</returns>
		public static ushort sr_backbuffer_band_rows(sr_backbuffer_t* backbuffer)
		{
			ushort result;
			if (((delegate* unmanaged[Cdecl]<ushort*, sr_backbuffer_t*, byte>)Library.Function(34))(&result, backbuffer) != 0) { throw Library.Failed("sr_backbuffer_band_rows"); }
			return result;
		}

		/// <summary>Lets a library batch drawing, as sr_3d.h's Backbuffer.DrawMesh() does. The callback is called to draw
		/// before anything else is drawn into the display backbuffer or it is drawn from as an image, and before the
		/// display presents. Resizing the display or destroying the backbuffer calls it to discard the draw instead.
		/// After drawing or discarding, the callback is forgotten; defer again to schedule more work.
		/// Native.sr_display_wait() calls it to prepare work, then keeps it deferred. The library retains the data it
		/// needs and can draw or discard the work sooner by clearing Native.sr_display_t.deferred and handling it
		/// itself.</summary>
		/// <remarks><para>Apps do not call this function. Their output is unchanged by deferred draws, provided they
		/// write pixels only through draw calls, including Native.sr_draw_callback(), as required for banded
		/// displays.</para></remarks>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="draw">The library's function.</param>
		/// <returns>False, deferring nothing, for a backbuffer that isn't a display's or one with another function
		/// deferred: draw at once instead.</returns>
		public static bool sr_backbuffer_defer(sr_backbuffer_t* backbuffer, IntPtr draw)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_backbuffer_t*, IntPtr, byte>)Library.Function(35))(&result, backbuffer, draw) != 0) { throw Library.Failed("sr_backbuffer_defer"); }
			return result != 0;
		}

		/// <summary>See Backbuffer.Dispose().</summary>
		public static void sr_backbuffer_destroy(sr_backbuffer_t* backbuffer)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, byte>)Library.Function(36))(backbuffer) != 0) { throw Library.Failed("sr_backbuffer_destroy"); }
		}

		/// <summary>See Backbuffer.ScissorReset().</summary>
		public static void sr_scissor_reset(sr_backbuffer_t* backbuffer)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, byte>)Library.Function(37))(backbuffer) != 0) { throw Library.Failed("sr_scissor_reset"); }
		}

		/// <summary>See Backbuffer.Scissor().</summary>
		public static void sr_scissor(sr_backbuffer_t* backbuffer, short x, short y, short w, short h)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, short, short, short, short, byte>)Library.Function(38))(backbuffer, x, y, w, h) != 0) { throw Library.Failed("sr_scissor"); }
		}

		/// <summary>Whether the scissor is empty, in which case nothing is drawn. An empty scissor has its right edge
		/// left of its left one, or its bottom above its top, so check for it before clamping anything to it.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <returns>True if the scissor is empty.</returns>
		public static bool sr_scissor_is_empty(sr_backbuffer_t* backbuffer)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_backbuffer_t*, byte>)Library.Function(39))(&result, backbuffer) != 0) { throw Library.Failed("sr_scissor_is_empty"); }
			return result != 0;
		}

		/// <summary>See Backbuffer.ScissorCheckRect().</summary>
		public static ushort sr_scissor_check_rect(sr_backbuffer_t* backbuffer, short x, short y, short w, short h)
		{
			ushort result;
			if (((delegate* unmanaged[Cdecl]<ushort*, sr_backbuffer_t*, short, short, short, short, byte>)Library.Function(40))(&result, backbuffer, x, y, w, h) != 0) { throw Library.Failed("sr_scissor_check_rect"); }
			return result;
		}

		/// <summary>See Backbuffer.Clear().</summary>
		public static void sr_clear(sr_backbuffer_t* backbuffer, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, PixelBits, byte>)Library.Function(41))(backbuffer, color.bits) != 0) { throw Library.Failed("sr_clear"); }
		}

		/// <summary>See Backbuffer.DrawPixel().</summary>
		public static void sr_draw_pixel(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, PixelBits, byte>)Library.Function(42))(backbuffer, flags, x, y, color.bits) != 0) { throw Library.Failed("sr_draw_pixel"); }
		}

		/// <summary>See Backbuffer.DrawLine().</summary>
		public static void sr_draw_line(sr_backbuffer_t* backbuffer, ushort flags, short x0, short y0, short x1, short y1, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, PixelBits, byte>)Library.Function(43))(backbuffer, flags, x0, y0, x1, y1, color.bits) != 0) { throw Library.Failed("sr_draw_line"); }
		}

		/// <summary>See Backbuffer.DrawLineHorizontal().</summary>
		public static void sr_draw_line_horizontal(sr_backbuffer_t* backbuffer, ushort flags, short x0, short y0, short x1, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, PixelBits, byte>)Library.Function(44))(backbuffer, flags, x0, y0, x1, color.bits) != 0) { throw Library.Failed("sr_draw_line_horizontal"); }
		}

		/// <summary>See Backbuffer.DrawLineVertical().</summary>
		public static void sr_draw_line_vertical(sr_backbuffer_t* backbuffer, ushort flags, short x0, short y0, short y1, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, PixelBits, byte>)Library.Function(45))(backbuffer, flags, x0, y0, y1, color.bits) != 0) { throw Library.Failed("sr_draw_line_vertical"); }
		}

		/// <summary>See Backbuffer.DrawRect().</summary>
		public static void sr_draw_rect_with_args(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, sr_draw_outline_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, sr_draw_outline_args_t*, byte>)Library.Function(46))(backbuffer, flags, x, y, w, h, args) != 0) { throw Library.Failed("sr_draw_rect_with_args"); }
		}

		/// <summary>See Backbuffer.FillRect().</summary>
		public static void sr_fill_rect(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, PixelBits, byte>)Library.Function(47))(backbuffer, flags, x, y, w, h, color.bits) != 0) { throw Library.Failed("sr_fill_rect"); }
		}

		/// <summary>See Backbuffer.FillRectMultiColor().</summary>
		public static void sr_fill_rect_multi_color(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, uint tl, uint tr, uint bl, uint br)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, uint, uint, uint, uint, byte>)Library.Function(48))(backbuffer, flags, x, y, w, h, tl, tr, bl, br) != 0) { throw Library.Failed("sr_fill_rect_multi_color"); }
		}

		/// <summary>See Backbuffer.DrawCircle().</summary>
		public static void sr_draw_circle_with_args(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, sr_draw_outline_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, sr_draw_outline_args_t*, byte>)Library.Function(49))(backbuffer, flags, x, y, w, h, args) != 0) { throw Library.Failed("sr_draw_circle_with_args"); }
		}

		/// <summary>See Backbuffer.FillCircle().</summary>
		public static void sr_fill_circle(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, PixelBits, byte>)Library.Function(50))(backbuffer, flags, x, y, w, h, color.bits) != 0) { throw Library.Failed("sr_fill_circle"); }
		}

		/// <summary>See Backbuffer.DrawRectRounded().</summary>
		public static void sr_draw_rect_rounded_with_args(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, short radius, sr_draw_outline_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, short, sr_draw_outline_args_t*, byte>)Library.Function(51))(backbuffer, flags, x, y, w, h, radius, args) != 0) { throw Library.Failed("sr_draw_rect_rounded_with_args"); }
		}

		/// <summary>See Backbuffer.FillRectRounded().</summary>
		public static void sr_fill_rect_rounded(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, short radius, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, short, PixelBits, byte>)Library.Function(52))(backbuffer, flags, x, y, w, h, radius, color.bits) != 0) { throw Library.Failed("sr_fill_rect_rounded"); }
		}

		/// <summary>See Backbuffer.DrawArc().</summary>
		public static void sr_draw_arc_with_args(sr_backbuffer_t* backbuffer, ushort flags, short cx, short cy, short radius, Fixed a_min, Fixed a_max, sr_draw_outline_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, int, int, sr_draw_outline_args_t*, byte>)Library.Function(53))(backbuffer, flags, cx, cy, radius, a_min.bits, a_max.bits, args) != 0) { throw Library.Failed("sr_draw_arc_with_args"); }
		}

		/// <summary>See Backbuffer.DrawArcClosed().</summary>
		public static void sr_draw_arc_closed(sr_backbuffer_t* backbuffer, ushort flags, short cx, short cy, short radius, Fixed a_min, Fixed a_max, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, int, int, PixelBits, byte>)Library.Function(54))(backbuffer, flags, cx, cy, radius, a_min.bits, a_max.bits, color.bits) != 0) { throw Library.Failed("sr_draw_arc_closed"); }
		}

		/// <summary>See Backbuffer.FillArc().</summary>
		public static void sr_fill_arc(sr_backbuffer_t* backbuffer, ushort flags, short cx, short cy, short radius, Fixed a_min, Fixed a_max, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, int, int, PixelBits, byte>)Library.Function(55))(backbuffer, flags, cx, cy, radius, a_min.bits, a_max.bits, color.bits) != 0) { throw Library.Failed("sr_fill_arc"); }
		}

		/// <summary>See Backbuffer.DrawTriangle().</summary>
		public static void sr_draw_triangle(sr_backbuffer_t* backbuffer, ushort flags, short x0, short y0, short x1, short y1, short x2, short y2, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, short, short, PixelBits, byte>)Library.Function(56))(backbuffer, flags, x0, y0, x1, y1, x2, y2, color.bits) != 0) { throw Library.Failed("sr_draw_triangle"); }
		}

		/// <summary>See Backbuffer.FillTriangle().</summary>
		public static void sr_fill_triangle(sr_backbuffer_t* backbuffer, ushort flags, short x0, short y0, short x1, short y1, short x2, short y2, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, short, short, PixelBits, byte>)Library.Function(57))(backbuffer, flags, x0, y0, x1, y1, x2, y2, color.bits) != 0) { throw Library.Failed("sr_fill_triangle"); }
		}

		/// <summary>See Backbuffer.DrawCurve().</summary>
		public static void sr_draw_curve(sr_backbuffer_t* backbuffer, ushort flags, short x0, short y0, short x1, short y1, short x2, short y2, short x3, short y3, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, short, short, short, short, PixelBits, byte>)Library.Function(58))(backbuffer, flags, x0, y0, x1, y1, x2, y2, x3, y3, color.bits) != 0) { throw Library.Failed("sr_draw_curve"); }
		}

		/// <summary>See Backbuffer.DrawPolyline().</summary>
		public static void sr_draw_polyline(sr_backbuffer_t* backbuffer, ushort flags, short* coords, ushort count, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short*, ushort, PixelBits, byte>)Library.Function(59))(backbuffer, flags, coords, count, color.bits) != 0) { throw Library.Failed("sr_draw_polyline"); }
		}

		/// <summary>See Backbuffer.DrawPolygon().</summary>
		public static void sr_draw_polygon(sr_backbuffer_t* backbuffer, ushort flags, short* coords, ushort count, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short*, ushort, PixelBits, byte>)Library.Function(60))(backbuffer, flags, coords, count, color.bits) != 0) { throw Library.Failed("sr_draw_polygon"); }
		}

		/// <summary>See Backbuffer.FillPolygon().</summary>
		public static void sr_fill_polygon(sr_backbuffer_t* backbuffer, ushort flags, short* coords, ushort count, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short*, ushort, PixelBits, byte>)Library.Function(61))(backbuffer, flags, coords, count, color.bits) != 0) { throw Library.Failed("sr_fill_polygon"); }
		}

		/// <summary>See Backbuffer.DrawImage().</summary>
		public static void sr_draw_image(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, short w, short h, sr_backbuffer_t* image, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, short, short, sr_backbuffer_t*, PixelBits, byte>)Library.Function(62))(backbuffer, flags, x, y, w, h, image, color.bits) != 0) { throw Library.Failed("sr_draw_image"); }
		}

		/// <summary>See SpriteSheet.FrameSize().</summary>
		public static void sr_sprite_sheet_frame_size(SpriteSheet* sheet, short* w, short* h)
		{
			if (((delegate* unmanaged[Cdecl]<SpriteSheet*, short*, short*, byte>)Library.Function(63))(sheet, w, h) != 0) { throw Library.Failed("sr_sprite_sheet_frame_size"); }
		}

		/// <summary>See SpriteSheet.Frame().</summary>
		public static SpriteFrame sr_sprite_sheet_frame(SpriteSheet* sheet, uint frame)
		{
			SpriteFrame result;
			if (((delegate* unmanaged[Cdecl]<SpriteFrame*, SpriteSheet*, uint, byte>)Library.Function(64))(&result, sheet, frame) != 0) { throw Library.Failed("sr_sprite_sheet_frame"); }
			return result;
		}

		/// <summary>See Backbuffer.DrawSprite().</summary>
		public static void sr_draw_sprite_with_args(sr_backbuffer_t* backbuffer, ushort flags, short x, short y, SpriteSheet* sheet, sr_draw_sprite_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, short, short, SpriteSheet*, sr_draw_sprite_args_t*, byte>)Library.Function(65))(backbuffer, flags, x, y, sheet, args) != 0) { throw Library.Failed("sr_draw_sprite_with_args"); }
		}

		/// <summary>See Backbuffer.DrawText().</summary>
		public static void sr_draw_text(sr_backbuffer_t* backbuffer, ushort flags, uint length, byte* text, short x, short y, short w, short h, Font* font, Pixel color)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, uint, byte*, short, short, short, short, Font*, PixelBits, byte>)Library.Function(66))(backbuffer, flags, length, text, x, y, w, h, font, color.bits) != 0) { throw Library.Failed("sr_draw_text"); }
		}

		/// <summary>Draws with a caller-supplied function as a single draw call. Use it for content the library does not
		/// draw, such as sr_3d.h's triangle lists, or to record several operations as one.</summary>
		/// <remarks><para>For a pixmap, draw is called immediately. A banded display instead records a copy of data. When
		/// the frame is presented, it calls draw with that copy once for each band intersecting rows y0 through y1. The
		/// callback receives the band's pixmap and this call's scissor clipped to the band. It must draw only within
		/// those rows and the scissor, and produce the same pixels whether drawing all its rows at once or one band at a
		/// time. A band is skipped when its recorded calls match the previous frame's (see Native.sr_display_create()).
		/// Change data whenever the output changes, and zero its padding; otherwise padding differences alone can force a
		/// redraw.</para></remarks>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="y0">The first row draw can draw in.</param>
		/// <param name="y1">The last row draw can draw in.</param>
		/// <param name="draw">The function.</param>
		/// <param name="data">The data to pass to draw. A recording copies size bytes, but not anything data points to;
		/// pointed-to data must remain unchanged until presentation. The copy is compared with the previous frame's
		/// data.</param>
		/// <param name="size">The data's size in bytes.</param>
		/// <returns>False if a banded display's backbuffer didn't record the call, because the rows are outside the
		/// scissor or there was no room. draw is then never called.</returns>
		public static bool sr_draw_callback(sr_backbuffer_t* backbuffer, short y0, short y1, IntPtr draw, void* data, uint size)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_backbuffer_t*, short, short, IntPtr, void*, uint, byte>)Library.Function(67))(&result, backbuffer, y0, y1, draw, data, size) != 0) { throw Library.Failed("sr_draw_callback"); }
			return result != 0;
		}

		/// <summary>Adds each attribute's step to it, for a scanline function moving on to the next pixel.
		/// Native.sr_attributes_step1() to Native.sr_attributes_step8() do the same, faster, for a count known when
		/// compiling.</summary>
		/// <param name="n">How many attributes.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step(ushort n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<ushort, Fixed*, Fixed*, byte>)Library.Function(68))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step"); }
		}

		/// <summary>Native.sr_attributes_step() for 1 attribute.</summary>
		/// <param name="n">How many attributes, at least 1.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step1(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(69))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step1"); }
		}

		/// <summary>Native.sr_attributes_step() for 2 attributes.</summary>
		/// <param name="n">How many attributes, at least 2.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step2(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(70))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step2"); }
		}

		/// <summary>Native.sr_attributes_step() for 3 attributes.</summary>
		/// <param name="n">How many attributes, at least 3.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step3(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(71))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step3"); }
		}

		/// <summary>Native.sr_attributes_step() for 4 attributes.</summary>
		/// <param name="n">How many attributes, at least 4.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step4(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(72))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step4"); }
		}

		/// <summary>Native.sr_attributes_step() for 5 attributes.</summary>
		/// <param name="n">How many attributes, at least 5.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step5(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(73))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step5"); }
		}

		/// <summary>Native.sr_attributes_step() for 6 attributes.</summary>
		/// <param name="n">How many attributes, at least 6.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step6(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(74))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step6"); }
		}

		/// <summary>Native.sr_attributes_step() for 7 attributes.</summary>
		/// <param name="n">How many attributes, at least 7.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step7(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(75))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step7"); }
		}

		/// <summary>Native.sr_attributes_step() for 8 attributes.</summary>
		/// <param name="n">How many attributes, at least 8.</param>
		/// <param name="a">The attributes.</param>
		/// <param name="a_step">Their steps.</param>
		public static void sr_attributes_step8(uint n, Fixed* a, Fixed* a_step)
		{
			if (((delegate* unmanaged[Cdecl]<uint, Fixed*, Fixed*, byte>)Library.Function(76))(n, a, a_step) != 0) { throw Library.Failed("sr_attributes_step8"); }
		}

		/// <summary>A scanline function that blends a gradient over the backbuffer, dithered (SR_DITHER). Its attributes
		/// are red, green and blue times alpha, fixed point from 0 to 255, then 1 - alpha from 0 to 256, as
		/// Native.sr_pack_pixel_fixed_blend_premult_alpha() takes them.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="x">The first pixel's column.</param>
		/// <param name="y">The row.</param>
		/// <param name="width">How many pixels, at least 1.</param>
		/// <param name="n">How many attributes: 4.</param>
		/// <param name="a">The attributes at the first pixel.</param>
		/// <param name="a_step">How much they change from one pixel to the next.</param>
		/// <param name="data">Unused.</param>
		public static void sr_interpolate_scanline_RGBA_premult(sr_backbuffer_t* backbuffer, int x, int y, int width, uint n, Fixed* a, Fixed* a_step, void* data)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, int, int, int, uint, Fixed*, Fixed*, void*, byte>)Library.Function(77))(backbuffer, x, y, width, n, a, a_step, data) != 0) { throw Library.Failed("sr_interpolate_scanline_RGBA_premult"); }
		}

		/// <summary>A scanline function that draws a gradient, dithered (SR_DITHER). Its attributes are red, green and
		/// blue, fixed point from 0 to 255.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="x">The first pixel's column.</param>
		/// <param name="y">The row.</param>
		/// <param name="width">How many pixels, at least 1.</param>
		/// <param name="n">How many attributes: 3.</param>
		/// <param name="a">The attributes at the first pixel.</param>
		/// <param name="a_step">How much they change from one pixel to the next.</param>
		/// <param name="data">Unused.</param>
		public static void sr_interpolate_scanline_RGB(sr_backbuffer_t* backbuffer, int x, int y, int width, uint n, Fixed* a, Fixed* a_step, void* data)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, int, int, int, uint, Fixed*, Fixed*, void*, byte>)Library.Function(78))(backbuffer, x, y, width, n, a, a_step, data) != 0) { throw Library.Failed("sr_interpolate_scanline_RGB"); }
		}

		/// <summary>A scanline function that fills with one colour, without attributes.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="x">The first pixel's column.</param>
		/// <param name="y">The row.</param>
		/// <param name="width">How many pixels, at least 1.</param>
		/// <param name="n">How many attributes: unused.</param>
		/// <param name="a">Unused.</param>
		/// <param name="a_step">Unused.</param>
		/// <param name="data">The colour, as data.id.</param>
		public static void sr_interpolate_scanline_color(sr_backbuffer_t* backbuffer, int x, int y, int width, uint n, Fixed* a, Fixed* a_step, void* data)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, int, int, int, uint, Fixed*, Fixed*, void*, byte>)Library.Function(79))(backbuffer, x, y, width, n, a, a_step, data) != 0) { throw Library.Failed("sr_interpolate_scanline_color"); }
		}

		/// <summary>Draws a triangle with per-vertex attributes, one row at a time, using a scanline function. That
		/// function calculates each pixel from the interpolated attributes. A vertex contains n fixed-point values:
		/// screen-space x and y (which may be fractional), followed by its attributes.</summary>
		/// <remarks><para>Pixel centres lie at whole coordinates. Centres on left or flat-top edges are inside; those on
		/// right or bottom edges are outside. Triangles that share an edge therefore draw each pixel once, regardless of
		/// winding. Pixels outside the scissor are skipped. Clipping does not change which other pixels are drawn or
		/// their attributes. A triangle so thin that an attribute's gradient doesn't fit in Fixed isn't drawn. It covers
		/// next to no pixel centres anyway.</para></remarks>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="n">The vertex size: 2 plus the number of attributes, which is at most
		/// Native.SR_ATTRIBUTES_MAX_SIZE.</param>
		/// <param name="v0">The first vertex.</param>
		/// <param name="v1">The second vertex.</param>
		/// <param name="v2">The third vertex.</param>
		/// <param name="interpolate_scanline">The scanline function.</param>
		/// <param name="data">Data for the scanline function.</param>
		public static void sr_interpolate_triangle(sr_backbuffer_t* backbuffer, ushort flags, ushort n, Fixed* v0, Fixed* v1, Fixed* v2, IntPtr interpolate_scanline, void* data)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, ushort, Fixed*, Fixed*, Fixed*, IntPtr, void*, byte>)Library.Function(80))(backbuffer, flags, n, v0, v1, v2, interpolate_scanline, data) != 0) { throw Library.Failed("sr_interpolate_triangle"); }
		}

		/// <summary>Performs the part of Native.sr_interpolate_triangle() that does not need the backbuffer: sorting the
		/// vertices and calculating attribute gradients. Set up a triangle once if it will be drawn several times, across
		/// several row bands, or before it can be drawn. Draw it with Native.sr_interpolate_set_up_triangle().</summary>
		/// <param name="triangle">Where to store the set-up triangle. It uses as many values as the three input vertices:
		/// the top vertex, the other two vertices' x and y, then the attributes' gradients along x and y.</param>
		/// <param name="n">The vertex size, as for Native.sr_interpolate_triangle().</param>
		/// <param name="v0">The first vertex.</param>
		/// <param name="v1">The second vertex.</param>
		/// <param name="v2">The third vertex.</param>
		/// <returns>False if the triangle draws nothing anywhere: it has no area, it lies between two columns or two rows
		/// of pixel centres, or a gradient doesn't fit in Fixed. triangle is then undefined.</returns>
		public static bool sr_set_up_triangle(Fixed* triangle, ushort n, Fixed* v0, Fixed* v1, Fixed* v2)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, Fixed*, ushort, Fixed*, Fixed*, Fixed*, byte>)Library.Function(81))(&result, triangle, n, v0, v1, v2) != 0) { throw Library.Failed("sr_set_up_triangle"); }
			return result != 0;
		}

		/// <summary>Draws a triangle set up by Native.sr_set_up_triangle(). Its pixels and attributes are those
		/// Native.sr_interpolate_triangle() draws.</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="n">The vertex size.</param>
		/// <param name="triangle">The set-up triangle.</param>
		/// <param name="interpolate_scanline">The scanline function.</param>
		/// <param name="data">Data for the scanline function.</param>
		public static void sr_interpolate_set_up_triangle(sr_backbuffer_t* backbuffer, ushort flags, ushort n, Fixed* triangle, IntPtr interpolate_scanline, void* data)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, ushort, Fixed*, IntPtr, void*, byte>)Library.Function(82))(backbuffer, flags, n, triangle, interpolate_scanline, data) != 0) { throw Library.Failed("sr_interpolate_set_up_triangle"); }
		}

		/// <summary>Draws an attributed polygon in one operation, using the same edge rule and clipping as
		/// Native.sr_interpolate_triangle(). The polygon may be concave or self-intersecting; it is filled using the
		/// even-odd rule.</summary>
		/// <remarks><para>Attributes must lie on a plane and vary linearly with x and y over the polygon, as they do on a
		/// triangle; this is asserted, allowing for rounding. The function derives their gradients from the first vertex
		/// and two other vertices that form a large triangle with it. Attributes on the remaining vertices are ignored. A
		/// sliver of a polygon, or one whose gradients don't fit in Fixed, isn't drawn.</para></remarks>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="n">The vertex size, as for Native.sr_interpolate_triangle().</param>
		/// <param name="count">How many vertices. At most Native.SR_MAX_POLY_EDGES_PER_ROW edges can cross any row
		/// (asserted; without asserts, the rest are left out).</param>
		/// <param name="vertices">The vertices, in order around the polygon.</param>
		/// <param name="interpolate_scanline">The scanline function.</param>
		/// <param name="data">Data for the scanline function.</param>
		public static void sr_interpolate_polygon(sr_backbuffer_t* backbuffer, ushort flags, ushort n, ushort count, Fixed** vertices, IntPtr interpolate_scanline, void* data)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, ushort, ushort, ushort, Fixed**, IntPtr, void*, byte>)Library.Function(83))(backbuffer, flags, n, count, vertices, interpolate_scanline, data) != 0) { throw Library.Failed("sr_interpolate_polygon"); }
		}

		/// <summary>Whether a backbuffer records what is drawn into it instead of holding pixels, as a banded display's
		/// does (see Native.sr_display_create()).</summary>
		/// <param name="backbuffer">The backbuffer.</param>
		/// <returns>True if it records.</returns>
		public static bool sr_backbuffer_is_recording(sr_backbuffer_t* backbuffer)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_backbuffer_t*, byte>)Library.Function(84))(&result, backbuffer) != 0) { throw Library.Failed("sr_backbuffer_is_recording"); }
			return result != 0;
		}

		/// <summary>Creates a display with a backbuffer for drawing frames and functions for sending them to the screen
		/// through Native.sr_display_present(). data starts cleared and rotation starts at 0; the caller can set
		/// both.</summary>
		/// <remarks><para>If the whole frame fits in memory, the backbuffer is a pixmap (band_rows is 0). Frames are
		/// drawn into it and sent as a whole.</para><para>A banded display is for a screen that keeps the frame in its
		/// own memory when the full frame does not fit in the backbuffer. Like LVGL's partial rendering, it draws and
		/// sends one band of band_rows rows at a time. Its backbuffer stores no pixels: draw calls are recorded with
		/// their scissors and assigned to the bands they can affect. Native.sr_display_present() draws each band's calls
		/// into one of two band pixmaps, clipped to that band, then sends it while drawing the next band into the other
		/// pixmap. The resulting pixels match those from drawing into a full-frame pixmap. If a band's calls and
		/// arguments match the previous frame, it is neither drawn nor sent because the screen already shows it. A static
		/// interface therefore costs only the recording.</para><para>A banded display records each call's arguments, but
		/// not the data they point to. For images, it records the scissor, chroma key and version, but not the pixels. It
		/// also does not copy fonts, data referenced by Native.sr_draw_callback(), or data passed to a scanline function.
		/// Keep these resources unchanged until the frame is presented. The display detects changed bands by comparing
		/// recorded calls. When referenced content changes, increment an image's version or call
		/// Native.sr_display_invalidate() to redraw every band. The backbuffer cannot be read back, and band pixmaps do
		/// not retain pixels between frames, so draw every screen pixel each frame.</para></remarks>
		/// <param name="width">The screen width in pixels, at most new Backbuffer(...)'s limit.</param>
		/// <param name="height">The screen's height in pixels.</param>
		/// <param name="band_rows">0 or height or more for a full-frame backbuffer; otherwise, the number of rows in each
		/// band.</param>
		/// <param name="destroy">Frees the display's own data, for Native.sr_display_destroy(); or null.</param>
		/// <param name="send">Starts sending pixels to the screen.</param>
		/// <param name="wait">Waits for what send started; null if send returns once its pixels have been sent.</param>
		/// <returns>The display, or null if width is too wide or an allocation fails, which leaves nothing
		/// allocated.</returns>
		public static sr_display_t* sr_display_create(ushort width, ushort height, ushort band_rows, IntPtr destroy, IntPtr send, IntPtr wait)
		{
			sr_display_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_display_t**, ushort, ushort, ushort, IntPtr, IntPtr, IntPtr, byte>)Library.Function(85))(&result, width, height, band_rows, destroy, send, wait) != 0) { throw Library.Failed("sr_display_create"); }
			return result;
		}

		/// <summary>Changes a display's frame size between frames, as when a desktop window is resized. It waits for any
		/// transfer to finish, then resizes the backbuffer and, for a banded display, its band pixmaps and recording.
		/// display.backbuffer remains the same object, but its pixels become undefined. The recording and any deferred
		/// work are discarded, and the scissor is reset to the whole frame. A banded display remains banded at every
		/// size.</summary>
		/// <remarks><para>Buffers only grow, to the larger of the new size required or twice their previous capacity.
		/// They retain their memory when the display shrinks, so resizing a window allocates occasionally rather than at
		/// every step.</para></remarks>
		/// <param name="display">The display.</param>
		/// <param name="width">The new width in pixels, at most new Backbuffer(...)'s.</param>
		/// <param name="height">The new height in pixels.</param>
		/// <returns>True if the display has the new size, or false if width is too wide or an allocation failed, which
		/// leaves it as it was.</returns>
		public static bool sr_display_resize(sr_display_t* display, ushort width, ushort height)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_display_t*, ushort, ushort, byte>)Library.Function(86))(&result, display, width, height) != 0) { throw Library.Failed("sr_display_resize"); }
			return result != 0;
		}

		/// <summary>Destroys a display: waits for what it is sending, frees its own data with its destroy function, then
		/// frees its backbuffer and band pixmaps.</summary>
		/// <param name="display">The display.</param>
		public static void sr_display_destroy(sr_display_t* display)
		{
			if (((delegate* unmanaged[Cdecl]<sr_display_t*, byte>)Library.Function(87))(display) != 0) { throw Library.Failed("sr_display_destroy"); }
		}

		/// <summary>Sends the frame in a display's backbuffer to the screen, after the previous frame has finished
		/// sending. If the display has a wait function, this call may return while the frame is still being sent. You can
		/// then overlap the transfer with work that does not draw, such as preparing meshes for the next frame. Call
		/// Native.sr_display_wait() before drawing into the backbuffer again. Work deferred by a library, such as
		/// sr_3d.h's mesh draws, is performed first (Native.sr_backbuffer_defer()).</summary>
		/// <remarks><para>A banded display draws its recording from the top, one band at a time. It sends each band while
		/// drawing the next, then discards the recording. Bands unchanged from the previous frame are skipped. The first
		/// frame, and the first frame after Native.sr_display_resize() or Native.sr_display_invalidate(), draw and send
		/// every band. This call may return while the last band is still being sent.</para></remarks>
		/// <param name="display">The display.</param>
		public static void sr_display_present(sr_display_t* display)
		{
			if (((delegate* unmanaged[Cdecl]<sr_display_t*, byte>)Library.Function(88))(display) != 0) { throw Library.Failed("sr_display_present"); }
		}

		/// <summary>Makes the next Native.sr_display_present() draw and send every band, even if unchanged. Use this if
		/// the screen has lost its contents, for example after sleeping or changing rotation. A display with a full-frame
		/// backbuffer already sends the whole frame every time.</summary>
		/// <param name="display">The display.</param>
		public static void sr_display_invalidate(sr_display_t* display)
		{
			if (((delegate* unmanaged[Cdecl]<sr_display_t*, byte>)Library.Function(89))(display) != 0) { throw Library.Failed("sr_display_invalidate"); }
		}

		/// <summary>Waits until the last presented frame has finished sending, so the backbuffer can be drawn into again.
		/// It returns immediately if the display has no wait function, is not sending a frame, or is banded; a banded
		/// display's backbuffer records calls and is always available for drawing. Before waiting, it performs any
		/// deferred work that writes no pixels, such as preparing sr_3d.h's meshes, so that work overlaps the previous
		/// frame's transfer.</summary>
		/// <param name="display">The display.</param>
		public static void sr_display_wait(sr_display_t* display)
		{
			if (((delegate* unmanaged[Cdecl]<sr_display_t*, byte>)Library.Function(90))(display) != 0) { throw Library.Failed("sr_display_wait"); }
		}

		/// <summary>See Transform.Identity().</summary>
		public static void sr_3d_transform_identity(Transform* transform)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, byte>)Library.Function(91))(transform) != 0) { throw Library.Failed("sr_3d_transform_identity"); }
		}

		/// <summary>See Transform.Multiply().</summary>
		public static void sr_3d_transform_multiply(Transform* result, Transform* a, Transform* b)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, Transform*, Transform*, byte>)Library.Function(92))(result, a, b) != 0) { throw Library.Failed("sr_3d_transform_multiply"); }
		}

		/// <summary>See Transform.Translate().</summary>
		public static void sr_3d_transform_translate(Transform* transform, Fixed x, Fixed y, Fixed z)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, int, int, int, byte>)Library.Function(93))(transform, x.bits, y.bits, z.bits) != 0) { throw Library.Failed("sr_3d_transform_translate"); }
		}

		/// <summary>See Transform.RotateX().</summary>
		public static void sr_3d_transform_rotate_x(Transform* transform, Fixed sina, Fixed cosa)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, int, int, byte>)Library.Function(94))(transform, sina.bits, cosa.bits) != 0) { throw Library.Failed("sr_3d_transform_rotate_x"); }
		}

		/// <summary>See Transform.RotateY().</summary>
		public static void sr_3d_transform_rotate_y(Transform* transform, Fixed sina, Fixed cosa)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, int, int, byte>)Library.Function(95))(transform, sina.bits, cosa.bits) != 0) { throw Library.Failed("sr_3d_transform_rotate_y"); }
		}

		/// <summary>See Transform.RotateZ().</summary>
		public static void sr_3d_transform_rotate_z(Transform* transform, Fixed sina, Fixed cosa)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, int, int, byte>)Library.Function(96))(transform, sina.bits, cosa.bits) != 0) { throw Library.Failed("sr_3d_transform_rotate_z"); }
		}

		/// <summary>See Transform.Scale().</summary>
		public static void sr_3d_transform_scale(Transform* transform, Fixed x, Fixed y, Fixed z)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, int, int, int, byte>)Library.Function(97))(transform, x.bits, y.bits, z.bits) != 0) { throw Library.Failed("sr_3d_transform_scale"); }
		}

		/// <summary>See Transform.Point().</summary>
		public static void sr_3d_transform_point(Fixed* result, Transform* transform, Fixed* point)
		{
			if (((delegate* unmanaged[Cdecl]<Fixed*, Transform*, Fixed*, byte>)Library.Function(98))(result, transform, point) != 0) { throw Library.Failed("sr_3d_transform_point"); }
		}

		/// <summary>See Transform.Direction().</summary>
		public static void sr_3d_transform_direction(Fixed* result, Transform* transform, Fixed* direction)
		{
			if (((delegate* unmanaged[Cdecl]<Fixed*, Transform*, Fixed*, byte>)Library.Function(99))(result, transform, direction) != 0) { throw Library.Failed("sr_3d_transform_direction"); }
		}

		/// <summary>See Quaternion.Rotation().</summary>
		public static void sr_3d_quaternion_rotation(Quaternion* q, Fixed degrees, Fixed x, Fixed y, Fixed z)
		{
			if (((delegate* unmanaged[Cdecl]<Quaternion*, int, int, int, int, byte>)Library.Function(100))(q, degrees.bits, x.bits, y.bits, z.bits) != 0) { throw Library.Failed("sr_3d_quaternion_rotation"); }
		}

		/// <summary>See Quaternion.Multiply().</summary>
		public static void sr_3d_quaternion_multiply(Quaternion* result, Quaternion* a, Quaternion* b)
		{
			if (((delegate* unmanaged[Cdecl]<Quaternion*, Quaternion*, Quaternion*, byte>)Library.Function(101))(result, a, b) != 0) { throw Library.Failed("sr_3d_quaternion_multiply"); }
		}

		/// <summary>See Quaternion.Interpolate().</summary>
		public static void sr_3d_quaternion_interpolate(Quaternion* result, Quaternion* a, Quaternion* b, Fixed f)
		{
			if (((delegate* unmanaged[Cdecl]<Quaternion*, Quaternion*, Quaternion*, int, byte>)Library.Function(102))(result, a, b, f.bits) != 0) { throw Library.Failed("sr_3d_quaternion_interpolate"); }
		}

		/// <summary>See Quaternion.Normalize().</summary>
		public static void sr_3d_quaternion_normalize(Quaternion* q)
		{
			if (((delegate* unmanaged[Cdecl]<Quaternion*, byte>)Library.Function(103))(q) != 0) { throw Library.Failed("sr_3d_quaternion_normalize"); }
		}

		/// <summary>See Transform.Rotate().</summary>
		public static void sr_3d_transform_rotate(Transform* transform, Quaternion* q)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, Quaternion*, byte>)Library.Function(104))(transform, q) != 0) { throw Library.Failed("sr_3d_transform_rotate"); }
		}

		/// <summary>See Transform.FromPlacement().</summary>
		public static void sr_3d_transform_from_placement(Transform* transform, Placement* placement)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, Placement*, byte>)Library.Function(105))(transform, placement) != 0) { throw Library.Failed("sr_3d_transform_from_placement"); }
		}

		/// <summary>See Fixed.LinearInterpolate().</summary>
		public static void sr_3d_linear_interpolate(Fixed* result, Fixed* a, Fixed* b, Fixed f, uint count)
		{
			if (((delegate* unmanaged[Cdecl]<Fixed*, Fixed*, Fixed*, int, uint, byte>)Library.Function(106))(result, a, b, f.bits, count) != 0) { throw Library.Failed("sr_3d_linear_interpolate"); }
		}

		/// <summary>See Transform.LookAt().</summary>
		public static void sr_3d_transform_look_at(Transform* transform, Fixed* eye, Fixed* target, Fixed* up)
		{
			if (((delegate* unmanaged[Cdecl]<Transform*, Fixed*, Fixed*, Fixed*, byte>)Library.Function(107))(transform, eye, target, up) != 0) { throw Library.Failed("sr_3d_transform_look_at"); }
		}

		/// <summary>See Projection.Perspective().</summary>
		public static void sr_3d_perspective_init(Projection* projection, Fixed fovy, Fixed aspect, Fixed near, Fixed far)
		{
			if (((delegate* unmanaged[Cdecl]<Projection*, int, int, int, int, byte>)Library.Function(108))(projection, fovy.bits, aspect.bits, near.bits, far.bits) != 0) { throw Library.Failed("sr_3d_perspective_init"); }
		}

		/// <summary>See Projection.Orthographic().</summary>
		public static void sr_3d_orthographic_init(Projection* projection, Fixed width, Fixed height, Fixed near, Fixed far)
		{
			if (((delegate* unmanaged[Cdecl]<Projection*, int, int, int, int, byte>)Library.Function(109))(projection, width.bits, height.bits, near.bits, far.bits) != 0) { throw Library.Failed("sr_3d_orthographic_init"); }
		}

		/// <summary>See new ZBuffer().</summary>
		public static sr_3d_z_buffer_t* sr_3d_z_buffer_create(ushort width, ushort height)
		{
			sr_3d_z_buffer_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_3d_z_buffer_t**, ushort, ushort, byte>)Library.Function(110))(&result, width, height) != 0) { throw Library.Failed("sr_3d_z_buffer_create"); }
			return result;
		}

		/// <summary>See ZBuffer.Dispose().</summary>
		public static void sr_3d_z_buffer_destroy(sr_3d_z_buffer_t* z_buffer)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_z_buffer_t*, byte>)Library.Function(111))(z_buffer) != 0) { throw Library.Failed("sr_3d_z_buffer_destroy"); }
		}

		/// <summary>See ZBuffer.Clear().</summary>
		public static void sr_3d_z_buffer_clear(sr_3d_z_buffer_t* z_buffer)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_z_buffer_t*, byte>)Library.Function(112))(z_buffer) != 0) { throw Library.Failed("sr_3d_z_buffer_clear"); }
		}

		/// <summary>See ZBuffer.Read().</summary>
		public static void sr_3d_z_buffer_read(sr_3d_z_buffer_t* z_buffer, int x, int y, int width, int height, ushort* depths)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_z_buffer_t*, int, int, int, int, ushort*, byte>)Library.Function(113))(z_buffer, x, y, width, height, depths) != 0) { throw Library.Failed("sr_3d_z_buffer_read"); }
		}

		/// <summary>See Mesh.ComputeExtents().</summary>
		public static void sr_3d_mesh_compute_extents(Mesh* mesh)
		{
			if (((delegate* unmanaged[Cdecl]<Mesh*, byte>)Library.Function(114))(mesh) != 0) { throw Library.Failed("sr_3d_mesh_compute_extents"); }
		}

		/// <summary>Gives a mesh that you define yourself an identity: a serial number that no other mesh has. A banded
		/// display does not draw a mesh again while it looks the same as in the last frame, and it compares the fields of
		/// Mesh rather than the arrays that they point to. Without a new identity, a mesh whose arrays have changed can
		/// therefore stay on the screen as it was.</summary>
		/// <remarks><para>Call this function after changing anything that the mesh points to, such as its positions,
		/// colours, strips or skin, and before drawing the mesh again. Also call it for a mesh whose arrays are in memory
		/// that held another mesh's. A change to the fields of Mesh itself, or to its materials, is noticed without a
		/// call. After drawing into a texture, its own version tells (Backbuffer.version).</para><para>Do not call this
		/// function every frame for a mesh that stays the same, because each call makes a banded display redraw the bands
		/// that show the mesh. A copy of the struct keeps the identity of the original. Builds with assertions check that
		/// a mesh with an unchanged identity has unchanged arrays.</para><para>Mesh.ComputeExtents() already calls this
		/// function, and meshes from Assets.Load() already have an identity. Constant meshes, such as exported ones in
		/// program memory, do not need one. Threads may call this function at the same time for different
		/// meshes.</para></remarks>
		/// <param name="mesh">The mesh.</param>
		public static void sr_3d_mesh_identify(Mesh* mesh)
		{
			if (((delegate* unmanaged[Cdecl]<Mesh*, byte>)Library.Function(115))(mesh) != 0) { throw Library.Failed("sr_3d_mesh_identify"); }
		}

		/// <summary>See Material.Blends().</summary>
		public static bool sr_3d_material_blends(Material* material)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, Material*, byte>)Library.Function(116))(&result, material) != 0) { throw Library.Failed("sr_3d_material_blends"); }
			return result != 0;
		}

		/// <summary>See AnimationClip.Pose().</summary>
		public static void sr_3d_animation_pose(AnimationClip* clip, Fixed time, Pose* pose)
		{
			if (((delegate* unmanaged[Cdecl]<AnimationClip*, int, Pose*, byte>)Library.Function(117))(clip, time.bits, pose) != 0) { throw Library.Failed("sr_3d_animation_pose"); }
		}

		/// <summary>See Mesh.SkinBoneTransform().</summary>
		public static void sr_3d_skin_bone_transform(Mesh* mesh, Pose* pose, uint bone, Transform* transform)
		{
			if (((delegate* unmanaged[Cdecl]<Mesh*, Pose*, uint, Transform*, byte>)Library.Function(118))(mesh, pose, bone, transform) != 0) { throw Library.Failed("sr_3d_skin_bone_transform"); }
		}

		/// <summary>See new Animator().</summary>
		public static void sr_3d_animator_init(Animator* animator, AnimationClip* clips, uint clips_count, uint clip)
		{
			if (((delegate* unmanaged[Cdecl]<Animator*, AnimationClip*, uint, uint, byte>)Library.Function(119))(animator, clips, clips_count, clip) != 0) { throw Library.Failed("sr_3d_animator_init"); }
		}

		/// <summary>See Animator.Play().</summary>
		public static void sr_3d_animator_play(Animator* animator, uint clip, Fixed blend_seconds, uint flags)
		{
			if (((delegate* unmanaged[Cdecl]<Animator*, uint, int, uint, byte>)Library.Function(120))(animator, clip, blend_seconds.bits, flags) != 0) { throw Library.Failed("sr_3d_animator_play"); }
		}

		/// <summary>See Animator.Advance().</summary>
		public static uint sr_3d_animator_advance(Animator* animator, Fixed seconds)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, Animator*, int, byte>)Library.Function(121))(&result, animator, seconds.bits) != 0) { throw Library.Failed("sr_3d_animator_advance"); }
			return result;
		}

		/// <summary>See Animator.Seek().</summary>
		public static void sr_3d_animator_seek(Animator* animator, Fixed time)
		{
			if (((delegate* unmanaged[Cdecl]<Animator*, int, byte>)Library.Function(122))(animator, time.bits) != 0) { throw Library.Failed("sr_3d_animator_seek"); }
		}

		/// <summary>See Animator.Pose().</summary>
		public static void sr_3d_animator_pose(Animator* animator, Pose* pose)
		{
			if (((delegate* unmanaged[Cdecl]<Animator*, Pose*, byte>)Library.Function(123))(animator, pose) != 0) { throw Library.Failed("sr_3d_animator_pose"); }
		}

		/// <summary>See Animator.Passed().</summary>
		public static bool sr_3d_animator_passed(Animator* animator, Fixed time)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, Animator*, int, byte>)Library.Function(124))(&result, animator, time.bits) != 0) { throw Library.Failed("sr_3d_animator_passed"); }
			return result != 0;
		}

		/// <summary>See Animator.Finished().</summary>
		public static bool sr_3d_animator_finished(Animator* animator)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, Animator*, byte>)Library.Function(125))(&result, animator) != 0) { throw Library.Failed("sr_3d_animator_finished"); }
			return result != 0;
		}

		/// <summary>See Backbuffer.Clear().</summary>
		public static void sr_3d_clear_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, sr_3d_clear_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, sr_3d_z_buffer_t*, sr_3d_clear_args_t*, byte>)Library.Function(126))(backbuffer, z_buffer, args) != 0) { throw Library.Failed("sr_3d_clear_with_args"); }
		}

		/// <summary>See Backbuffer.DrawMesh().</summary>
		public static void sr_3d_draw_mesh_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, Camera* camera, Lighting* lighting, Mesh* mesh, Pose* pose, sr_3d_draw_mesh_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, sr_3d_z_buffer_t*, Camera*, Lighting*, Mesh*, Pose*, sr_3d_draw_mesh_args_t*, byte>)Library.Function(127))(backbuffer, z_buffer, camera, lighting, mesh, pose, args) != 0) { throw Library.Failed("sr_3d_draw_mesh_with_args"); }
		}

		/// <summary>See Backbuffer.DrawSprites().</summary>
		public static void sr_3d_draw_sprites_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, Camera* camera, SpriteInstance* sprites, sr_3d_draw_sprites_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_backbuffer_t*, sr_3d_z_buffer_t*, Camera*, SpriteInstance*, sr_3d_draw_sprites_args_t*, byte>)Library.Function(128))(backbuffer, z_buffer, camera, sprites, args) != 0) { throw Library.Failed("sr_3d_draw_sprites_with_args"); }
		}

		/// <summary>See new Particles().</summary>
		public static sr_3d_particles_t* sr_3d_particles_create(ParticlesEmitter* emitter, uint capacity, uint seed)
		{
			sr_3d_particles_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_3d_particles_t**, ParticlesEmitter*, uint, uint, byte>)Library.Function(129))(&result, emitter, capacity, seed) != 0) { throw Library.Failed("sr_3d_particles_create"); }
			return result;
		}

		/// <summary>See Particles.Dispose().</summary>
		public static void sr_3d_particles_destroy(sr_3d_particles_t* particles)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_particles_t*, byte>)Library.Function(130))(particles) != 0) { throw Library.Failed("sr_3d_particles_destroy"); }
		}

		/// <summary>See Particles.Advance().</summary>
		public static void sr_3d_particles_advance(sr_3d_particles_t* particles, Fixed seconds)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_particles_t*, int, byte>)Library.Function(131))(particles, seconds.bits) != 0) { throw Library.Failed("sr_3d_particles_advance"); }
		}

		/// <summary>See Particles.Burst().</summary>
		public static void sr_3d_particles_burst(sr_3d_particles_t* particles, uint count)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_particles_t*, uint, byte>)Library.Function(132))(particles, count) != 0) { throw Library.Failed("sr_3d_particles_burst"); }
		}

		/// <summary>See new TriangleList().</summary>
		public static sr_3d_triangle_list_t* sr_3d_triangle_list_create(ushort bands)
		{
			sr_3d_triangle_list_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t**, ushort, byte>)Library.Function(133))(&result, bands) != 0) { throw Library.Failed("sr_3d_triangle_list_create"); }
			return result;
		}

		/// <summary>See TriangleList.Dispose().</summary>
		public static void sr_3d_triangle_list_destroy(sr_3d_triangle_list_t* list)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t*, byte>)Library.Function(134))(list) != 0) { throw Library.Failed("sr_3d_triangle_list_destroy"); }
		}

		/// <summary>See TriangleList.Clear().</summary>
		public static void sr_3d_triangle_list_clear(sr_3d_triangle_list_t* list)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t*, byte>)Library.Function(135))(list) != 0) { throw Library.Failed("sr_3d_triangle_list_clear"); }
		}

		/// <summary>See TriangleList.PrepareMesh().</summary>
		public static void sr_3d_prepare_mesh(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, Camera* camera, Lighting* lighting, Mesh* mesh, Pose* pose, Transform* model)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t*, sr_backbuffer_t*, sr_3d_z_buffer_t*, Camera*, Lighting*, Mesh*, Pose*, Transform*, byte>)Library.Function(136))(list, backbuffer, z_buffer, camera, lighting, mesh, pose, model) != 0) { throw Library.Failed("sr_3d_prepare_mesh"); }
		}

		/// <summary>See TriangleList.PrepareMeshes().</summary>
		public static void sr_3d_prepare_meshes_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, Camera* camera, Lighting* lighting, MeshInstance* instances, sr_3d_prepare_meshes_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t*, sr_backbuffer_t*, sr_3d_z_buffer_t*, Camera*, Lighting*, MeshInstance*, sr_3d_prepare_meshes_args_t*, byte>)Library.Function(137))(list, backbuffer, z_buffer, camera, lighting, instances, args) != 0) { throw Library.Failed("sr_3d_prepare_meshes_with_args"); }
		}

		/// <summary>See TriangleList.PrepareSprites().</summary>
		public static void sr_3d_prepare_sprites_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, Camera* camera, SpriteInstance* sprites, sr_3d_prepare_sprites_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t*, sr_backbuffer_t*, sr_3d_z_buffer_t*, Camera*, SpriteInstance*, sr_3d_prepare_sprites_args_t*, byte>)Library.Function(138))(list, backbuffer, z_buffer, camera, sprites, args) != 0) { throw Library.Failed("sr_3d_prepare_sprites_with_args"); }
		}

		/// <summary>See TriangleList.Draw().</summary>
		public static void sr_3d_draw_triangle_list_with_args(sr_3d_triangle_list_t* list, sr_3d_draw_triangle_list_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_triangle_list_t*, sr_3d_draw_triangle_list_args_t*, byte>)Library.Function(139))(list, args) != 0) { throw Library.Failed("sr_3d_draw_triangle_list_with_args"); }
		}

		/// <summary>See Camera.Ray().</summary>
		public static void sr_3d_camera_ray(Ray* ray, Camera* camera, Fixed x, Fixed y)
		{
			if (((delegate* unmanaged[Cdecl]<Ray*, Camera*, int, int, byte>)Library.Function(140))(ray, camera, x.bits, y.bits) != 0) { throw Library.Failed("sr_3d_camera_ray"); }
		}

		/// <summary>See Ray.PickMesh().</summary>
		public static bool sr_3d_pick_mesh(Ray* ray, Mesh* mesh, Pose* pose, Transform* model, Hit* hit)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, Ray*, Mesh*, Pose*, Transform*, Hit*, byte>)Library.Function(141))(&result, ray, mesh, pose, model, hit) != 0) { throw Library.Failed("sr_3d_pick_mesh"); }
			return result != 0;
		}

		/// <summary>See Ray.PickSprite().</summary>
		public static bool sr_3d_pick_sprite(Ray* ray, Camera* camera, SpriteInstance* sprite, Hit* hit)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, Ray*, Camera*, SpriteInstance*, Hit*, byte>)Library.Function(142))(&result, ray, camera, sprite, hit) != 0) { throw Library.Failed("sr_3d_pick_sprite"); }
			return result != 0;
		}

		/// <summary>See Hit.Texcoords().</summary>
		public static void sr_3d_hit_texcoords(Mesh* mesh, Hit* hit, Material* material, Fixed* uv)
		{
			if (((delegate* unmanaged[Cdecl]<Mesh*, Hit*, Material*, Fixed*, byte>)Library.Function(143))(mesh, hit, material, uv) != 0) { throw Library.Failed("sr_3d_hit_texcoords"); }
		}

		/// <summary>See new World().</summary>
		public static sr_3d_world_t* sr_3d_world_create(Scene* scene)
		{
			sr_3d_world_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t**, Scene*, byte>)Library.Function(144))(&result, scene) != 0) { throw Library.Failed("sr_3d_world_create"); }
			return result;
		}

		/// <summary>See World.Dispose().</summary>
		public static void sr_3d_world_destroy(sr_3d_world_t* world)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, byte>)Library.Function(145))(world) != 0) { throw Library.Failed("sr_3d_world_destroy"); }
		}

		/// <summary>See Node().</summary>
		public static sr_3d_world_node_t* sr_3d_world_node(sr_3d_world_t* world, uint node)
		{
			sr_3d_world_node_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_node_t**, sr_3d_world_t*, uint, byte>)Library.Function(146))(&result, world, node) != 0) { throw Library.Failed("sr_3d_world_node"); }
			return result;
		}

		/// <summary>See World.Instantiate().</summary>
		public static uint sr_3d_world_instantiate(sr_3d_world_t* world, Prefab* prefab, uint parent)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_3d_world_t*, Prefab*, uint, byte>)Library.Function(147))(&result, world, prefab, parent) != 0) { throw Library.Failed("sr_3d_world_instantiate"); }
			return result;
		}

		/// <summary>See World.AddMesh().</summary>
		public static uint sr_3d_world_node_add(sr_3d_world_t* world, uint kind, void* @object, uint parent)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_3d_world_t*, uint, void*, uint, byte>)Library.Function(148))(&result, world, kind, @object, parent) != 0) { throw Library.Failed("sr_3d_world_node_add"); }
			return result;
		}

		/// <summary>See Node.Remove().</summary>
		public static void sr_3d_world_node_remove(sr_3d_world_t* world, uint node)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, byte>)Library.Function(149))(world, node) != 0) { throw Library.Failed("sr_3d_world_node_remove"); }
		}

		/// <summary>See Node.Reparent().</summary>
		public static void sr_3d_world_node_reparent_with_args(sr_3d_world_t* world, uint node, sr_3d_world_node_reparent_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, sr_3d_world_node_reparent_args_t*, byte>)Library.Function(150))(world, node, args) != 0) { throw Library.Failed("sr_3d_world_node_reparent_with_args"); }
		}

		/// <summary>See Node.ReparentToBone().</summary>
		public static void sr_3d_world_node_reparent_to_bone_with_args(sr_3d_world_t* world, uint node, uint parent, sr_3d_world_node_reparent_to_bone_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, uint, sr_3d_world_node_reparent_to_bone_args_t*, byte>)Library.Function(151))(world, node, parent, args) != 0) { throw Library.Failed("sr_3d_world_node_reparent_to_bone_with_args"); }
		}

		/// <summary>See Prefab.FindNode().</summary>
		public static uint sr_3d_prefab_node_find(Prefab* prefab, uint id)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, Prefab*, uint, byte>)Library.Function(152))(&result, prefab, id) != 0) { throw Library.Failed("sr_3d_prefab_node_find"); }
			return result;
		}

		/// <summary>See Node.NodeAt().</summary>
		public static uint sr_3d_world_instance_node(sr_3d_world_t* world, uint instance, uint index)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_3d_world_t*, uint, uint, byte>)Library.Function(153))(&result, world, instance, index) != 0) { throw Library.Failed("sr_3d_world_instance_node"); }
			return result;
		}

		/// <summary>See Node.Find().</summary>
		public static uint sr_3d_world_node_find(sr_3d_world_t* world, uint instance, uint id)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_3d_world_t*, uint, uint, byte>)Library.Function(154))(&result, world, instance, id) != 0) { throw Library.Failed("sr_3d_world_node_find"); }
			return result;
		}

		/// <summary>See Node.Next().</summary>
		public static uint sr_3d_world_node_next(sr_3d_world_t* world, uint within, uint node, bool skip_children)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_3d_world_t*, uint, uint, byte, byte>)Library.Function(155))(&result, world, within, node, (byte)(skip_children ? 1 : 0)) != 0) { throw Library.Failed("sr_3d_world_node_next"); }
			return result;
		}

		/// <summary>See Node.Transform().</summary>
		public static void sr_3d_world_node_transform(sr_3d_world_t* world, uint node, Transform* transform)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, Transform*, byte>)Library.Function(156))(world, node, transform) != 0) { throw Library.Failed("sr_3d_world_node_transform"); }
		}

		/// <summary>See World.Advance().</summary>
		public static void sr_3d_world_advance(sr_3d_world_t* world, Fixed seconds)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, int, byte>)Library.Function(157))(world, seconds.bits) != 0) { throw Library.Failed("sr_3d_world_advance"); }
		}

		/// <summary>See Node.Play().</summary>
		public static void sr_3d_world_node_play(sr_3d_world_t* world, uint node, uint clip, Fixed blend_seconds, uint flags)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, uint, int, uint, byte>)Library.Function(158))(world, node, clip, blend_seconds.bits, flags) != 0) { throw Library.Failed("sr_3d_world_node_play"); }
		}

		/// <summary>See Node.Animator().</summary>
		public static Animator* sr_3d_world_node_animator(sr_3d_world_t* world, uint node)
		{
			Animator* result;
			if (((delegate* unmanaged[Cdecl]<Animator**, sr_3d_world_t*, uint, byte>)Library.Function(159))(&result, world, node) != 0) { throw Library.Failed("sr_3d_world_node_animator"); }
			return result;
		}

		/// <summary>See Node.UnshareMaterial().</summary>
		public static Material* sr_3d_world_node_unshare_material(sr_3d_world_t* world, uint node, uint submesh)
		{
			Material* result;
			if (((delegate* unmanaged[Cdecl]<Material**, sr_3d_world_t*, uint, uint, byte>)Library.Function(160))(&result, world, node, submesh) != 0) { throw Library.Failed("sr_3d_world_node_unshare_material"); }
			return result;
		}

		/// <summary>See Node.Material().</summary>
		public static Material* sr_3d_world_node_material(sr_3d_world_t* world, uint node, uint submesh)
		{
			Material* result;
			if (((delegate* unmanaged[Cdecl]<Material**, sr_3d_world_t*, uint, uint, byte>)Library.Function(161))(&result, world, node, submesh) != 0) { throw Library.Failed("sr_3d_world_node_material"); }
			return result;
		}

		/// <summary>See Node.UnshareLight().</summary>
		public static NodeLight* sr_3d_world_node_unshare_light(sr_3d_world_t* world, uint node)
		{
			NodeLight* result;
			if (((delegate* unmanaged[Cdecl]<NodeLight**, sr_3d_world_t*, uint, byte>)Library.Function(162))(&result, world, node) != 0) { throw Library.Failed("sr_3d_world_node_unshare_light"); }
			return result;
		}

		/// <summary>See Node.UnshareCamera().</summary>
		public static NodeCamera* sr_3d_world_node_unshare_camera(sr_3d_world_t* world, uint node)
		{
			NodeCamera* result;
			if (((delegate* unmanaged[Cdecl]<NodeCamera**, sr_3d_world_t*, uint, byte>)Library.Function(163))(&result, world, node) != 0) { throw Library.Failed("sr_3d_world_node_unshare_camera"); }
			return result;
		}

		/// <summary>See Node.Particles().</summary>
		public static sr_3d_particles_t* sr_3d_world_node_particles(sr_3d_world_t* world, uint node)
		{
			sr_3d_particles_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_3d_particles_t**, sr_3d_world_t*, uint, byte>)Library.Function(164))(&result, world, node) != 0) { throw Library.Failed("sr_3d_world_node_particles"); }
			return result;
		}

		/// <summary>See Node.Burst().</summary>
		public static void sr_3d_world_node_burst(sr_3d_world_t* world, uint node, uint count)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, uint, byte>)Library.Function(165))(world, node, count) != 0) { throw Library.Failed("sr_3d_world_node_burst"); }
		}

		/// <summary>See World.Draw().</summary>
		public static void sr_3d_world_draw_with_args(sr_3d_world_t* world, sr_backbuffer_t* backbuffer, sr_3d_world_draw_args_t* args)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, sr_backbuffer_t*, sr_3d_world_draw_args_t*, byte>)Library.Function(166))(world, backbuffer, args) != 0) { throw Library.Failed("sr_3d_world_draw_with_args"); }
		}

		/// <summary>See World.Lighting().</summary>
		public static void sr_3d_world_lighting(sr_3d_world_t* world, Fixed* center, Fixed radius, uint scope, Lighting* lighting)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, Fixed*, int, uint, Lighting*, byte>)Library.Function(167))(world, center, radius.bits, scope, lighting) != 0) { throw Library.Failed("sr_3d_world_lighting"); }
		}

		/// <summary>See Node.SpriteInstance().</summary>
		public static void sr_3d_world_node_sprite_instance(sr_3d_world_t* world, uint node, SpriteInstance* instance)
		{
			if (((delegate* unmanaged[Cdecl]<sr_3d_world_t*, uint, SpriteInstance*, byte>)Library.Function(168))(world, node, instance) != 0) { throw Library.Failed("sr_3d_world_node_sprite_instance"); }
		}

		/// <summary>See World.Pick().</summary>
		public static uint sr_3d_world_pick(sr_3d_world_t* world, uint scope, Fixed x, Fixed y, Hit* hit)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_3d_world_t*, uint, int, int, Hit*, byte>)Library.Function(169))(&result, world, scope, x.bits, y.bits, hit) != 0) { throw Library.Failed("sr_3d_world_pick"); }
			return result;
		}

		/// <summary>See Assets.Load().</summary>
		public static sr_assets_t* sr_assets_load_with_args(void* data, uint size, sr_assets_load_args_t* args)
		{
			sr_assets_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_assets_t**, void*, uint, sr_assets_load_args_t*, byte>)Library.Function(170))(&result, data, size, args) != 0) { throw Library.Failed("sr_assets_load_with_args"); }
			return result;
		}

		/// <summary>Writes an error as one line of text, with no newline, for a log or a tool's output. The text names
		/// the asset by its index and its name, or by its id if the pack doesn't store the name.</summary>
		/// <param name="error">The error, from Assets.Load(). The pack's bytes must still be valid.</param>
		/// <param name="text">Receives the text, null-terminated and cut to fit.</param>
		/// <param name="size">The size of text in bytes, at least 1.</param>
		public static void sr_assets_error_text(sr_assets_error_t* error, byte* text, nuint size)
		{
			if (((delegate* unmanaged[Cdecl]<sr_assets_error_t*, byte*, nuint, byte>)Library.Function(171))(error, text, size) != 0) { throw Library.Failed("sr_assets_error_text"); }
		}

		/// <summary>See Assets.Dispose().</summary>
		public static void sr_assets_unload(sr_assets_t* assets)
		{
			if (((delegate* unmanaged[Cdecl]<sr_assets_t*, byte>)Library.Function(172))(assets) != 0) { throw Library.Failed("sr_assets_unload"); }
		}

		/// <summary>See Assets.Get().</summary>
		public static void* sr_assets_get(sr_assets_t* assets, AssetType type, uint id)
		{
			void* result;
			if (((delegate* unmanaged[Cdecl]<void**, sr_assets_t*, uint, uint, byte>)Library.Function(173))(&result, assets, (uint)type, id) != 0) { throw Library.Failed("sr_assets_get"); }
			return result;
		}

		/// <summary>See Assets.Count().</summary>
		public static uint sr_assets_count(sr_assets_t* assets, AssetType type)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, sr_assets_t*, uint, byte>)Library.Function(174))(&result, assets, (uint)type) != 0) { throw Library.Failed("sr_assets_count"); }
			return result;
		}

		/// <summary>See Assets.At().</summary>
		public static void* sr_assets_at(sr_assets_t* assets, AssetType type, uint index, uint* id)
		{
			void* result;
			if (((delegate* unmanaged[Cdecl]<void**, sr_assets_t*, uint, uint, uint*, byte>)Library.Function(175))(&result, assets, (uint)type, index, id) != 0) { throw Library.Failed("sr_assets_at"); }
			return result;
		}

		/// <summary>See Assets.Hash().</summary>
		public static uint sr_assets_hash(byte* name)
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, byte*, byte>)Library.Function(176))(&result, name) != 0) { throw Library.Failed("sr_assets_hash"); }
			return result;
		}

		/// <summary>See Assets.Name().</summary>
		public static byte* sr_assets_name(sr_assets_t* assets, uint id)
		{
			byte* result;
			if (((delegate* unmanaged[Cdecl]<byte**, sr_assets_t*, uint, byte>)Library.Function(177))(&result, assets, id) != 0) { throw Library.Failed("sr_assets_name"); }
			return result;
		}

		/// <summary>Writes a pack from the supplied assets and the assets they reference. For example, a mesh includes
		/// its submeshes, materials, textures, skin and clips; a sprite includes its sheet and image; a font includes its
		/// glyphs and image; a prefab includes its animations and the objects held by its nodes; and a scene includes its
		/// environment and background image. Referenced assets that have no entry of their own are included without a
		/// name and can be reached through the assets that reference them. A clip entry can name one of a written mesh's
		/// clips or a standalone clip. Pixmaps are converted to SR_PIXEL_RGB565_SWAPPED. Alpha pixmaps are converted too,
		/// with their alpha preserved. Mipmaps are written with their image. In an SR_PIXEL_XRGB8888 build, each colour
		/// channel loses its low bits.</summary>
		/// <remarks><para>Prefabs and scenes are written as they are and checked as the pack loads. One that breaks what
		/// sr_3d_scene.h asks makes a pack that Assets.Load() refuses.</para></remarks>
		/// <param name="entries">The assets, each of its type and name once. Layers are from -63 to 63.</param>
		/// <param name="count">How many there are.</param>
		/// <param name="pack">The pack, which the caller frees through the allocator; null on failure.</param>
		/// <param name="size">Its size in bytes; 0 on failure.</param>
		/// <returns>False if two entries of a type have the same id, or memory runs out.</returns>
		public static bool sr_assets_write(sr_assets_entry_t* entries, uint count, void** pack, uint* size)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_assets_entry_t*, uint, void**, uint*, byte>)Library.Function(178))(&result, entries, count, pack, size) != 0) { throw Library.Failed("sr_assets_write"); }
			return result != 0;
		}

		/// <summary>Writes a pack as Native.sr_assets_write_with_args() does, with the options in args. A name that
		/// appears more than once, for example in entries of different types or in extra_names as well, is stored
		/// once.</summary>
		/// <param name="entries">The assets, as for Native.sr_assets_write_with_args().</param>
		/// <param name="count">The number of entries.</param>
		/// <param name="pack">Receives the pack, which the caller frees through the allocator, or null on
		/// failure.</param>
		/// <param name="size">Receives the pack's size in bytes, or 0 on failure.</param>
		/// <param name="args">The options.</param>
		/// <returns>False if Native.sr_assets_write_with_args() would fail, or if two different names have the same
		/// hash.</returns>
		public static bool sr_assets_write_with_args(sr_assets_entry_t* entries, uint count, void** pack, uint* size, sr_assets_write_args_t* args)
		{
			byte result;
			if (((delegate* unmanaged[Cdecl]<byte*, sr_assets_entry_t*, uint, void**, uint*, sr_assets_write_args_t*, byte>)Library.Function(179))(&result, entries, count, pack, size, args) != 0) { throw Library.Failed("sr_assets_write_with_args"); }
			return result != 0;
		}

		/// <summary>Returns what the last assert that failed on this thread was, as one line of text.</summary>
		internal static byte* sr_unity_error()
		{
			byte* result;
			if (((delegate* unmanaged[Cdecl]<byte**, byte>)Library.Function(180))(&result) != 0) { throw Library.Failed("sr_unity_error"); }
			return result;
		}

		/// <summary>Creates the display that an SR.Display is in C, whose backbuffer holds the whole frame. 3D drawn into
		/// it is queued, then drawn on Native.sr_unity_threads() threads. Native.sr_display_destroy() destroys
		/// it.</summary>
		/// <param name="width">The width in pixels.</param>
		/// <param name="height">The height in pixels.</param>
		/// <returns>The display, or null if there was no memory for it.</returns>
		internal static sr_display_t* sr_unity_display_create(ushort width, ushort height)
		{
			sr_display_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_display_t**, ushort, ushort, byte>)Library.Function(181))(&result, width, height) != 0) { throw Library.Failed("sr_unity_display_create"); }
			return result;
		}

		/// <summary>Draws what is queued in a display that Native.sr_unity_display_create() created, then copies its
		/// pixels as a BGRA32 texture of Unity's holds them: the bottom row first, and opaque.</summary>
		/// <param name="display">The display.</param>
		/// <param name="pixels">The texture's memory, width * height pixels.</param>
		internal static void sr_unity_display_present(sr_display_t* display, uint* pixels)
		{
			if (((delegate* unmanaged[Cdecl]<sr_display_t*, uint*, byte>)Library.Function(182))(display, pixels) != 0) { throw Library.Failed("sr_unity_display_present"); }
		}

		/// <summary>Draws the 3D that is queued in a display's backbuffer, if any is. Call it before destroying or
		/// changing what that may use, and before reading its pixels or depths. A banded display's stays queued, as it
		/// can only be drawn as the frame is presented.</summary>
		internal static void sr_unity_draw_queued()
		{
			if (((delegate* unmanaged[Cdecl]<byte>)Library.Function(183))() != 0) { throw Library.Failed("sr_unity_draw_queued"); }
		}

		/// <summary>Returns how many threads 3D is drawn on, the calling one included: as many as there are processors,
		/// until Native.sr_unity_set_threads(). On the Web it is always 1.</summary>
		internal static uint sr_unity_threads()
		{
			uint result;
			if (((delegate* unmanaged[Cdecl]<uint*, byte>)Library.Function(184))(&result) != 0) { throw Library.Failed("sr_unity_threads"); }
			return result;
		}

		/// <summary>Sets how many threads 3D is drawn on, except on the Web, where it does nothing. A display's work is
		/// split to suit them from its next frame on.</summary>
		/// <param name="count">How many, the calling one included: 1 to Native.SR_UNITY_THREADS_MAX.</param>
		internal static void sr_unity_set_threads(uint count)
		{
			if (((delegate* unmanaged[Cdecl]<uint, byte>)Library.Function(185))(count) != 0) { throw Library.Failed("sr_unity_set_threads"); }
		}

		/// <summary>Loads an asset pack from a copy of its bytes, which it keeps with it.</summary>
		/// <param name="pack">The pack's bytes.</param>
		/// <param name="size">How many there are.</param>
		/// <param name="error">Receives why the pack was refused, as one line of text.</param>
		/// <param name="error_size">The size of error in bytes.</param>
		/// <returns>The pack, or null if it was refused.</returns>
		internal static sr_assets_t* sr_unity_assets_load(void* pack, uint size, byte* error, uint error_size)
		{
			sr_assets_t* result;
			if (((delegate* unmanaged[Cdecl]<sr_assets_t**, void*, uint, byte*, uint, byte>)Library.Function(186))(&result, pack, size, error, error_size) != 0) { throw Library.Failed("sr_unity_assets_load"); }
			return result;
		}

		/// <summary>Unloads a pack that Native.sr_unity_assets_load() loaded, and frees its bytes.</summary>
		/// <param name="assets">The pack.</param>
		internal static void sr_unity_assets_unload(sr_assets_t* assets)
		{
			if (((delegate* unmanaged[Cdecl]<sr_assets_t*, byte>)Library.Function(187))(assets) != 0) { throw Library.Failed("sr_unity_assets_unload"); }
		}

		/// <summary>Returns a small font that is always there: Minogram, 6 by 10 pixels.</summary>
		internal static Font* sr_unity_font()
		{
			Font* result;
			if (((delegate* unmanaged[Cdecl]<Font**, byte>)Library.Function(188))(&result) != 0) { throw Library.Failed("sr_unity_font"); }
			return result;
		}

		/// <summary>Frees a block that the library allocated for its caller, as Native.sr_assets_write_with_args()'s
		/// pack.</summary>
		/// <param name="block">The block, or null to do nothing.</param>
		public static void sr_unity_free(void* block)
		{
			if (((delegate* unmanaged[Cdecl]<void*, byte>)Library.Function(189))(block) != 0) { throw Library.Failed("sr_unity_free"); }
		}

		/// <summary>Stops the library's threads and frees all that it has allocated, whoever holds it. Nothing of the
		/// library can be used after it: it is for closing the library.</summary>
		internal static void sr_unity_free_all()
		{
			if (((delegate* unmanaged[Cdecl]<byte>)Library.Function(190))() != 0) { throw Library.Failed("sr_unity_free_all"); }
		}
	}
}
