// Made by unity_exporter/native/make_bindings.py from the library's headers: don't edit it.
using System;
using System.Runtime.InteropServices;

namespace SR
{
	/// <summary>Flags that C names SR_CLIP_CHECKED_LEFT to SR_DRAW_BILINEAR.</summary>
	[Flags]
	public enum Draw : ushort
	{
		None = 0,
		/// <summary>Clip mask bit: the shape is known to be inside the scissor's left edge.</summary>
		CheckedLeft = 1,
		/// <summary>Clip mask bit: the shape is known to be inside the scissor's top edge.</summary>
		CheckedTop = 2,
		/// <summary>Clip mask bit: the shape is known to be inside the scissor's right edge.</summary>
		CheckedRight = 4,
		/// <summary>Clip mask bit: the shape is known to be inside the scissor's bottom edge.</summary>
		CheckedBottom = 8,
		/// <summary>Clip mask: the shape is known to be inside the scissor, so the draw call doesn't clip it.</summary>
		CheckedAll = 0xf,
		/// <summary>Draw flag, combined with the clip mask: antialias the shape's edges. Each pixel an edge crosses is
		/// blended with the colour by how much of it the shape covers, in 32 steps. Shapes without slanted or curved
		/// edges look the same with it. Backbuffer.DrawLine(), the outlines built from lines (Backbuffer.DrawTriangle(),
		/// Backbuffer.DrawPolyline(), Backbuffer.DrawPolygon(), Backbuffer.DrawCurve()), Backbuffer.FillTriangle(),
		/// Backbuffer.FillPolygon(), the circles, the rounded rects and the arcs take it; other draw calls ignore it.
		/// Built only with SR_ANTIALIAS, and ignored without.</summary>
		/// <remarks><para>The argument's bits: the low byte is the clip mask's, whose values sr_3d.h's clip codes share
		/// and extend (its near plane is 0x10); 0x0100 to 0x0800 are draw flags; the top four bits are the library's own,
		/// never passed in.</para></remarks>
		Antialias = 0x800,
		/// <summary>Draw flag, combined with the clip mask: sample a scaled pixmap bilinearly. Each pixel blends the four
		/// pixels of the image nearest it, so a magnified image is smooth rather than blocky. The blend weighs in 32nds
		/// of a pixel on 565 and in 256ths on XRGB8888: magnified more than about 16 times, a 565 image shows faint steps
		/// within each of its pixels. Shrunk to less than half its size, an image still skips pixels. Only
		/// Backbuffer.DrawImage() and Backbuffer.DrawSprite() take it, for a pixmap drawn at another size; they ignore it
		/// for a bitmap and at the image's own size, and other draw calls ignore it.</summary>
		Bilinear = 0x400,
	}

	/// <summary>Flags that C names SR_SPRITE_FLIP_X and SR_SPRITE_FLIP_Y.</summary>
	[Flags]
	public enum Flip : byte
	{
		None = 0,
		/// <summary>Mirrors a sprite left to right.</summary>
		X = 1,
		/// <summary>Mirrors a sprite top to bottom.</summary>
		Y = 2,
	}

	/// <summary>Flags that C names SR_3D_DEPTH_TEST_OFF to SR_3D_BLEND_ADD.</summary>
	[Flags]
	public enum Compositing : byte
	{
		None = 0,
		/// <summary>Material.compositing flag: draw the material's pixels without depth testing them, as M3G's
		/// CompositingMode.setDepthTestEnable(false). With depth writes still on, each pixel drawn sets the z-buffer,
		/// whatever it held.</summary>
		DepthTestOff = 1,
		/// <summary>Material.compositing flag: do not write to the z-buffer, as in M3G's
		/// CompositingMode.setDepthWriteEnable(false). With both depth flags set, the material neither reads nor writes
		/// the z-buffer. With only this flag set, depth is tested; pixels pass without reading the buffer where it has
		/// not been written since the last clear. For example, draw depth-writing objects first, then draw a background
		/// such as a floor with this flag. The background then needs a depth read only where an object is in front of
		/// it.</summary>
		DepthWriteOff = 2,
		/// <summary>Material.compositing flag: leave the backbuffer unchanged, as in M3G's
		/// CompositingMode.setColorWriteEnable(false), and only test and write depth. Lighting, texturing, shading and
		/// perspective correction are skipped; the mesh needs no normals, and this is the cheapest way to draw it.
		/// Culling and the depth flags still apply. Draw this material first for a depth pre-pass, so each pixel shaded
		/// afterwards is shaded only once. Draw it alone to make an invisible occluder that hides objects behind it. If
		/// Compositing.DepthWriteOff is also set, or no z-buffer is provided, it draws nothing.</summary>
		ColorWriteOff = 4,
		/// <summary>Material.compositing and Sprite.compositing flag: add the colour to what is behind it, as in M3G's
		/// CompositingMode.ALPHA_ADD. Use it for glows, sparks and fire. A material's colour is first scaled by 1 -
		/// transparency and by the mesh's fade. Alpha-pixmap colours are already premultiplied by alpha, so their soft
		/// edges blend into the background; texels with alpha 0 are cut out like keyed pixels. Fog fades additive colour
		/// towards black. This mode is usually combined with Compositing.DepthWriteOff, so later objects can show
		/// through.</summary>
		BlendAdd = 8,
	}

	/// <summary>Values that C names SR_3D_TEXTURE_MODULATE and SR_3D_TEXTURE_REPLACE.</summary>
	public enum TextureBlend : byte
	{
		/// <summary>The lit colour times the texel, the default (M3G's Texture2D.FUNC_MODULATE).</summary>
		Modulate = 0,
		/// <summary>The texel as it is (M3G's Texture2D.FUNC_REPLACE), without lighting or vertex colours. Only depth and
		/// the texture coordinate are interpolated, so it is the cheapest textured material. Bake any lighting into the
		/// texture.</summary>
		Replace = 1,
	}

	/// <summary>Flags that C names SR_3D_TEXTURE_REPEAT_U and SR_3D_TEXTURE_REPEAT_V.</summary>
	[Flags]
	public enum TextureWrap : byte
	{
		None = 0,
		/// <summary>Material.textureWrap flag: repeat the texture along u (M3G's Texture2D.WRAP_REPEAT), so that u and u
		/// + 1 sample the same texel. The texture's width must be a power of two. Without it, u is clamped to the
		/// texture's edges (WRAP_CLAMP).</summary>
		RepeatU = 1,
		/// <summary>Material.textureWrap flag: repeat the texture along v, as TextureWrap.RepeatU does along u. The
		/// texture's height must be a power of two.</summary>
		RepeatV = 2,
	}

	/// <summary>Values that C names SR_3D_SHADE_SMOOTH and SR_3D_SHADE_FLAT.</summary>
	public enum Shading : byte
	{
		/// <summary>Light each vertex and interpolate the colours across the triangle (Gouraud shading); this is the
		/// default (M3G's PolygonMode.SHADE_SMOOTH). In a triangle list, a triangle with the same colour at all three
		/// vertices can use flat shading, which is cheaper, when its material is untextured or uses
		/// TextureBlend.Modulate, has no specular term and uses affine interpolation. This makes unlit meshes with
		/// single-colour faces cheaper to draw.</summary>
		Smooth = 0,
		/// <summary>Light each triangle once and draw it in one colour (M3G's PolygonMode.SHADE_FLAT). The face normal is
		/// used, along with the triangle's colour or, if there is none, the colour of the strip's last vertex. Mesh
		/// vertex normals are ignored. M3G and OpenGL instead light that last vertex using its normal; the results match
		/// when the mesh has one normal per face. To use flat lighting with interpolated vertex colours, provide one
		/// normal per face and select smooth shading. Flat shading interpolates only depth and, for textured materials,
		/// texture coordinates, so it costs less than smooth shading.</summary>
		Flat = 1,
	}

	/// <summary>Values that C names SR_3D_CULL_BACK to SR_3D_CULL_NONE.</summary>
	public enum Culling : byte
	{
		/// <summary>Draw front faces only, the default (M3G's PolygonMode.CULL_BACK). A front face is counter-clockwise
		/// as the camera sees it (see Submesh), or clockwise under a mirrored model transform.</summary>
		Back = 0,
		/// <summary>Draw back faces only (M3G's PolygonMode.CULL_FRONT), for example the inside faces of a box used as a
		/// room. A back face is lit from its own side, as if its normals were reversed.</summary>
		Front = 1,
		/// <summary>Draw both sides (M3G's PolygonMode.CULL_NONE), for surfaces with no inside, such as leaves. Each side
		/// is lit from its own side, as M3G's two-sided lighting does: a back face as if its normals were
		/// reversed.</summary>
		None = 2,
	}

	/// <summary>Values that C names SR_3D_PERSPECTIVE_CORRECT and SR_3D_PERSPECTIVE_AFFINE.</summary>
	public enum Perspective : byte
	{
		/// <summary>Interpolate texture coordinates and colours with perspective correction. This is the default (M3G's
		/// PolygonMode.setPerspectiveCorrectionEnable(true)) and costs at least one division per SR_3D_PERSPECTIVE_STEP
		/// pixels along a span. Materials without textures always use Perspective.Affine, regardless of this setting,
		/// because colour interpolation alone is nearly affine. Orthographic projections also always use affine
		/// interpolation, which is exact for them. If SR_3D_PERSPECTIVE_CORRECTION is 0, all materials use affine
		/// interpolation.</summary>
		Correct = 0,
		/// <summary>Interpolate colours and texture coordinates linearly across the screen, without divisions. This is
		/// the cheapest option, but textures distort where depth changes greatly across a triangle, such as on large
		/// triangles near the camera. Use it for materials whose triangles are small or far away.</summary>
		Affine = 1,
	}

	/// <summary>Values that C names SR_3D_LIGHT_DIRECTIONAL to SR_3D_LIGHT_SPOT.</summary>
	public enum LightType : byte
	{
		/// <summary>A directional light, which shines down its -z axis from far away, as the sun does.</summary>
		Directional = 0,
		/// <summary>An omni light, which shines every way from its position, as a bulb does.</summary>
		Omni = 1,
		/// <summary>A spot light, which shines a cone from its position down its -z axis, as a torch does.</summary>
		Spot = 2,
	}

	/// <summary>Values that C names SR_3D_PROJECTION_PERSPECTIVE and SR_3D_PROJECTION_ORTHOGRAPHIC.</summary>
	public enum ProjectionType : uint
	{
		/// <summary>A perspective projection, set up by Projection.Perspective(). The default, so a zeroed projection is
		/// one.</summary>
		Perspective = 0,
		/// <summary>An orthographic projection, set up by Projection.Orthographic().</summary>
		Orthographic = 1,
	}

	/// <summary>Values that C names SR_3D_SPRITE_CENTER and SR_3D_SPRITE_BOTTOM.</summary>
	public enum Anchor : byte
	{
		/// <summary>The sprite's centre is at its position, as M3G's.</summary>
		Center = 0,
		/// <summary>The middle of its bottom edge is at its position, for trees, characters and signs that stand on the
		/// ground.</summary>
		Bottom = 1,
	}

	/// <summary>Flags that C names SR_3D_PARTICLES_FLIP.</summary>
	[Flags]
	public enum ParticlesFlags : byte
	{
		None = 0,
		/// <summary>ParticlesEmitter.flags flag: mirror each particle at random when it is born, left to right, top to
		/// bottom, both or neither. Particles that share an image then look less alike.</summary>
		Flip = 1,
	}

	/// <summary>Flags that C names SR_3D_PLAY_FROM_START to SR_3D_PLAY_ONCE.</summary>
	[Flags]
	public enum Play : byte
	{
		/// <summary>Animator.Play(): start at the clip's first frame, or at its end when the animator's speed is
		/// negative. This is the default (0).</summary>
		FromStart = 0,
		/// <summary>Animator.Play(): start the clip at the corresponding point in the previous clip's cycle. This suits
		/// clips with similar motion, such as walking and running, so the feet carry on from where they were. It sets
		/// only where the clip starts: from there it plays at its own pace.</summary>
		Synced = 1,
		/// <summary>Animator.Play(): play the clip once and hold its final pose, even if it loops. This is useful for a
		/// jump or an emote. For a looping clip, the final pose is the same as the first. Animator.Finished() reports
		/// when playback ends.</summary>
		Once = 2,
	}

	/// <summary>Flags that C names SR_3D_ANIMATOR_LOOPED to SR_3D_ANIMATOR_BLENDED.</summary>
	[Flags]
	public enum AnimatorEvents : byte
	{
		None = 0,
		/// <summary>Animator.Advance(): the clip wrapped past its end at least once (or, when played backwards, past its
		/// start).</summary>
		Looped = 1,
		/// <summary>Animator.Advance(): the clip reached its end and stopped there, or reached its start when played
		/// backwards. This is reported only on the step when it happens; Animator.Finished() reports whether the clip is
		/// finished now.</summary>
		Finished = 2,
		/// <summary>Animator.Advance(): the blend into the clip ended, and the clip plays on.</summary>
		Blended = 4,
	}

	/// <summary>Values that C names SR_3D_NODE_KIND_GROUP to SR_3D_NODE_KIND_PARTICLES.</summary>
	public enum NodeKind : byte
	{
		/// <summary>A group, which only places its children. It holds nothing.</summary>
		Group = 0,
		/// <summary>A mesh. It holds one of Prefab.meshes, and a world's node a const Mesh*.</summary>
		Mesh = 1,
		/// <summary>A sprite. It holds one of Prefab.sprites, and a world's node a const Sprite*.</summary>
		Sprite = 2,
		/// <summary>A camera. It holds one of Prefab.cameras, and a world's node a const NodeCamera*.</summary>
		Camera = 3,
		/// <summary>A light. It holds one of Prefab.lights, and a world's node a const NodeLight*.</summary>
		Light = 4,
		/// <summary>Particles. It holds one of Prefab.particles, and a world's node a particle system of its own
		/// (Node.Particles()).</summary>
		Particles = 5,
	}

	/// <summary>Values that C names SR_3D_NODE_LIGHT_AMBIENT to SR_3D_NODE_LIGHT_SPOT.</summary>
	public enum NodeLightType : byte
	{
		/// <summary>An ambient light, which reaches everything from every side.</summary>
		Ambient = 0,
		/// <summary>A directional light, which shines down its node's -z axis.</summary>
		Directional = 1,
		/// <summary>An omni light, which shines every way from its node's position.</summary>
		Omni = 2,
		/// <summary>A spot light, which shines a cone down its node's -z axis.</summary>
		Spot = 3,
	}

	/// <summary>Flags that C names SR_3D_NODE_HIDDEN to SR_3D_NODE_SKIN_POSED_BY_ANIMATION.</summary>
	[Flags]
	public enum NodeFlags : byte
	{
		None = 0,
		/// <summary>The node starts hidden, and its subtree with it. It can still be picked, and costs each draw its
		/// placing, unless it is NodeFlags.Unpickable too.</summary>
		Hidden = 1,
		/// <summary>Neither the node nor its subtree is picked.</summary>
		Unpickable = 2,
		/// <summary>The node hangs from a bone of its parent's skin, PrefabNode.bone.</summary>
		OnBone = 4,
		/// <summary>The node's skin is posed by one of the prefab's animations, PrefabNode.animation.</summary>
		SkinPosedByAnimation = 8,
	}

	/// <summary>Flags that C names SR_3D_NODE_CHANNEL_TRANSLATION to SR_3D_NODE_CHANNEL_STEPPED.</summary>
	[Flags]
	public enum NodeChannelProperty : byte
	{
		/// <summary>A node's position. 3 values, each a Fixed.</summary>
		Translation = 0,
		/// <summary>A node's rotation. 4 values, a Quaternion's.</summary>
		Rotation = 1,
		/// <summary>A node's scale. 3 values, each a Fixed and none 0.</summary>
		Scale = 2,
		/// <summary>Whether a node is visible. 1 value, 0 to hide it, held between key frames rather than
		/// blended.</summary>
		Visible = 3,
		/// <summary>A node's fade. 1 value from 0 to 255, blended.</summary>
		Fade = 4,
		/// <summary>A sprite's frame. 1 value, held between key frames rather than blended.</summary>
		Frame = 5,
		/// <summary>Whether a node can be picked. 1 value, 0 to exclude it and its subtree from picking, held between key
		/// frames rather than blended.</summary>
		Pickable = 6,
		/// <summary>A material's emissive colour. 3 values, a Color's, blended.</summary>
		Emissive = 7,
		/// <summary>A material's diffuse colour. 3 values, a Color's, blended.</summary>
		Diffuse = 8,
		/// <summary>A material's specular colour. 3 values, a Color's, blended.</summary>
		Specular = 9,
		/// <summary>A material's shininess. 1 value, a Fixed, blended.</summary>
		Shininess = 0xa,
		/// <summary>A material's transparency. 1 value from 0 to 1, blended.</summary>
		Transparency = 0xb,
		/// <summary>A material's texture scale. 2 values, for u and v, each a Fixed and none 0, blended.</summary>
		TexcoordScale = 0xc,
		/// <summary>A material's texture offset. 2 values, for u and v, each a Fixed, blended.</summary>
		TexcoordOffset = 0xd,
		/// <summary>A light's colour, with its intensity multiplied in. 3 values, a Color's, blended.</summary>
		LightColor = 0xe,
		/// <summary>A camera's field of view, or an orthographic one's height, as NodeCamera.fovy. 1 value,
		/// blended.</summary>
		CameraFovy = 0xf,
		/// <summary>The distances to a camera's near and far planes, as NodeCamera.near and far. 2 values, near first,
		/// blended. Far is kept at least 1/64 beyond near.</summary>
		CameraPlanes = 0x10,
		/// <summary>How many particles are born a second, as ParticlesEmitter.rate. 1 value, blended.</summary>
		ParticlesRate = 0x11,
		/// <summary>The velocity that particles are born with, as ParticlesEmitter.velocity. 3 values, blended.</summary>
		ParticlesVelocity = 0x12,
		/// <summary>Particles' scales, as ParticlesEmitter.scaleBirth and scale_death. 2 values, scale_birth first,
		/// blended.</summary>
		ParticlesScales = 0x13,
		/// <summary>A flag to combine with any of the properties above. The channel then holds each key frame's values
		/// until the next key frame, rather than blending them, which is glTF's and M3G's step interpolation. It changes
		/// nothing for the properties that are always held: NodeChannelProperty.Visible, NodeChannelProperty.Frame and
		/// NodeChannelProperty.Pickable.</summary>
		Stepped = 0x80,
	}

	/// <summary>Values that C names SR_3D_SCENE_CLEAR_NONE to SR_3D_SCENE_CLEAR_COLOR.</summary>
	public enum SceneClear : byte
	{
		/// <summary>Clears nothing. The caller clears.</summary>
		None = 0,
		/// <summary>Clears the z-buffer alone, to draw over what is drawn.</summary>
		ZBuffer = 1,
		/// <summary>Clears the z-buffer, and the pixels to background_color with background_image stretched over it if
		/// there is one.</summary>
		Color = 2,
	}

	/// <summary>ProjectionType, as a prefab's camera holds it.</summary>
	public enum NodeProjectionType : byte
	{
		/// <summary>Projection.type: a perspective projection, set up by Projection.Perspective(). The default, so a
		/// zeroed projection is one.</summary>
		Perspective = 0,
		/// <summary>Projection.type: an orthographic projection, set up by Projection.Orthographic().</summary>
		Orthographic = 1,
	}

	/// <summary>How a font's glyph images are stored.</summary>
	public enum FontDataFormat : uint
	{
		/// <summary>In a pixmap, each glyph in its own colours. Font.data is a Backbuffer*.</summary>
		Pixmap = 0,
		/// <summary>In a bitmap, drawn in the text's colour. Font.data is a Backbuffer*.</summary>
		Bitmap = 1,
		/// <summary>As Adafruit GFX fonts are: each glyph's bits one after another. Font.data is a uint8_t*.</summary>
		ConcatBitmaps = 2,
	}

	/// <summary>What a backbuffer holds and who owns its memory.</summary>
	[Flags]
	public enum BackbufferType : uint
	{
		None = 0,
		/// <summary>One Pixel per pixel. Only pixmaps are drawn into.</summary>
		Pixmap = 1,
		/// <summary>One bit per pixel, its set bits drawn in one colour. Rows are padded to whole bytes, bit 0
		/// leftmost.</summary>
		Bitmap = 2,
		/// <summary>With BackbufferType.Pixmap, a keyed pixmap: its pixels equal to its key (Backbuffer.key) aren't drawn
		/// when it is drawn from. Without it, a pixmap is opaque and all its pixels are drawn.</summary>
		Keyed = 4,
		/// <summary>With BackbufferType.Pixmap, an alpha pixmap: one sr_alpha_texel_t per pixel in place of a Pixel,
		/// blended over what it is drawn on by its alpha. It is only drawn from, and its pitch counts the texels'
		/// bytes.</summary>
		Alpha = 8,
		/// <summary>With BackbufferType.Bitmap, Adafruit GFX's layout: bits from the most significant, rows back to back
		/// without padding and the pitch in bits.</summary>
		BitmapMsb = 0x40,
		/// <summary>The pixels are the caller's and Backbuffer.Dispose() doesn't free them.</summary>
		External = 0x80,
	}

	/// <summary>What an asset is, and so which struct Assets.Get() returns for it. Packs store these values, so new
	/// types are only ever added.</summary>
	public enum AssetType : uint
	{
		/// <summary>An image: a pixmap or a bitmap (Backbuffer).</summary>
		Texture = 0,
		/// <summary>A sprite sheet (SpriteSheet).</summary>
		Sheet = 1,
		/// <summary>A 3D sprite (Sprite).</summary>
		Sprite = 2,
		/// <summary>A material (Material).</summary>
		Material = 3,
		/// <summary>A mesh (Mesh), with its submeshes, skin and clips.</summary>
		Mesh = 4,
		/// <summary>An animation clip of a mesh (AnimationClip), named "&lt;mesh&gt;/&lt;clip&gt;".</summary>
		Clip = 5,
		/// <summary>A font (Font): its glyphs, and a pixmap or bitmap font's image a texture.</summary>
		Font = 6,
		/// <summary>A prefab (Prefab), with its nodes, their cameras, lights and particles, and its animations. Its clips
		/// are found by their index.</summary>
		Prefab = 7,
		/// <summary>A scene (Scene), with its fog.</summary>
		Scene = 8,
		/// <summary>Not an asset type. This section holds the names of the pack's ids, if the pack was written with names
		/// (Assets.Name()). Assets.Get() returns null for this type.</summary>
		Names = 9,
	}

	/// <summary>A glyph's image position and advance relative to the pen, which sits on the baseline.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Glyph
	{
		/// <summary>Its left column in the font's pixmap or bitmap, or its first byte with
		/// FontDataFormat.ConcatBitmaps.</summary>
		public ushort x;
		/// <summary>Its top row in the font's pixmap or bitmap; 0 with FontDataFormat.ConcatBitmaps.</summary>
		public ushort y;
		/// <summary>Its width in pixels.</summary>
		public ushort width;
		/// <summary>Its height in pixels.</summary>
		public ushort height;
		/// <summary>How far the pen moves right after it.</summary>
		public ushort xAdvance;
		/// <summary>From the pen to the image's left edge.</summary>
		public short xOffset;
		/// <summary>From the baseline to the image's top edge: negative above it.</summary>
		public short yOffset;
	}

	/// <summary>A bitmap font: a glyph for each character code from first to last. To define your own, set its fields
	/// from data through format and leave serial zero. If its memory can have held another font, call
	/// Native.sr_font_identify() too.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Font
	{
		/// <summary>The glyphs' images: see format.</summary>
		public IntPtr data;
		/// <summary>Last - first + 1 glyphs, from first on.</summary>
		public Ref<Glyph> glyphs;
		/// <summary>The first character code. A font must have the space.</summary>
		public ushort first;
		/// <summary>The last character code.</summary>
		public ushort last;
		/// <summary>How far apart lines are.</summary>
		public ushort yAdvance;
		/// <summary>How far the baseline is below the top of a line.</summary>
		public ushort baseline;
		/// <summary>How the images are stored.</summary>
		public FontDataFormat format;
		/// <summary>Internal: a number no other font has, so that a font is told from another that was at its address. 0
		/// for a font of your own until Native.sr_font_identify().</summary>
		public uint serial;
	}

	/// <summary>Describes one frame of a sprite sheet that has a frame table (SpriteSheet.frames). It gives the
	/// rectangle of the image that holds the frame's pixels, and the position of that rectangle in the whole
	/// frame.</summary>
	/// <remarks><para>All the frames of an animation have the same size, so most of them have empty space around
	/// their pixels. With a frame table, the image does not have to store that space, and drawing skips it. In this
	/// diagram, the whole frame is SpriteSheet.w by SpriteSheet.h pixels:</para><para>A sprite's position, size and
	/// mirroring always apply to the whole frame. The frames of an animation therefore stay aligned with each other,
	/// however much their rectangles differ. Empty space in the whole frame uses no memory and takes no time to draw,
	/// so the whole frame can be as large as necessary. For example, the offsets can place a character's feet at the
	/// middle of the bottom edge in every frame.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct SpriteFrame
	{
		/// <summary>The left column of the rectangle in the image.</summary>
		public short x;
		/// <summary>The top row of the rectangle in the image.</summary>
		public short y;
		/// <summary>The width of the rectangle, or 0 if the frame has no pixels. Such a frame draws nothing.</summary>
		public short w;
		/// <summary>The height of the rectangle.</summary>
		public short h;
		/// <summary>The distance from the left edge of the whole frame to the left edge of the rectangle.</summary>
		public short offsetX;
		/// <summary>The distance from the top edge of the whole frame to the top edge of the rectangle.</summary>
		public short offsetY;
	}

	/// <summary>Describes a sprite sheet: an image that contains the frames of a sprite. Backbuffer.DrawSprite() and
	/// the sprites of sr_3d.h draw from sprite sheets. All the frames of a sheet have the same size.</summary>
	/// <remarks><para>By default, the frames are stored in a grid. They run along each row, then continue on the next
	/// row, starting with frame 0 at (x, y):</para><para>A single image can be treated as a one-frame sheet, using
	/// its scissor rectangle: { .image = image }. If an image contains several animations, with one animation per
	/// row, make a separate sheet for each and give it the appropriate y coordinate.</para><para>A sheet can have a
	/// frame table instead of a grid. In that case, frames points to an array of SpriteFrame that gives the position
	/// of each frame's pixels. The frames can then be anywhere in the image, in any order, and several frames can use
	/// the same pixels. The members x, y, stride_x, stride_y and columns are ignored. Several sheets can share one
	/// table, with each sheet starting at a different entry:</para><para>A frame drawn from a table looks the same as
	/// it would if the image stored the whole frame. The table's rectangle can leave out only texels that are never
	/// drawn: the key colour of a keyed pixmap, texels with an alpha of 0, and the clear bits of a bitmap. There are
	/// two exceptions:</para><para>- When sr_3d.h draws a sprite whose edges are not on whole pixels, some pixels can
	/// show the texel next to the one that they would otherwise show.</para><para>- Draw.Bilinear does not read
	/// texels outside the rectangle. To keep the soft outline of a whole frame, the rectangle must include a border
	/// of empty texels, one texel wide.</para><para>Every frame must lie within the image, and every rectangle in a
	/// table must lie within the whole frame (asserted). Sheet metadata is read when drawing. Keep the image's pixels
	/// unchanged until the frame is presented.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct SpriteSheet
	{
		/// <summary>The image: a pixmap or a bitmap.</summary>
		public Backbuffer image;
		/// <summary>Frame 0's left column in the image.</summary>
		public short x;
		/// <summary>Frame 0's top row in the image.</summary>
		public short y;
		/// <summary>A frame's width, or 0 for a single frame that covers the image's scissor rectangle. With a frame
		/// table, this is the whole frame's width and must not be 0.</summary>
		public short w;
		/// <summary>A frame's height.</summary>
		public short h;
		/// <summary>From one frame's left column to the next one's, or 0 for w.</summary>
		public short strideX;
		/// <summary>From one row of frames' top row to the next one's, or 0 for h.</summary>
		public short strideY;
		/// <summary>How many frames a row has, or 0 for every frame in one row.</summary>
		public ushort columns;
		/// <summary>How many frames there are, or 0 for 1.</summary>
		public ushort count;
		/// <summary>The frame table, which has count entries, or null if the frames are in a grid. The table must stay
		/// valid and unchanged for as long as the sheet.</summary>
		public Ref<SpriteFrame> frames;
	}

	/// <summary>A colour with fixed-point channels, nominally from 0 to 1.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Color
	{
		/// <summary>Red.</summary>
		public Fixed r;
		/// <summary>Green.</summary>
		public Fixed g;
		/// <summary>Blue.</summary>
		public Fixed b;
	}

	/// <summary>How a surface is lit, textured, culled and depth tested. Zero is the default for every option except
	/// the colours:</summary>
	/// <remarks><para>Here, ambient light is Lighting.ambient, and light is Light.color times what an omni or spot
	/// light's distance and cone leave of it. With several lights, their N.L * light terms are added together, and so
	/// are their specular ones. The mesh colour is per triangle or per vertex (see Mesh). N is the normal, L points
	/// towards the light, and H is halfway between L and +z, as for a distant viewer (OpenGL's default). Specular is
	/// added after the texel, as with OpenGL's GL_SEPARATE_SPECULAR_COLOR; a dark texel therefore does not dim the
	/// highlight. Textured materials with specular cost more per pixel than those without it. The product of the
	/// specular and light colours is capped at 4. Several lights' highlights on a textured material all take the
	/// colour of the first light that is on, each as bright as its own light is. TextureBlend.Replace materials are
	/// not lit.</para><para>A keyed diffuse map (BackbufferType.Keyed) omits pixels whose texels match its key. These
	/// pixels write neither colour nor depth, so the background shows through. The key is tested before lighting or
	/// blending, including specular highlights. This suits leaves, fences and railings. Opaque maps incur no
	/// key-testing cost. When drawing depth alone (Compositing.ColorWriteOff), keyed pixels are also omitted from the
	/// depth buffer, leaving holes in a depth pass; the map then requires a texture coordinate per vertex and a texel
	/// read per pixel. For a banded display to notice a change to the map's key or type, increment Backbuffer.version
	/// after changing it.</para><para>A diffuse map with mipmaps (Backbuffer.mipmapsCount) is drawn from its smaller
	/// copies where it is far away or seen at a slant, so that its details do not shimmer. With perspective
	/// correction, the level is chosen for each run of 32 pixels, or of SR_3D_PERSPECTIVE_STEP if that is less. With
	/// affine interpolation, it is chosen for each triangle. That is exact under an orthographic projection, but
	/// under a perspective one, neighbouring Perspective.Affine triangles can visibly differ in level. Levels are not
	/// blended into each other. A map without mipmaps costs nothing extra.</para><para>A material blends over what is
	/// behind it if it has non-zero transparency, uses Compositing.BlendAdd or has an alpha pixmap
	/// (BackbufferType.Alpha) as its diffuse map. Every material also blends when its mesh is drawn with a fade
	/// (Backbuffer.DrawMesh()'s fade):</para><para>The lit colour above includes the texel and specular term, and is
	/// fogged. With TextureBlend.Replace, the texel is used as-is. Fog fades blended surfaces towards the fog colour
	/// multiplied by a, and additive surfaces towards black. Texel alpha is 1 except for alpha-pixmap texels: their
	/// colour is already premultiplied by alpha, which also scales the specular highlight so transparent texels do
	/// not shine. Texels with alpha 0 are omitted like keyed pixels, from both colour and depth, including when
	/// drawing depth alone. In RGB565, a is quantised to five bits and dithered like the colour. A keyed map's key is
	/// still omitted. Blending reads the background as it has been drawn so far; surfaces are not sorted. Draw them
	/// after the objects they should appear in front of, usually with Compositing.DepthWriteOff so later objects can
	/// show through. When drawing depth alone, nothing is blended and depth is written as for an opaque material.
	/// Alpha-pixmap texels require a 32-bit read, compared with 16 bits for opaque texels. Large minified maps or
	/// maps accessed across rows are more likely to miss cache.</para><para>A decal drawn on the surface it lies on
	/// has the same depth, so the two compete for pixels. The material's depth offset pulls the decal forward,
	/// regardless of distance or surface angle:</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Material
	{
		/// <summary>The colour it gives off whatever the lights, modulated by the mesh colour and texel as diffuse is.
		/// The whole of an unlit surface's colour, with no diffuse or specular.</summary>
		public Color emissive;
		/// <summary>The diffuse colour, for untextured materials. Times the light's colour, each channel under
		/// 128.</summary>
		public Color diffuse;
		/// <summary>The specular colour, or { 0, 0, 0 } for none, which costs nothing. Times the light's colour, each
		/// channel under 128 (capped at 4 for a textured material).</summary>
		public Color specular;
		/// <summary>The specular exponent, rounded to a whole number from 0 to 128 (M3G's range): the larger, the smaller
		/// and sharper the highlight.</summary>
		public Fixed shininess;
		/// <summary>How much of what is behind shows through: 0, the default, for opaque, to 1 for invisible, which draws
		/// nothing, depth included. A material with any blends (see above); one that writes no colour
		/// (Compositing.ColorWriteOff) ignores it.</summary>
		public Fixed transparency;
		/// <summary>The diffuse texture, an opaque, keyed or alpha pixmap, or null for none. Sampled from the nearest
		/// texel, clamped or repeated (texture_wrap). One with mipmaps (new Backbuffer(...)) is sampled from the level
		/// whose texels are about the size of a pixel (see above). A keyed pixmap's key is cut out, and an alpha pixmap
		/// blends (see above).</summary>
		public Backbuffer diffuseMap;
		/// <summary>Compositing.DepthTestOff, Compositing.DepthWriteOff, Compositing.ColorWriteOff and
		/// Compositing.BlendAdd flags, or 0 to test and write depth and write colour over what is behind (M3G's
		/// defaults). Drawn without a z-buffer, both depth flags are on.</summary>
		public Compositing compositing;
		/// <summary>How the texture combines with the lit colour: TextureBlend.Modulate (0) or
		/// TextureBlend.Replace.</summary>
		public TextureBlend textureBlend;
		/// <summary>TextureWrap.RepeatU and TextureWrap.RepeatV flags, or 0 to clamp both ways (M3G repeats by
		/// default).</summary>
		public TextureWrap textureWrap;
		/// <summary>Shading.Smooth (0) or Shading.Flat.</summary>
		public Shading shading;
		/// <summary>Which faces are drawn: Culling.Back (0, front faces only), Culling.Front or Culling.None.</summary>
		public Culling culling;
		/// <summary>Perspective.Correct (0) or Perspective.Affine.</summary>
		public Perspective perspective;
		/// <summary>Its layer, for code that orders what it draws: from -63 to 63, lower ones drawn first, 0 by default,
		/// as M3G's Appearance.setLayer(). sr_3d's draw calls don't read it: they draw in call order.</summary>
		public sbyte layer;
		/// <summary>Moves each triangle in depth by this times its depth's steepest change from one pixel to the next, as
		/// M3G's CompositingMode.setDepthOffset(factor, units) does: negative towards the camera. With
		/// depth_offset_units, 0 for none. See depth_offset_units.</summary>
		public Fixed depthOffsetFactor;
		/// <summary>Moves each triangle in depth by this many of the smallest steps the z-buffer tells apart, added to
		/// depth_offset_factor's: negative towards the camera. With both 0, the default, nothing moves. Only depth tests
		/// and writes see the offset, and it does nothing without a z-buffer or in builds with a debug overlay
		/// (SR_3D_DEBUG_STRIPS, SR_3D_DEBUG_VERTICES, SR_3D_DEBUG_CLIP). A triangle pushed beyond the farthest depth
		/// stays there.</summary>
		public Fixed depthOffsetUnits;
		/// <summary>What u and v are multiplied by, after Mesh.texcoords0Scale, about the texture's top left corner: 2
		/// fits the texture twice where it fitted once, and a negative scale mirrors it. 0, the default, stands for
		/// 1.</summary>
		public Vector2 texcoordScale;
		/// <summary>What is added to u and v once they are scaled: 1 is the whole texture, and 0 the default. It can keep
		/// growing along an axis that repeats (texture_wrap), whose whole turns are dropped. The limits of
		/// Mesh.texcoords0Scale apply to the scaled and offset coordinates.</summary>
		public Vector2 texcoordOffset;
	}

	/// <summary>A set of triangle strips that share one material. The strips array stores the vertex indices for each
	/// strip in sequence; each index refers to the same entry in the mesh's position, normal, texture-coordinate and
	/// vertex-colour arrays. The strip_lengths array gives the number of vertices in each strip (at least 3). Each
	/// vertex after the first two completes a triangle with the previous two. The first two vertices are swapped on
	/// alternate triangles so that the strip keeps the winding of its first triangle:</summary>
	/// <remarks><para>A triangle is a front face when its corners are counter-clockwise as the camera sees them, as
	/// s0 s1 s2 is above. Under a mirrored model transform, one with a negative scale, they are clockwise on the
	/// screen and still the front faces. The material's culling picks which faces are drawn.</para><para>The
	/// triangle_colors array optionally assigns each triangle its own colour. A strip with n vertices produces n - 2
	/// triangles, including degenerate ones. Colour entries follow triangle order, strip by strip; there are
	/// strips_count - 2 * strip_lengths_count entries.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Submesh
	{
		/// <summary>The vertex indices of every strip, one strip after another, each under Mesh.verticesCount.</summary>
		public Ref<ushort> strips;
		/// <summary>How many vertex indices strips has.</summary>
		public ushort stripsCount;
		/// <summary>How many vertices each strip has.</summary>
		public Ref<ushort> stripLengths;
		/// <summary>How many strips there are.</summary>
		public ushort stripLengthsCount;
		/// <summary>An index into the mesh's colors for each triangle, or null to colour by the mesh's vertex_colors or
		/// its color.</summary>
		public Ref<byte> triangleColors;
		/// <summary>The material, or null to skip the submesh.</summary>
		public Ref<Material> material;
	}

	/// <summary>A sequence of key frames played in order. The frames may belong to a mesh's skin (Skin.framesCount)
	/// or contain caller-defined values, which the caller blends using the pose. AnimationClip.Pose() finds the pose
	/// at a given time in the clip.</summary>
	/// <remarks><para>Frames are evenly spaced at frames_per_second, or each can have its own time in frame_times.
	/// Explicit times let you omit frames that interpolation between their neighbours can reproduce. A looping clip
	/// blends its last frame into its first without repeating the first frame:</para><para>It can be in
	/// PROGMEM.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct AnimationClip
	{
		/// <summary>Key-frame times in seconds, one per frame starting at 0. A looping clip has one extra entry for its
		/// duration. null for evenly spaced frames.</summary>
		public Ref<Fixed> frameTimes;
		/// <summary>The frame rate when frame_times is null; must be greater than 0.</summary>
		public Fixed framesPerSecond;
		/// <summary>The index of the first key frame it plays.</summary>
		public ushort firstFrame;
		/// <summary>How many key frames it plays; at least 1.</summary>
		public ushort framesCount;
		/// <summary>Whether it loops back to its first frame; otherwise it holds its last frame.</summary>
		public bool loops;
	}

	/// <summary>The bones that move a vertex of a skin (Skin): one, or two blended by a weight.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct SkinVertex
	{
		/// <summary>The bones that move it, each under Skin.bonesCount. The second is ignored with a weight of
		/// 0.</summary>
		public Byte2 bones;
		/// <summary>Blend weight for the second bone: 0 uses only the first, 255 only the second.</summary>
		public byte weight;
	}

	/// <summary>A skin assigns each mesh vertex to one or two bones and stores each bone's transforms for every key
	/// frame. The mesh's positions and normals represent its rest pose. Each key frame contains transforms from that
	/// rest pose to the animated pose in model space. The library does not walk a skeleton: it moves a vertex with
	/// one bone's transform, or blends two transforms using the vertex's weight. Normals rotate with their bones but
	/// are not affected by scale or renormalised. This is M3G's SkinnedMesh, with each bone's transform and at-rest
	/// transform (M B) combined. Each vertex can be influenced by at most two bones, and scales are
	/// uniform.</summary>
	/// <remarks><para>Each bone's transform occupies Native.SR_3D_SKIN_BONE_SIZE entries in a key frame: a
	/// unit-quaternion rotation (x, y, z and w) with Native.SR_3D_SKIN_ROTATION_SHIFT fractional bits; a translation
	/// in the same steps as the mesh's positions (Mesh.positions, without positions_center); and a positive uniform
	/// scale with Native.SR_3D_SKIN_SCALE_SHIFT fractional bits. Scale is applied first, then rotation, then
	/// translation. Thus, a bone scales about the model-space origin; to scale about a joint, the translation must
	/// move the joint back. Rotation, translation and scale are blended separately.</para><para>The vertices on one
	/// bone come first, rigid_count of them, in the mesh's own order. Every array can be in PROGMEM.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Skin
	{
		/// <summary>One entry per mesh vertex, with vertices attached to one bone first.</summary>
		public Ref<SkinVertex> vertices;
		/// <summary>How many vertices are attached to one bone; their second bone and weight are ignored.</summary>
		public ushort rigidCount;
		/// <summary>Each key frame's bone transforms, bones_count of them a frame, frames_count frames.</summary>
		public Ref<short> frames;
		/// <summary>How many key frames there are; at least 1. Pose frame indices must be less than this.</summary>
		public ushort framesCount;
		/// <summary>How many bones there are, at least 1.</summary>
		public byte bonesCount;
	}

	/// <summary>A mesh contains vertices and a colour palette. Its submeshes' strips index the vertices. Each vertex
	/// has a position, normal, texture coordinate and colour, stored at the same index in its respective array. Each
	/// array has vertices_count entries and can be in PROGMEM.</summary>
	/// <remarks><para>A triangle's colour comes from its submesh's triangle_colors entry, if present. Otherwise, its
	/// vertex_colors entries are interpolated across the triangle; if those are absent, the mesh's color is used.
	/// Each colour entry is an index into colors. A flat-shaded material uses the triangle colour or, if there is
	/// none, the colour of the strip's last vertex.</para><para>Positions take 16 bits a coordinate and normals 8. A
	/// position in model space is</para><para>The most precise range is the smallest power of two that contains every
	/// position relative to the centre. Each step is then a power of two in model space and exact in fixed point.
	/// Meshes whose positions use the same steps can therefore meet without cracks. Transforming these positions
	/// costs no more than transforming fixed-point positions.</para><para>The bounding box is defined by
	/// positions_extents, the half-size along each axis from positions_center. Backbuffer.DrawMesh() and
	/// TriangleList.PrepareMesh() use it to reject meshes that cannot reach the scissor before transforming any
	/// positions, such as a mesh wholly behind the near plane or beyond a side of the scissor. Exported meshes
	/// include extents; Mesh.ComputeExtents() calculates them for meshes built at runtime.</para><para>An animated
	/// mesh has a skin (Skin), which assigns vertices to bones and stores their transforms at each key frame. Draw
	/// calls take a pose (Pose) that blends two frames. Clips (AnimationClip) specify when each frame plays. The
	/// bounding box includes every frame.</para><para>To define your own mesh, leave serial zero. After changing what
	/// a mesh points to, or if its memory can have held another mesh, call
	/// Native.sr_3d_mesh_identify().</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Mesh
	{
		/// <summary>Positions in model space relative to positions_center. 32768 represents 2 to the power of
		/// positions_range_log2 (SR_3D_FLOAT_TO_POSITION()). These are an animated mesh's rest-pose positions.</summary>
		public Ref<short> positions;
		/// <summary>How many vertices there are: every per-vertex array has this many.</summary>
		public ushort verticesCount;
		/// <summary>From -16 to 15. Positions range from -2^n to just under 2^n on either side of positions_center. The
		/// smallest range that contains them gives the greatest precision.</summary>
		public sbyte positionsRangeLog2;
		/// <summary>The model-space centre added to each position, aligned to the range's steps. Also the bounding box's
		/// centre.</summary>
		public Vector3 positionsCenter;
		/// <summary>Bounding-box half-sizes along x, y and z from positions_center. Include all key-frame positions
		/// (Mesh.ComputeExtents()), or set all to 0 for no box, which is never rejected.</summary>
		public Vector3 positionsExtents;
		/// <summary>Unit-length normals, x, y and z each, from -127 to 127 for -1 to 1 (SR_3D_FLOAT_TO_NORMAL()), or null
		/// if no material is lit smooth. An animated mesh's at rest.</summary>
		public Ref<sbyte> normals;
		/// <summary>Its skin, or null for a mesh without one.</summary>
		public Ref<Skin> skin;
		/// <summary>The animations of its skin's key frames, or null. The library doesn't read them: they are for the
		/// caller, with AnimationClip.Pose().</summary>
		public Ref<AnimationClip> clips;
		/// <summary>How many clips there are.</summary>
		public ushort clipsCount;
		/// <summary>Texture coordinates, u and v each, from 0 to 65535 (SR_3D_FLOAT_TO_TEXCOORD()), or null if no
		/// material has a texture.</summary>
		public Ref<ushort> texcoords0;
		/// <summary>What 65536 in texcoords0 stands for, or 0 for 1. Above 1, repeat the texture (texture_wrap); keep
		/// each coordinate times the map's width or height under 2^19 texels, and with perspective correction each
		/// coordinate times 1/z under 512.</summary>
		public Fixed texcoords0Scale;
		/// <summary>The palette triangle_colors and vertex_colors index: red, green, blue and alpha each, from 0 to 255,
		/// at most 256 colours. Alpha isn't used. null if neither is used.</summary>
		public Ref<byte> colors;
		/// <summary>How many colours colors has.</summary>
		public ushort colorsCount;
		/// <summary>An index into colors for each vertex, or null. Used by the submeshes without
		/// triangle_colors.</summary>
		public Ref<byte> vertexColors;
		/// <summary>The colour of triangles that have neither triangle_colors nor vertex_colors: red, green, blue and
		/// alpha (M3G's default colour).</summary>
		public ColorRGBA color;
		/// <summary>The submeshes.</summary>
		public Ref<Submesh> submeshes;
		/// <summary>How many submeshes there are: at most Native.SR_3D_MESH_MAX_SUBMESHES (32).</summary>
		public ushort submeshesCount;
		/// <summary>Internal: a number no other mesh has, so that a mesh is told from another whose data was at the same
		/// addresses. 0 for a mesh of your own until Native.sr_3d_mesh_identify().</summary>
		public uint serial;
	}

	/// <summary>A camera's projection maps view space onto the viewport, from -1 at one edge to 1 at the other, and
	/// defines the near and far planes. Set it up with Projection.Perspective() or
	/// Projection.Orthographic().</summary>
	/// <remarks><para>A perspective projection, as set up by gluPerspective(), makes objects appear smaller with
	/// distance. A point (x, y, z) in view space, in front of the camera at negative z, maps to x_scale * x / -z and
	/// y_scale * y / -z. The z-buffer stores 1/z, giving greater precision near the camera.</para><para>An
	/// orthographic projection, as set up by glOrtho() for a box centred on the view axis, keeps objects the same
	/// apparent size at every distance. A point maps to x / x_scale and y / y_scale. The z-buffer stores distance
	/// spread evenly between the far and near planes, giving the same precision at every distance.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Projection
	{
		/// <summary>Perspective: cot(fovy / 2) / aspect, what x / -z is multiplied by. Orthographic: half the box's width
		/// in world units, what x is divided by.</summary>
		public Fixed xScale;
		/// <summary>Perspective: cot(fovy / 2), what y / -z is multiplied by. Orthographic: half the box's height in
		/// world units, what y is divided by.</summary>
		public Fixed yScale;
		/// <summary>The distance to the near plane, which triangles are clipped against.</summary>
		public Fixed near;
		/// <summary>The distance to the far plane, which nothing is clipped against: beyond it, orthographic depths are
		/// all the farthest.</summary>
		public Fixed far;
		/// <summary>ProjectionType.Perspective (0) or ProjectionType.Orthographic.</summary>
		public ProjectionType type;
		/// <summary>Orthographic: internal, set by Projection.Orthographic(). Perspective: 0.</summary>
		public Fixed depthScale;
	}

	/// <summary>An affine transform: the top three rows of a 4x4 matrix, taking a point p to m * p + t. A mesh's
	/// model transform places it in the world. So do the camera's and the light's. As with OpenGL's matrix stack,
	/// Transform.Translate(), Transform.Rotate() (and _x, _y, _z) and Transform.Scale() multiply the transform on the
	/// right, so the last one called is the first applied to a vertex:</summary>
	/// <remarks><para>The columns of m are the transform's own x, y and z axes in the space it transforms to, each as
	/// long as the scale along it, and t is its position there. Cameras look and lights shine along their own -z
	/// axis, so the third column points back towards the viewer or the light:</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Transform
	{
		/// <summary>The linear part, rotation and scale, as m[row][column]. Its columns are the x, y and z
		/// axes.</summary>
		public Matrix3 m;
		/// <summary>The translation: the transform's position.</summary>
		public Vector3 t;
	}

	/// <summary>A camera's position and orientation in the world, its projection and the viewport it draws to. It
	/// looks down its own -z axis, with +y pointing up on screen; view space is camera space.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Camera
	{
		/// <summary>From view space to world space: a rotation and a translation, without scale.</summary>
		public Transform transform;
		/// <summary>The projection: see Projection.Perspective() and Projection.Orthographic().</summary>
		public Projection projection;
		/// <summary>Half the viewport's width in pixels. It spans columns 0 to twice this.</summary>
		public Fixed halfWidth;
		/// <summary>Half the viewport's height in pixels. It spans rows 0 to twice this.</summary>
		public Fixed halfHeight;
	}

	/// <summary>A light, one of Lighting.lights. A light whose colour is black, as a zeroed one's is, is off and
	/// costs nothing.</summary>
	/// <remarks><para>A directional light shines along its transform's -z axis, as in M3G, so the +z axis points
	/// towards it. The identity transform lights the world from +z. Omni and spot lights shine from their transform's
	/// position, and fade with the distance d from it:</para><para>A spot light lights only what is inside its cone.
	/// There its strength is also multiplied by c^spot_exponent, where c is the cosine of the angle from the cone's
	/// axis.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Light
	{
		/// <summary>Its placement in the world. A directional light uses its +z axis alone, an omni light its position
		/// alone.</summary>
		public Transform transform;
		/// <summary>Its colour, which multiplies the diffuse and specular terms but not the emissive. Channels over 1
		/// make a brighter light. Times the material's diffuse and specular colours (white for a textured material's
		/// diffuse), each channel under 128.</summary>
		public Color color;
		/// <summary>Omni and spot: the constant, linear and quadratic attenuation, each at least 0. All 0, the default,
		/// for a light that doesn't fade with distance.</summary>
		public Vector3 attenuation;
		/// <summary>Spot: the angle in degrees from the cone's axis to its edge, from 0 to 90.</summary>
		public Fixed spotAngle;
		/// <summary>Spot: how fast the light fades towards the cone's edge, rounded to a whole number from 0, for not at
		/// all, to 128.</summary>
		public Fixed spotExponent;
		/// <summary>LightType.Directional (0), LightType.Omni or LightType.Spot.</summary>
		public LightType type;
		/// <summary>0.</summary>
		internal Byte3 reserved;
	}

	/// <summary>What lights a mesh: an ambient light and up to Native.SR_3D_MAX_LIGHTS others. Zero it before setting
	/// any of it, as a light left uninitialised would shine:</summary>
	/// <remarks><para>One directional light is the fastest. With any omni or spot light, or more than one light, the
	/// mesh's normals are transformed and every vertex is lit by each light in turn. A flat material (Shading.Flat)
	/// is lit at each triangle's last vertex. The lights are worked out at the vertices, so an omni or spot light
	/// near a large triangle's middle shows only where the mesh has vertices.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Lighting
	{
		/// <summary>The ambient light, which reaches every surface from every side. It is multiplied by the diffuse
		/// colour, as the other lights are.</summary>
		public Color ambient;
		/// <summary>The other lights, in any order. Those whose colour is black are off.</summary>
		public Light4 lights;
	}

	/// <summary>A rotation, as a unit quaternion in 2.30 fixed point: finer than Fixed, so that rotations can be
	/// combined many times over without wearing away. A rotation by an angle about a unit axis is the axis times the
	/// sine of half the angle, and w the cosine. The identity is { 0, 0, 0, Native.SR_3D_QUATERNION_ONE }, and q and
	/// -q are the same rotation. Its inverse is { -x, -y, -z, w }. The functions below return unit
	/// quaternions.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Quaternion
	{
		/// <summary>The axis's x times the sine of half the angle.</summary>
		public int x;
		/// <summary>The axis's y times the sine of half the angle.</summary>
		public int y;
		/// <summary>The axis's z times the sine of half the angle.</summary>
		public int z;
		/// <summary>The cosine of half the angle.</summary>
		public int w;
	}

	/// <summary>A translation, rotation and scale for placing and animating meshes, cameras and lights. Each part can
	/// be changed or blended independently. The rotation is represented by a quaternion, so repeated rotations do not
	/// cause it to drift from unit length. Transform.FromPlacement() makes the transform the draw calls take. The
	/// scale applies first, then the rotation, then the translation.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Placement
	{
		/// <summary>The translation.</summary>
		public Vector3 position;
		/// <summary>The rotation, a unit quaternion.</summary>
		public Quaternion rotation;
		/// <summary>The scale along its own x, y and z, none 0. A negative one mirrors, as Transform.Scale()
		/// does.</summary>
		public Vector3 scale;
	}

	/// <summary>A pose identifies two key frames and how far to interpolate between them. The frames may contain a
	/// mesh's skin data (Skin), which Backbuffer.DrawMesh() blends, or caller-defined values such as placements or
	/// colours, which the caller blends. A zero-initialised pose selects the first frame; an unanimated mesh ignores
	/// its pose. An animator (Animator) plays clips and provides a pose. Callers managing their own animation can
	/// instead use AnimationClip.Pose() to compute one from a clip and its time.</summary>
	/// <remarks><para>All clips refer to the same list of key frames, so a pose can refer to frames from different
	/// clips. This lets an animator blend between clips: it holds the nearest frame from the old clip and blends
	/// towards a frame from the new one.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Pose
	{
		/// <summary>The key frame to blend from: for a mesh, less than its skin's frames_count.</summary>
		public ushort frame;
		/// <summary>The key frame to blend to: for a mesh, less than its skin's frames_count.</summary>
		public ushort nextFrame;
		/// <summary>How far from frame to next_frame, from 0 to 1. Backbuffer.DrawMesh() blends a skin's bones by
		/// it.</summary>
		public Fixed blend;
	}

	/// <summary>Tracks playback of clips, such as those belonging to an animated mesh. It stores the current clip,
	/// its time and speed, and any blend into a new clip. Its pose can be used to draw a mesh or blend caller-defined
	/// key-frame data. The caller owns and initialises the animator; it allocates no memory. The caller can change
	/// its speed or pause it at any time. Other state changes only through the functions.</summary>
	/// <remarks><para>During a blend, the animator holds the nearest frame from the old clip. The new clip does not
	/// advance until the blend ends. A short blend (about 0.2 seconds) can make the transition look
	/// continuous.</para><para>The nearest frame can be one that the old clip hadn't reached. Values that step from
	/// one key frame to the next, such as which picture to show, should therefore come from stepped_frame during a
	/// blend, and from the pose's frame otherwise:</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Animator
	{
		/// <summary>The clips it plays, such as a mesh's.</summary>
		public Ref<AnimationClip> clips;
		/// <summary>The clip's time in seconds, within its duration.</summary>
		public Fixed time;
		/// <summary>The clip's time before the last Animator.Advance(), or the time set by play or seek. The interval
		/// between this and time is the last step.</summary>
		public Fixed previousTime;
		/// <summary>Playback speed: 1 (the default) plays at the clip's authored rate; smaller values slow it and
		/// negative values play it backwards. Set by the caller.</summary>
		public Fixed speed;
		/// <summary>How far into the blend, in seconds.</summary>
		public Fixed blendTime;
		/// <summary>How long the blend lasts, or 0 when there is none.</summary>
		public Fixed blendDuration;
		/// <summary>How many clips there are.</summary>
		public ushort clipsCount;
		/// <summary>The clip playing, an index into clips.</summary>
		public ushort clip;
		/// <summary>The key frame that the blend starts from: the nearest when the clip changed.</summary>
		public ushort blendFrame;
		/// <summary>The key frame whose values are held during a blend, for what steps from one key frame to the next
		/// rather than blending: the last at or before the clip's time when the clip changed. Unused when there is no
		/// blend: a pose's frame is that key frame then.</summary>
		public ushort steppedFrame;
		/// <summary>The library's remainder for accumulating steps smaller than Fixed's 1/4096-second
		/// resolution.</summary>
		public ushort stepFraction;
		/// <summary>How the clip was played: Play.FromStart, Play.Synced and Play.Once.</summary>
		public Play flags;
		/// <summary>What the last Animator.Advance() returned, or 0 after play or seek.</summary>
		public AnimatorEvents events;
		/// <summary>Whether playback is paused. Set by the caller.</summary>
		public bool paused;
	}

	/// <summary>Fog blends objects towards its colour according to their distance from the camera along the view. It
	/// has no effect before near_distance; from far_distance onwards, objects have the fog's colour. Clear to that
	/// colour so fully fogged objects disappear into the background, and avoid drawing much beyond
	/// far_distance.</summary>
	/// <remarks><para>A mesh is fogged at each vertex, so its triangles shade from one share to the next across them:
	/// split long triangles that reach from near to far. A flat material's triangle takes the share at its middle,
	/// and a sprite the share at its position. A textured material isn't fogged.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Fog
	{
		/// <summary>Its colour: red, green and blue, each 0 to 255.</summary>
		public ColorRGB color;
		/// <summary>The distance along the view where it begins, in world units: at least 0.</summary>
		public Fixed nearDistance;
		/// <summary>The distance from which everything is its colour: more than near_distance.</summary>
		public Fixed farDistance;
	}

	/// <summary>A sprite is an image or sprite-sheet frame drawn at a world-space point as a rectangle facing the
	/// screen, like M3G's Sprite3D. It is depth-tested against meshes at that point and is not lit. Keyed pixels and
	/// unset bits in bitmap fonts are not drawn, so sprites can be cut out. An image's mipmaps are not used, whatever
	/// the sprite's size. A sheet's frame table (SpriteSheet.frames) does not change the position or the size of a
	/// sprite: its size, anchor, scale and flips apply to the whole frame. Only the pixels in the frame's rectangle
	/// are drawn, so a sprite with large empty edges draws faster with a frame table. Alpha pixmaps
	/// (BackbufferType.Alpha) blend using their texels' alpha, as in Backbuffer.DrawImage(); texels with alpha 0 are
	/// omitted from both colour and depth. Blended sprites read the background already drawn, so draw them after the
	/// objects they should appear in front of.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Sprite
	{
		/// <summary>Its image or sprite sheet.</summary>
		public Ref<SpriteSheet> sheet;
		/// <summary>Width and height in world units, shrinking with distance under perspective projection; or { 0, 0 }
		/// for the frame's pixel size at any distance, as for a label.</summary>
		public Vector2 size;
		/// <summary>Which point of it is at its position: Anchor.Center (0) or Anchor.Bottom.</summary>
		public Anchor anchor;
		/// <summary>Compositing.DepthTestOff, Compositing.DepthWriteOff and Compositing.BlendAdd flags, as in
		/// Material.compositing. 0 tests and writes depth and draws over the background. Without a z-buffer, both depth
		/// flags are on.</summary>
		public Compositing compositing;
		/// <summary>The colour of a bitmap's set bits.</summary>
		public Pixel color;
		/// <summary>Its layer, from -63 to 63, as Material.layer: 0 by default, and not read by sr_3d's draw
		/// calls.</summary>
		public sbyte layer;
	}

	/// <summary>A sprite placed in the world, for Backbuffer.DrawSprites() and
	/// TriangleList.PrepareSprites().</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct SpriteInstance
	{
		/// <summary>The sprite.</summary>
		public Ref<Sprite> sprite;
		/// <summary>Where its anchor is, in world space.</summary>
		public Vector3 position;
		/// <summary>The frame of its sheet.</summary>
		public ushort frame;
		/// <summary>Flip.X and Flip.Y, or 0.</summary>
		public Flip flags;
		/// <summary>Fade amount, scaling colour and alpha by 1 - fade / 255. 0 (default) is fully visible; 255 is
		/// invisible and writes no depth. A faded sprite blends with the background.</summary>
		public byte fade;
		/// <summary>What the sprite's width and height (Sprite.size) are multiplied by, or { 0, 0 } (default) for 1. If
		/// only one is 0, or either is negative, nothing is drawn. Ignored for a sprite drawn at its frame's pixel
		/// size.</summary>
		public Vector2 scale;
	}

	/// <summary>How particles are born and how they change. A field of 0 asks for nothing, unless it says
	/// otherwise.</summary>
	/// <remarks><para>Each particle takes a value of its own, chosen at random when it is born, from the range that a
	/// field and its variation give: from the field less the variation to the field plus the variation. Each axis is
	/// chosen separately.</para><para>Distances are in world units and times in seconds. An emitter has a space of
	/// its own, which Particles.transform places in the world.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct ParticlesEmitter
	{
		/// <summary>What each particle is drawn as. The frames of its sheet play once, evenly, over a particle's life. It
		/// must stay valid while particles born with it are alive.</summary>
		public Ref<Sprite> sprite;
		/// <summary>How many particles are born a second, from 0 to under 4096. With 0 they come from Particles.Burst()
		/// alone.</summary>
		public Fixed rate;
		/// <summary>How long a particle lives, more than lifetime_variation.</summary>
		public Fixed lifetime;
		/// <summary>The variation of lifetime, at least 0. The two must add up to less than 256 seconds.</summary>
		public Fixed lifetimeVariation;
		/// <summary>Half the size of the box that particles are born in, in the emitter's space. The box is centred on
		/// the emitter.</summary>
		public Vector3 positionVariation;
		/// <summary>The velocity that a particle is born with, in the emitter's space.</summary>
		public Vector3 velocity;
		/// <summary>The variation of velocity.</summary>
		public Vector3 velocityVariation;
		/// <summary>The acceleration of every particle, in world space, such as gravity and wind.</summary>
		public Vector3 acceleration;
		/// <summary>What the sprite's size is multiplied by when a particle is born, at least 0. If scale_birth and
		/// scale_death are both 0, the scale is 1 throughout. A sprite drawn at its frame's pixel size isn't
		/// scaled.</summary>
		public Fixed scaleBirth;
		/// <summary>What the sprite's size is multiplied by at the end of a particle's life, at least 0. The scale
		/// changes evenly between the two.</summary>
		public Fixed scaleDeath;
		/// <summary>The variation of a particle's size, as a share of it, from 0 to 1: a quarter makes particles from 3/4
		/// to 5/4 of the size that the scales give.</summary>
		public Fixed scaleVariation;
		/// <summary>The fade (SpriteInstance.fade) when a particle is born: 0 is fully visible and 255
		/// invisible.</summary>
		public byte fadeBirth;
		/// <summary>The fade at the end of a particle's life. The fade changes evenly between the two, so 0 then 255
		/// fades particles out.</summary>
		public byte fadeDeath;
		/// <summary>ParticlesFlags.Flip, or 0.</summary>
		public ParticlesFlags flags;
	}

	/// <summary>A mesh, the model transform that places it and its pose, for TriangleList.PrepareMeshes().</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct MeshInstance
	{
		/// <summary>The mesh.</summary>
		public Ref<Mesh> mesh;
		/// <summary>Its model transform, from model space to world space.</summary>
		public Transform model;
		/// <summary>An animated mesh's pose: zeroed for its first frame. A mesh that isn't animated ignores it.</summary>
		public Pose pose;
		/// <summary>The material to draw every submesh with in place of its own, as Backbuffer.DrawMesh()'s material, or
		/// null for their own.</summary>
		public Ref<Material> material;
		/// <summary>The fog to draw it in, as Backbuffer.DrawMesh()'s fog, or null for none.</summary>
		public Ref<Fog> fog;
		/// <summary>How far it is faded out, as Backbuffer.DrawMesh()'s fade: 0 for not at all.</summary>
		public Fixed fade;
		/// <summary>Which submeshes to draw, as Backbuffer.DrawMesh()'s submeshes: 0 for all.</summary>
		public uint submeshes;
		/// <summary>The lights of this mesh alone, in place of those given for them all, or null for those. Only read
		/// while the meshes are prepared.</summary>
		public Ref<Lighting> lighting;
	}

	/// <summary>A world-space ray used to pick meshes (Ray.PickMesh()) and sprites (Ray.PickSprite()). Its points are
	/// origin + t * direction, for t &gt;= near. Camera.Ray() makes a ray through a viewport point; for that ray, t
	/// is the depth from the camera under either projection:</summary>
	/// <remarks><para>A custom ray, such as a line of sight, can have any origin and direction.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Ray
	{
		/// <summary>The point where t is 0, in world space: the camera's eye, or the point on its plane for an
		/// orthographic projection.</summary>
		public Vector3 origin;
		/// <summary>The world-space direction; it must not be all 0. For camera rays, one unit of t is one unit of depth.
		/// Custom rays may use any scale.</summary>
		public Vector3 direction;
		/// <summary>The smallest t at which a hit can occur: for a camera ray, the near plane's distance.</summary>
		public Fixed near;
	}

	/// <summary>Details of a hit found by Ray.PickMesh() or Ray.PickSprite(). The t field is both an input limit and
	/// the distance of the hit: set it to the farthest distance to search (or Fixed.MaxValue for no limit). Each
	/// nearer hit updates it, so reusing one hit while checking meshes and sprites in turn leaves the nearest hit in
	/// it.</summary>
	/// <remarks><para>For a mesh hit, vertices and weights identify the values at the hit. Given a value v at each
	/// vertex, such as a texture coordinate or colour, interpolate it as follows:</para><para>Hit.Texcoords()
	/// interpolates the mesh's texture coordinates this way. A sprite has no submesh, triangle or vertices, so those
	/// fields and the weights are 0. Its texel field gives the frame pixel under the hit.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Hit
	{
		/// <summary>Input: the farthest hit wanted. Output: the hit's distance; for a camera ray, its depth from the
		/// camera.</summary>
		public Fixed t;
		/// <summary>Where it hit, in world space.</summary>
		public Vector3 point;
		/// <summary>The unit-length normal of the triangle's front face in world space. On a back-face hit (Culling.Front
		/// or Culling.None), it points away from the ray. A sprite's normal points towards the camera.</summary>
		public Vector3 normal;
		/// <summary>The submesh hit.</summary>
		public ushort submesh;
		/// <summary>The triangle hit, counted within its submesh as in Submesh.triangleColors, including degenerate
		/// triangles.</summary>
		public ushort triangle;
		/// <summary>Its vertices, counter-clockwise seen from its front face.</summary>
		public UShort3 vertices;
		/// <summary>How much of each vertex is at the hit, each from 0 to 1, summing to 1.</summary>
		public Vector3 weights;
		/// <summary>For a sprite, the column and row of the texel that was hit, counted from the top-left corner of the
		/// whole frame. Flips do not change them, because they are positions in the frame as the image stores it. For a
		/// mesh, both are 0.</summary>
		public UShort2 texel;
	}

	/// <summary>A node of a prefab: its placement in its parent's space and, optionally, one thing it holds. To
	/// attach two things, such as a lamp's mesh and light, use two nodes and make one a child of the other. It is
	/// read-only, as its prefab is: a world's nodes are Node.</summary>
	/// <remarks><para>Fields set to 0 take their default values, so a node need only set what it uses. For example, a
	/// node with only its kind and object set is drawn at its instance's placement, opaque and in every
	/// scope.</para><para>It has no pointers, so that an asset pack's nodes are read in place: what it holds is an
	/// index. Its layout is the packs' format (sr_assets.h).</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct PrefabNode
	{
		/// <summary>Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the
		/// mesh at rest. A scale of all 0 is 1, and a rotation of all 0 is none.</summary>
		public Placement placement;
		/// <summary>What a game finds it by, such as a hash of its name, or 0 for none. Ids needn't be unique.</summary>
		public uint id;
		/// <summary>Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it. 0
		/// for all (Native.SR_3D_NODE_SCOPE_ALL).</summary>
		public uint scope;
		/// <summary>What it holds: an index in the prefab's meshes, sprites, cameras, lights or particles, as its kind
		/// says. Ignored for a group.</summary>
		public ushort @object;
		/// <summary>Its parent's index in the prefab, less than its own, or 0 for the instance's group.</summary>
		public ushort parent;
		/// <summary>A sprite's frame of its sheet.</summary>
		public ushort frame;
		/// <summary>With NodeFlags.SkinPosedByAnimation, for a mesh with a skin: the prefab's animation that poses the
		/// skin (World.Advance()). Its mesh has at least as many clips as the animation. 0 without the flag.</summary>
		public ushort animation;
		/// <summary>With NodeFlags.OnBone, the bone of its parent's skin that it hangs from. 0 without the
		/// flag.</summary>
		public byte bone;
		/// <summary>What it holds: NodeKind.Group (0) to NodeKind.Particles.</summary>
		public NodeKind kind;
		/// <summary>NodeFlags.Hidden, NodeFlags.Unpickable, NodeFlags.OnBone and NodeFlags.SkinPosedByAnimation, or
		/// 0.</summary>
		public NodeFlags flags;
		/// <summary>How far it is faded out, from 0 for opaque to 255 for invisible. Its ancestors fade it too: what each
		/// leaves of it is multiplied.</summary>
		public byte fade;
		/// <summary>0.</summary>
		internal uint reserved;
	}

	/// <summary>A camera that a node holds. The node places it: it looks down the node's -z axis, with +y up. The
	/// aspect isn't here, as it is the viewport's. Its layout is the asset packs' format, as PrefabNode's
	/// is.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct NodeCamera
	{
		/// <summary>Perspective: the vertical field of view in degrees. Orthographic: the height it sees in world
		/// units.</summary>
		public Fixed fovy;
		/// <summary>The distance to the near plane, more than 0 for a perspective projection.</summary>
		public Fixed near;
		/// <summary>The distance to the far plane, more than near.</summary>
		public Fixed far;
		/// <summary>It draws the nodes whose scope shares a bit with this. 0 for all.</summary>
		public uint scope;
		/// <summary>ProjectionType.Perspective (0) or ProjectionType.Orthographic.</summary>
		public NodeProjectionType type;
		/// <summary>0.</summary>
		internal Byte3 reserved;
	}

	/// <summary>A light that a node holds and places, as Light has it, or an ambient light. World.Draw() says which
	/// lights each mesh is lit with. Its layout is the asset packs' format, as PrefabNode's is.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct NodeLight
	{
		/// <summary>Its colour, with its intensity multiplied in.</summary>
		public Color color;
		/// <summary>Omni and spot: the constant, linear and quadratic attenuation, as M3G's.</summary>
		public Vector3 attenuation;
		/// <summary>Spot: half its cone's angle in degrees.</summary>
		public Fixed spotAngle;
		/// <summary>Spot: how fast it falls off towards the cone's edge.</summary>
		public Fixed spotExponent;
		/// <summary>It lights the nodes whose scope shares a bit with this. 0 for all.</summary>
		public uint scope;
		/// <summary>NodeLightType.Ambient (0) to NodeLightType.Spot.</summary>
		public NodeLightType type;
		/// <summary>0.</summary>
		internal Byte3 reserved;
	}

	/// <summary>Particles that a node holds: their emitter, which the node places, and how many there can
	/// be.</summary>
	/// <remarks><para>World.Advance() says when particles are born, and World.Draw() how they are
	/// drawn.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct NodeParticles
	{
		/// <summary>How particles are born and change, in the node's space. Each world node has a copy of it, but not of
		/// its sprite.</summary>
		public ParticlesEmitter emitter;
		/// <summary>The most particles that can be alive at once. Those that would be born beyond it are left out. 0 for
		/// enough for the emitter's rate and one burst: give one where the rate is raised later, or where the game adds
		/// bursts of its own.</summary>
		public ushort capacity;
		/// <summary>How many particles are born at once when the node starts, whatever the emitter's rate, or 0 for
		/// none.</summary>
		public ushort burst;
	}

	/// <summary>What one channel of an animation changes: a property of a node, of one of its mesh's materials
	/// (NodeChannelProperty.Emissive to NodeChannelProperty.TexcoordOffset), or of the light, the camera or the
	/// emitter that it holds (NodeChannelProperty.LightColor to NodeChannelProperty.ParticlesScales). Every particle
	/// node has an emitter of its own. An instance's node has a copy of its own of each material, light and camera
	/// that a channel changes, so neither the prefab nor other instances change with it (Node.UnshareMaterial(),
	/// Node.UnshareLight(), Node.UnshareCamera()).</summary>
	/// <remarks><para>Values are blended from one key frame to the next, so a texture that scrolls round for ever
	/// needs a last key frame at a whole turn just before the clip loops. A channel whose values jump, such as a
	/// texture's offset that flips through pictures, takes NodeChannelProperty.Stepped and one key frame for each
	/// value. One that both blends and jumps needs two key frames close together for each jump.</para><para>A
	/// material whose transparency rises above 0 is drawn with what blends, but still writes depth unless it has
	/// Compositing.DepthWriteOff, as no channel changes that.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct NodeChannel
	{
		/// <summary>The node, by its index in the prefab, not 0: the instance's group is the game's to place.</summary>
		public ushort node;
		/// <summary>What changes: NodeChannelProperty.Translation (0) to NodeChannelProperty.ParticlesScales, with
		/// NodeChannelProperty.Stepped or not.</summary>
		public NodeChannelProperty property;
		/// <summary>The submesh whose material changes, by its index in the node's mesh. It must have a material. 0 for a
		/// property of the node itself, a light, a camera or an emitter.</summary>
		public byte submesh;
	}

	/// <summary>An animation of a prefab's nodes. Its channels share key frames, and its clips select runs of those
	/// frames, as a mesh's clips select frames of its skin. Each key frame stores the values for every channel, one
	/// after another. An animation can change many nodes; the node it is played on determines where its clips start,
	/// not which nodes they change. No two animations of a prefab should change the same property of a node, or of
	/// the same submesh's material.</summary>
	/// <remarks><para>Several animations can be played on the same node. They share one animator, so that playing a
	/// clip, pausing or seeking applies to them all, and each has its own key frames. Nodes that need many key frames
	/// can then be in one animation and nodes that need few in another. These animations must have the same number of
	/// clips. The first of them in the prefab sets how long each clip lasts, whether it loops and its events; give
	/// the others' clips the same length.</para><para>An animation with no channels or clips can use the clips of the
	/// mesh whose skin it poses (NodeFlags.SkinPosedByAnimation). A character then needs only this animation node. If
	/// the animation poses several skins, the first skin in prefab order supplies the clips.</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct PrefabAnimation
	{
		/// <summary>What the values change, or null with no channels.</summary>
		public Ref<NodeChannel> channels;
		/// <summary>The key frames: frames_count * values_count values.</summary>
		public Ref<int> frames;
		/// <summary>The animation's clips, or null with no channels to use those of the mesh whose skin it poses. A new
		/// instance starts the first clip at its beginning, so make it the resting pose, such as a closed door.</summary>
		public Ref<AnimationClip> clips;
		/// <summary>How many channels there are, or 0 for an animation that only poses skins.</summary>
		public ushort channelsCount;
		/// <summary>How many values a key frame has: the sum of its channels'.</summary>
		public ushort valuesCount;
		/// <summary>How many key frames there are, or 0 with no clips of its own.</summary>
		public ushort framesCount;
		/// <summary>How many clips there are. With no channels, 0 uses the clips of the mesh whose skin it poses; with
		/// channels, 0 means no clips play.</summary>
		public ushort clipsCount;
		/// <summary>The node this animation is played on; 0 means the instance's group. Animations played on the same
		/// node share its animator and must have the same number of clips.</summary>
		public ushort node;
	}

	/// <summary>A template: nodes and their animations, to make instances of. An instance is a copy of the nodes,
	/// which the game then changes freely. Nothing done to it reaches the prefab or another instance. A prefab is
	/// read-only: a const struct in a header, or one a pack holds. It must stay valid while any world has nodes of
	/// it.</summary>
	/// <remarks><para>Node 0 is the group that holds the instance; leave it all 0 so the game can place it. Where an
	/// index of 0 is allowed, it means either the group or no node. Each node refers to its object by an index into
	/// the relevant prefab table, and multiple nodes can refer to the same object:</para></remarks>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Prefab
	{
		/// <summary>The nodes, parents before their children. The first is left all 0, for the instance's
		/// group.</summary>
		public Ref<PrefabNode> nodes;
		/// <summary>The meshes that nodes hold, or null for none.</summary>
		public Ref<Ref<Mesh>> meshes;
		/// <summary>The sprites that nodes hold, or null for none.</summary>
		public Ref<Ref<Sprite>> sprites;
		/// <summary>The cameras that nodes hold, or null for none.</summary>
		public Ref<NodeCamera> cameras;
		/// <summary>The lights that nodes hold, or null for none.</summary>
		public Ref<NodeLight> lights;
		/// <summary>The animations, or null for none.</summary>
		public Ref<PrefabAnimation> animations;
		/// <summary>The particles that nodes hold, or null for none.</summary>
		public Ref<NodeParticles> particles;
		/// <summary>How many nodes there are, the first included. 0 for an empty prefab.</summary>
		public ushort nodesCount;
		/// <summary>How many meshes there are.</summary>
		public ushort meshesCount;
		/// <summary>How many sprites there are.</summary>
		public ushort spritesCount;
		/// <summary>How many cameras there are.</summary>
		public ushort camerasCount;
		/// <summary>How many lights there are.</summary>
		public ushort lightsCount;
		/// <summary>How many animations there are.</summary>
		public ushort animationsCount;
		/// <summary>How many particles' descriptions there are.</summary>
		public ushort particlesCount;
	}

	/// <summary>A prefab, the environment, with what it is drawn with. It is read-only, as a prefab is.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe partial struct Scene
	{
		/// <summary>The environment, or null for an empty one.</summary>
		public Ref<Prefab> environment;
		/// <summary>Drawn behind everything, or null for none.</summary>
		public Backbuffer backgroundImage;
		/// <summary>Every mesh's and sprite's fog, or null for none.</summary>
		public Ref<Fog> fog;
		/// <summary>The environment's camera node, by its index, or 0 for none.</summary>
		public ushort camera;
		/// <summary>What a frame clears first: SceneClear.None (0) to SceneClear.Color.</summary>
		public SceneClear clear;
		/// <summary>The background's red, green and blue, each 0 to 255.</summary>
		public ColorRGB backgroundColor;
	}

	/// <summary>2 in a row, as a C array holds them.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe struct Byte2
	{
		private byte _0, _1;
		public const int Length = 2;
		public byte this[int index]
		{
			readonly get { fixed (byte* first = &_0) { return first[Library.Index(index, Length)]; } }
			set { fixed (byte* first = &_0) { first[Library.Index(index, Length)] = value; } }
		}
	}

	/// <summary>3 in a row, as a C array holds them.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe struct Byte3
	{
		private byte _0, _1, _2;
		public const int Length = 3;
		public byte this[int index]
		{
			readonly get { fixed (byte* first = &_0) { return first[Library.Index(index, Length)]; } }
			set { fixed (byte* first = &_0) { first[Library.Index(index, Length)] = value; } }
		}
	}

	/// <summary>4 in a row, as a C array holds them.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe struct Light4
	{
		private Light _0, _1, _2, _3;
		public const int Length = 4;
		public Light this[int index]
		{
			readonly get { fixed (Light* first = &_0) { return first[Library.Index(index, Length)]; } }
			set { fixed (Light* first = &_0) { first[Library.Index(index, Length)] = value; } }
		}
	}

	/// <summary>2 in a row, as a C array holds them.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe struct UShort2
	{
		private ushort _0, _1;
		public const int Length = 2;
		public ushort this[int index]
		{
			readonly get { fixed (ushort* first = &_0) { return first[Library.Index(index, Length)]; } }
			set { fixed (ushort* first = &_0) { first[Library.Index(index, Length)] = value; } }
		}
	}

	/// <summary>3 in a row, as a C array holds them.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe struct UShort3
	{
		private ushort _0, _1, _2;
		public const int Length = 3;
		public ushort this[int index]
		{
			readonly get { fixed (ushort* first = &_0) { return first[Library.Index(index, Length)]; } }
			set { fixed (ushort* first = &_0) { first[Library.Index(index, Length)] = value; } }
		}
	}
}
