// Made by unity_exporter/native/make_bindings.py from the library's headers: don't edit it.
using System;

namespace SR
{
	/// <summary>An image, and the scissor rectangle that clips drawing into it: a pixmap, which holds a colour for
	/// each pixel, or a bitmap, which holds a bit.</summary>
	public unsafe partial struct Backbuffer : IDisposable, IEquatable<Backbuffer>
	{
		/// <summary>What it is in C, for Native's functions.</summary>
		public Native.sr_backbuffer_t* native;

		/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>
		public static Backbuffer Of(Native.sr_backbuffer_t* native) => new () { native = native };

		/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>
		public readonly bool exists => native != null;

		internal readonly Native.sr_backbuffer_t* live => Library.Live(native, "Backbuffer");
		internal readonly Native.sr_backbuffer_t* liveOrNull => native == null ? null : live;

		public readonly bool Equals(Backbuffer other) => native == other.native;
		public override readonly bool Equals(object other) => other is Backbuffer same && Equals(same);
		public override readonly int GetHashCode() => ((IntPtr)native).GetHashCode();
		public static bool operator ==(Backbuffer a, Backbuffer b) => a.Equals(b);
		public static bool operator !=(Backbuffer a, Backbuffer b) => !a.Equals(b);

		/// <summary>The width in pixels.</summary>
		public readonly int width => live->width;

		/// <summary>The height in pixels.</summary>
		public readonly int height => live->height;

		/// <summary>How far apart rows are: in bytes, or in bits for BackbufferType.BitmapMsb. Set it for the caller's
		/// pixels with wider rows (see new Backbuffer(...)).</summary>
		public readonly int pitch => live->pitch;

		/// <summary>The scissor's left column. Set the scissor with Backbuffer.Scissor().</summary>
		public readonly int scissorX0 => live->scissor_x0;

		/// <summary>The scissor's top row.</summary>
		public readonly int scissorY0 => live->scissor_y0;

		/// <summary>The scissor's right column, inclusive.</summary>
		public readonly int scissorX1 => live->scissor_x1;

		/// <summary>The scissor's bottom row, inclusive.</summary>
		public readonly int scissorY1 => live->scissor_y1;

		/// <summary>What it holds and whose its memory is.</summary>
		public readonly ref BackbufferType type => ref live->type;

		/// <summary>A keyed pixmap's chroma key (BackbufferType.Keyed): pixels with exactly this value are not drawn.
		/// Defaults to SR_PIXEL_MAGENTA and is ignored for opaque pixmaps. This is the last field initialised
		/// positionally by generated images, including fonts.</summary>
		public readonly ref Pixel key => ref live->key;

		/// <summary>Changes when the library creates the backbuffer and each time something is drawn into it. Increment
		/// it after changing pixels by other means. A banded display redraws an image only if its version or drawing
		/// parameters change; nk_backbuffer_changed() uses the same rule. Set to 0 for a backbuffer you define yourself,
		/// or by Native.sr_backbuffer_identify().</summary>
		public readonly ref uint version => ref live->version;

		/// <summary>How many smaller copies of the image follow its rows in buffer (see new Backbuffer(...)), or 0 for
		/// none. Setting it to 0 draws the image without them.</summary>
		public readonly int mipmapsCount => live->mipmaps_count;

		/// <summary>Creates a bitmap, one bit per pixel, to draw from with Backbuffer.DrawImage() or to use as a font.
		/// Nothing can draw into it. Its scissor is the whole bitmap.</summary>
		/// <param name="w">The width in pixels.</param>
		/// <param name="h">The height in pixels.</param>
		/// <returns>The bitmap, or null if w or h is 0 or an allocation fails, which leaves nothing allocated.</returns>
		public static Backbuffer Bitmap(int w, int h)
		{
			return Of(Library.Created(Native.sr_bitmap_create(Library.Ushort(w, nameof(w)), Library.Ushort(h, nameof(h)), null), "Backbuffer"));
		}

		/// <summary>Creates a pixmap, one Pixel per pixel, to draw into or draw from. Its scissor is the whole pixmap. It
		/// is opaque: to leave out its pixels of one colour when it is drawn from, add BackbufferType.Keyed to its type.
		/// Its key (Backbuffer.key) is SR_PIXEL_MAGENTA. An alpha pixmap (BackbufferType.Alpha) is a Backbuffer of your
		/// own: its texels are wider than pixels.</summary>
		/// <remarks><para>Its rows are w * sizeof(Pixel) bytes apart. For the caller's pixels with wider rows, such as a
		/// region of a larger buffer, set its pitch to their stride before drawing into it or from it. The stride must be
		/// a multiple of sizeof(Pixel), from w * sizeof(Pixel) to INT16_MAX bytes (asserted as rows are
		/// drawn).</para><para>Mipmaps are smaller copies of an image. sr_3d.h's materials draw a texture that is far
		/// away from the copy whose texels are about the size of a pixel, so that its details do not shimmer. Everything
		/// else, Backbuffer.DrawImage() and sprites included, draws from the image itself. The copies are ordinary pixels
		/// in the same buffer, and Backbuffer.Dispose() frees them with it. Each level is half as wide and half as high
		/// as the one before, but at least 1 pixel, and the last is 1 by 1. The levels follow each other with no
		/// padding:</para><para>The width and height must be powers of two and the pitch exactly the width of a row
		/// (asserted). Backbuffer.mipmapsCount is then the number of levels after the image: 8 for 256 by 256 pixels. All
		/// the levels of a square image take a third more memory than the image alone, and at most twice as much for a
		/// row of pixels. Creating the pixmap leaves them uninitialised, as it leaves the image. Draw the image, then
		/// call Backbuffer.UpdateMipmaps(), or fill the levels yourself through Native.sr_pixmap_mipmap(). A Backbuffer
		/// of your own, such as a constant image or an alpha pixmap, can have mipmaps too: lay its texels out in this way
		/// and set mipmaps_count.</para></remarks>
		/// <param name="w">The width in pixels, at most 32767 bytes of pixels: 16383 pixels in RGB565, 8191 in
		/// XRGB8888.</param>
		/// <param name="h">The height in pixels.</param>
		/// <param name="mipmapped">Whether the buffer has room for the image's mipmaps after its pixels. False by
		/// default.</param>
		public Backbuffer(int w, int h, bool mipmapped = false)
		{
			var args = new Native.sr_pixmap_create_args_t { mipmapped = mipmapped };
			native = Library.Created(Native.sr_pixmap_create_with_args(Library.Ushort(w, nameof(w)), Library.Ushort(h, nameof(h)), null, &args), "Backbuffer");
		}

		/// <summary>Makes a pixmap's mipmaps from its pixels. Each texel is the average of the 2 by 2 texels that it
		/// covers in the level before. A keyed pixmap's texel is the key if at least 3 of those 4 are, and otherwise the
		/// average of the others. An alpha pixmap's colours and alphas are averaged as they are stored,
		/// premultiplied.</summary>
		/// <remarks><para>Call this function after drawing into a mipmapped pixmap or changing its pixels by other means:
		/// until then, its mipmaps show what they held before. It allocates nothing. It changes the pixmap's version, so
		/// that a banded display draws the image again. It does nothing to a pixmap without mipmaps.</para></remarks>
		public readonly void UpdateMipmaps()
		{
			Native.sr_pixmap_update_mipmaps(live);
		}

		/// <summary>Destroys a backbuffer and its pixels unless they are external.</summary>
		public void Dispose()
		{
			var disposed = native;
			native = null;
			if (!Library.Disposing(disposed, "Backbuffer")) { return; }
			try { Native.sr_unity_draw_queued(); }
			finally { Native.sr_backbuffer_destroy(disposed); }
		}

		/// <summary>Resets the scissor to the whole backbuffer.</summary>
		public readonly void ScissorReset()
		{
			Native.sr_scissor_reset(live);
		}

		/// <summary>Sets the scissor rectangle to which every draw call into the backbuffer is clipped. The rectangle is
		/// clamped to the backbuffer. A negative width or height extends in the opposite direction from x or y, so (x, w)
		/// and (x + w, -w) describe the same rectangle. A rectangle with no area, or wholly outside the backbuffer,
		/// produces an empty scissor. Until it is set again, nothing can be drawn into the backbuffer or drawn from it as
		/// an image.</summary>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		public readonly void Scissor(int x, int y, int w, int h)
		{
			Native.sr_scissor(live, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)));
		}

		/// <summary>Tests a rectangle against the scissor once. Pass the returned mask to draw calls whose shapes are all
		/// inside it; they can then skip the checks already done. Passing the mask to a call that draws outside the
		/// rectangle triggers an assertion or, without assertions, writes outside the scissor.</summary>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width, at least 1.</param>
		/// <param name="h">The rect's height, at least 1.</param>
		/// <returns>A clip mask with a bit set for each side of the scissor the rect is inside.</returns>
		public readonly Draw ScissorCheckRect(int x, int y, int w, int h)
		{
			return (Draw)Native.sr_scissor_check_rect(live, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)));
		}

		/// <summary>Fills the scissor with a colour.</summary>
		/// <param name="color">The colour.</param>
		public readonly void Clear(Pixel color)
		{
			Native.sr_clear(live, color);
		}

		/// <summary>Draws a pixel.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The pixel's column.</param>
		/// <param name="y">The pixel's row.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawPixel(int x, int y, Pixel color, Draw flags = default)
		{
			Native.sr_draw_pixel(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), color);
		}

		/// <summary>Draws a one-pixel-wide line from (x0, y0) to (x1, y1), including both endpoints. With Draw.Antialias,
		/// pixels are blended according to how much of each the line covers. Pixels beside the line may also be blended;
		/// the endpoints are drawn solid.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()), with Draw.Antialias to antialias
		/// the line.</param>
		/// <param name="x0">The start's column.</param>
		/// <param name="y0">The start's row.</param>
		/// <param name="x1">The end's column.</param>
		/// <param name="y1">The end's row.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawLine(int x0, int y0, int x1, int y1, Pixel color, Draw flags = default)
		{
			Native.sr_draw_line(live, (ushort)flags, Library.Short(x0, nameof(x0)), Library.Short(y0, nameof(y0)), Library.Short(x1, nameof(x1)), Library.Short(y1, nameof(y1)), color);
		}

		/// <summary>Draws a horizontal line, from column x0 to column x1, both included, in either order.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x0">The start's column.</param>
		/// <param name="y0">The row.</param>
		/// <param name="x1">The end's column.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawLineHorizontal(int x0, int y0, int x1, Pixel color, Draw flags = default)
		{
			Native.sr_draw_line_horizontal(live, (ushort)flags, Library.Short(x0, nameof(x0)), Library.Short(y0, nameof(y0)), Library.Short(x1, nameof(x1)), color);
		}

		/// <summary>Draws a vertical line, from row y0 to row y1, both included, in either order.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x0">The column.</param>
		/// <param name="y0">The start's row.</param>
		/// <param name="y1">The end's row.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawLineVertical(int x0, int y0, int y1, Pixel color, Draw flags = default)
		{
			Native.sr_draw_line_vertical(live, (ushort)flags, Library.Short(x0, nameof(x0)), Library.Short(y0, nameof(y0)), Library.Short(y1, nameof(y1)), color);
		}

		/// <summary>Draws a rect's outline on the rect's outermost pixels, args.thickness pixels wide: a thickness of
		/// half the rect's shorter side or more fills it. A rect with a width or height of 0 or less draws
		/// nothing.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="color">The colour: the outline calls' last positional argument.</param>
		/// <param name="thickness">The outline's width in pixels, in from the shape's edge.</param>
		public readonly void DrawRect(int x, int y, int w, int h, Pixel color, int thickness = 0, Draw flags = default)
		{
			var args = new Native.sr_draw_outline_args_t { color = color, thickness = Library.Short(thickness, nameof(thickness)) };
			Native.sr_draw_rect_with_args(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), &args);
		}

		/// <summary>Fills a rect with a colour: columns x to x + w - 1 and rows y to y + h - 1. A rect with a width or
		/// height of 0 or less draws nothing.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="color">The colour.</param>
		public readonly void FillRect(int x, int y, int w, int h, Pixel color, Draw flags = default)
		{
			Native.sr_fill_rect(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), color);
		}

		/// <summary>Fills a rect with a gradient between colours at its four corners. Where they aren't opaque, the
		/// gradient is blended over what is there. Gradients and blends are dithered (SR_DITHER); one opaque colour at
		/// all four corners is a plain Backbuffer.FillRect().</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="tl">The top-left colour.</param>
		/// <param name="tr">The top-right colour.</param>
		/// <param name="bl">The bottom-left colour.</param>
		/// <param name="br">The bottom-right colour.</param>
		public readonly void FillRectMultiColor(int x, int y, int w, int h, UnityEngine.Color32 tl, UnityEngine.Color32 tr, UnityEngine.Color32 bl, UnityEngine.Color32 br, Draw flags = default)
		{
			Native.sr_fill_rect_multi_color(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), Library.Argb(tl), Library.Argb(tr), Library.Argb(bl), Library.Argb(br));
		}

		/// <summary>Draws the outline of the circle or ellipse that fits the rectangle. The outline is args.thickness
		/// pixels wide; a thickness of half the shorter side or more fills the ellipse. With Draw.Antialias, it covers
		/// the band between the ellipse's edge and the ellipse inset by the outline thickness. Both edges of the band are
		/// blended, as in Backbuffer.FillCircle(). Without antialiasing, it covers pixels whose centres lie in that band.
		/// If the rectangle is no more than two pixels across, a one-pixel outline fills it instead.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="color">The colour: the outline calls' last positional argument.</param>
		/// <param name="thickness">The outline's width in pixels, in from the shape's edge.</param>
		public readonly void DrawCircle(int x, int y, int w, int h, Pixel color, int thickness = 0, Draw flags = default)
		{
			var args = new Native.sr_draw_outline_args_t { color = color, thickness = Library.Short(thickness, nameof(thickness)) };
			Native.sr_draw_circle_with_args(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), &args);
		}

		/// <summary>Fills the circle or ellipse that fits the rectangle. With Draw.Antialias, its edge touches the
		/// rectangle's outer sides at the pixels' outer edges, not their centres. Each pixel crossed by the edge is
		/// blended according to how much of it lies inside.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="color">The colour.</param>
		public readonly void FillCircle(int x, int y, int w, int h, Pixel color, Draw flags = default)
		{
			Native.sr_fill_circle(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), color);
		}

		/// <summary>Draws a rounded rectangle's outline, args.thickness pixels wide and inset from its outermost pixels.
		/// The radius is limited to half the shorter side. A radius of 0 or less gives square corners, as in
		/// Backbuffer.DrawRect(). The inner and outer corners share a centre; when the outline thickness reaches the
		/// radius, the inner corners are square. With Draw.Antialias, both edges of the outline band are blended,
		/// following Backbuffer.FillRectRounded(). Without antialiasing, the outline covers pixels whose centres lie in
		/// the band. A thickness of half the shorter side or more fills the rectangle.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="radius">The corners' radius, at the outside edge.</param>
		/// <param name="color">The colour: the outline calls' last positional argument.</param>
		/// <param name="thickness">The outline's width in pixels, in from the shape's edge.</param>
		public readonly void DrawRectRounded(int x, int y, int w, int h, int radius, Pixel color, int thickness = 0, Draw flags = default)
		{
			var args = new Native.sr_draw_outline_args_t { color = color, thickness = Library.Short(thickness, nameof(thickness)) };
			Native.sr_draw_rect_rounded_with_args(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), Library.Short(radius, nameof(radius)), &args);
		}

		/// <summary>Fills a rounded rectangle. The radius is limited to half the shorter side; a radius of 0 or less
		/// gives square corners. With Draw.Antialias, each corner follows a quarter-circle whose radius reaches the
		/// pixels' outer edges. Pixels crossed by the curve are blended.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width.</param>
		/// <param name="h">The rect's height.</param>
		/// <param name="radius">The corners' radius.</param>
		/// <param name="color">The colour.</param>
		public readonly void FillRectRounded(int x, int y, int w, int h, int radius, Pixel color, Draw flags = default)
		{
			Native.sr_fill_rect_rounded(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), Library.Short(radius, nameof(radius)), color);
		}

		/// <summary>Draws the part of a circle's outline between two angles. The circle is 2 * radius + 1 pixels across;
		/// its outline width is args.thickness. Angles are in degrees: 0 points right, and angles increase clockwise on
		/// screen because y points down. The arc runs clockwise from aMin to aMax, modulo 360, so it can cross 0. Equal
		/// angles draw the whole circle. Its ends are cut along lines from the centre pixel's centre to each angle, as
		/// for Backbuffer.FillArc().</summary>
		/// <remarks><para>Without Draw.Antialias, a one-pixel arc covers the same pixels as Backbuffer.FillArc(), so arcs
		/// sharing an angle draw each pixel once. With antialiasing, its sides and ends are blended. A thicker,
		/// non-antialiased arc covers pixels whose centres lie in the band blended by Draw.Antialias. Radii over 16383
		/// are drawn as one-pixel polylines.</para></remarks>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="cx">The centre's column.</param>
		/// <param name="cy">The centre's row.</param>
		/// <param name="radius">The radius in pixels; 0 or less draws nothing. The circle's box, cx and cy plus and minus
		/// radius, must fit in int16_t.</param>
		/// <param name="aMin">The start angle in degrees.</param>
		/// <param name="aMax">The end angle in degrees.</param>
		/// <param name="color">The colour: the outline calls' last positional argument.</param>
		/// <param name="thickness">The outline's width in pixels, in from the shape's edge.</param>
		public readonly void DrawArc(int cx, int cy, int radius, Fixed aMin, Fixed aMax, Pixel color, int thickness = 0, Draw flags = default)
		{
			var args = new Native.sr_draw_outline_args_t { color = color, thickness = Library.Short(thickness, nameof(thickness)) };
			Native.sr_draw_arc_with_args(live, (ushort)flags, Library.Short(cx, nameof(cx)), Library.Short(cy, nameof(cy)), Library.Short(radius, nameof(radius)), aMin, aMax, &args);
		}

		/// <summary>Draws a sector's outline: the arc from Backbuffer.DrawArc(), plus lines from the centre to both arc
		/// ends. Draw.Antialias also antialiases these lines. Equal angles draw the whole circle and one line from the
		/// centre to aMin.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="cx">The centre's column.</param>
		/// <param name="cy">The centre's row.</param>
		/// <param name="radius">The radius in pixels; 0 or less draws nothing. The circle's box, cx and cy plus and minus
		/// radius, must fit in int16_t.</param>
		/// <param name="aMin">The start angle in degrees.</param>
		/// <param name="aMax">The end angle in degrees.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawArcClosed(int cx, int cy, int radius, Fixed aMin, Fixed aMax, Pixel color, Draw flags = default)
		{
			Native.sr_draw_arc_closed(live, (ushort)flags, Library.Short(cx, nameof(cx)), Library.Short(cy, nameof(cy)), Library.Short(radius, nameof(radius)), aMin, aMax, color);
		}

		/// <summary>Fills a sector of a circle, with the angles of Backbuffer.DrawArc(): the part of
		/// Backbuffer.FillCircle()'s circle, 2 * radius + 1 pixels across, between the angles, with its sides from the
		/// centre of the centre pixel. Equal angles fill the whole circle. Without Draw.Antialias, sectors that share an
		/// angle fill each pixel once; with it, every pixel an edge crosses is blended. A radius over 16383 is filled as
		/// a polygon, aliased.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="cx">The centre's column.</param>
		/// <param name="cy">The centre's row.</param>
		/// <param name="radius">The radius in pixels; 0 or less draws nothing. The circle's box, cx and cy plus and minus
		/// radius, must fit in int16_t.</param>
		/// <param name="aMin">The start angle in degrees.</param>
		/// <param name="aMax">The end angle in degrees.</param>
		/// <param name="color">The colour.</param>
		public readonly void FillArc(int cx, int cy, int radius, Fixed aMin, Fixed aMax, Pixel color, Draw flags = default)
		{
			Native.sr_fill_arc(live, (ushort)flags, Library.Short(cx, nameof(cx)), Library.Short(cy, nameof(cy)), Library.Short(radius, nameof(radius)), aMin, aMax, color);
		}

		/// <summary>Draws a triangle's outline, one pixel wide: three lines as Backbuffer.DrawLine() draws them, so
		/// antialiased with Draw.Antialias, the corners solid.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x0">The first corner's column.</param>
		/// <param name="y0">The first corner's row.</param>
		/// <param name="x1">The second corner's column.</param>
		/// <param name="y1">The second corner's row.</param>
		/// <param name="x2">The third corner's column.</param>
		/// <param name="y2">The third corner's row.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Pixel color, Draw flags = default)
		{
			Native.sr_draw_triangle(live, (ushort)flags, Library.Short(x0, nameof(x0)), Library.Short(y0, nameof(y0)), Library.Short(x1, nameof(x1)), Library.Short(y1, nameof(y1)), Library.Short(x2, nameof(x2)), Library.Short(y2, nameof(y2)), color);
		}

		/// <summary>Fills a triangle, in either winding. Pixel centres on its left and top edges are inside and those on
		/// its right and bottom edges outside, so triangles that share an edge fill each pixel once.</summary>
		/// <remarks><para>With Draw.Antialias a corner (x, y) is the top-left corner of pixel (x, y), and each pixel is
		/// blended with the colour by how much of it the triangle covers. A rect's corners cover the same pixels as
		/// without. Triangles that share an edge each blend the pixels along it, so the background shows faintly through:
		/// fill a shape made of them as one polygon.</para></remarks>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x0">The first corner's column.</param>
		/// <param name="y0">The first corner's row.</param>
		/// <param name="x1">The second corner's column.</param>
		/// <param name="y1">The second corner's row.</param>
		/// <param name="x2">The third corner's column.</param>
		/// <param name="y2">The third corner's row.</param>
		/// <param name="color">The colour.</param>
		public readonly void FillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Pixel color, Draw flags = default)
		{
			Native.sr_fill_triangle(live, (ushort)flags, Library.Short(x0, nameof(x0)), Library.Short(y0, nameof(y0)), Library.Short(x1, nameof(x1)), Library.Short(y1, nameof(y1)), Library.Short(x2, nameof(x2)), Library.Short(y2, nameof(y2)), color);
		}

		/// <summary>Draws a cubic Bezier curve from (x0, y0) to (x3, y3), pulled towards (x1, y1) and (x2, y2), as a
		/// polyline of 25 points (Backbuffer.DrawPolyline()).</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="x0">The start's column.</param>
		/// <param name="y0">The start's row.</param>
		/// <param name="x1">The first control point's column.</param>
		/// <param name="y1">The first control point's row.</param>
		/// <param name="x2">The second control point's column.</param>
		/// <param name="y2">The second control point's row.</param>
		/// <param name="x3">The end's column.</param>
		/// <param name="y3">The end's row.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawCurve(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3, Pixel color, Draw flags = default)
		{
			Native.sr_draw_curve(live, (ushort)flags, Library.Short(x0, nameof(x0)), Library.Short(y0, nameof(y0)), Library.Short(x1, nameof(x1)), Library.Short(y1, nameof(y1)), Library.Short(x2, nameof(x2)), Library.Short(y2, nameof(y2)), Library.Short(x3, nameof(x3)), Library.Short(y3, nameof(y3)), color);
		}

		/// <summary>Draws lines between consecutive points, as Backbuffer.DrawLine() does. With Draw.Antialias, the
		/// shared endpoints are drawn solid.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="coords">The points, as x0, y0, x1, y1 and so on.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawPolyline(ReadOnlySpan<Point> coords, Pixel color, Draw flags = default)
		{
			fixed (Point* coordsPointer = coords)
			{
				Native.sr_draw_polyline(live, (ushort)flags, (short*)coordsPointer, Library.Ushort(coords.Length * 2, nameof(coords)), color);
			}
		}

		/// <summary>Draws a polygon's outline: Backbuffer.DrawPolyline() plus a line from the last point back to the
		/// first.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="coords">The points, as x0, y0, x1, y1 and so on.</param>
		/// <param name="color">The colour.</param>
		public readonly void DrawPolygon(ReadOnlySpan<Point> coords, Pixel color, Draw flags = default)
		{
			fixed (Point* coordsPointer = coords)
			{
				Native.sr_draw_polygon(live, (ushort)flags, (short*)coordsPointer, Library.Ushort(coords.Length * 2, nameof(coords)), color);
			}
		}

		/// <summary>Fills a polygon, which can be concave or cross itself, by the even-odd rule. Its edges are filled as
		/// Backbuffer.FillTriangle() fills them: pixel centres on its left and top edges are inside. With Draw.Antialias
		/// they are antialiased as Backbuffer.FillTriangle()'s are, exactly except in the pixels where two edges
		/// cross.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="coords">The points, as x0, y0, x1, y1 and so on.</param>
		/// <param name="color">The colour.</param>
		public readonly void FillPolygon(ReadOnlySpan<Point> coords, Pixel color, Draw flags = default)
		{
			fixed (Point* coordsPointer = coords)
			{
				Native.sr_fill_polygon(live, (ushort)flags, (short*)coordsPointer, Library.Ushort(coords.Length * 2, nameof(coords)), color);
			}
		}

		/// <summary>Draws the part of an image inside its scissor, scaled to fill a rectangle. By default, scaling
		/// samples the nearest pixel. With Draw.Bilinear, a pixmap's four nearest pixels are blended. Pixels in a keyed
		/// pixmap that match its key (BackbufferType.Keyed) are not drawn; during bilinear scaling they blend with the
		/// existing backbuffer colour, smoothing the image's outline. Blending is dithered when SR_DITHER is
		/// enabled.</summary>
		/// <remarks><para>Alpha-pixmap texels (BackbufferType.Alpha) blend over the backbuffer according to their alpha
		/// (sr_alpha_texel_t); SR_DITHER also dithers the blend weights. With Draw.Bilinear, the colours and alphas of
		/// the four nearest texels are blended before the result is composited over the backbuffer. A bitmap's set bits
		/// are drawn in the given colour; its clear bits are skipped.</para></remarks>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Bilinear).</param>
		/// <param name="x">The rect's left column.</param>
		/// <param name="y">The rect's top row.</param>
		/// <param name="w">The rect's width; 0 or less draws nothing.</param>
		/// <param name="h">The rect's height; 0 or less draws nothing.</param>
		/// <param name="image">The image: a pixmap or a bitmap. A pixmap must not share pixels with the
		/// backbuffer.</param>
		/// <param name="color">The colour of a bitmap's set bits.</param>
		public readonly void DrawImage(int x, int y, int w, int h, Backbuffer image, Pixel color, Draw flags = default)
		{
			Native.sr_draw_image(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), image.live, color);
		}

		/// <summary>Draws a sprite-sheet frame with its top-left corner at (x, y), as Backbuffer.DrawImage() would draw
		/// an image cropped to that frame. Keyed pixels and clear bits in bitmaps are skipped; alpha pixmaps are blended.
		/// Scaling samples the nearest pixel, or blends the four nearest with Draw.Bilinear, without reading outside the
		/// frame. Flip.X and Flip.Y mirror the frame at no extra cost. The image's scissor is ignored unless the sheet
		/// contains a single frame. If the sheet has a frame table (SpriteSheet.frames), the position and the size are
		/// those of the whole frame, and only the pixels in the frame's rectangle are drawn.</summary>
		/// <param name="flip">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flip
		/// (Draw.Bilinear).</param>
		/// <param name="x">The left column.</param>
		/// <param name="y">The top row.</param>
		/// <param name="sheet">The sprite sheet. Only read by this call: it can change after it. Its image, as
		/// Backbuffer.DrawImage()'s, must not share pixels with the backbuffer.</param>
		/// <param name="frame">The frame.</param>
		/// <param name="w">The width to draw it at, or 0 for the frame's.</param>
		/// <param name="h">The height to draw it at, or 0 for the frame's.</param>
		/// <param name="flip">Flip.X and Flip.Y, or 0.</param>
		/// <param name="color">The colour of a bitmap's set bits.</param>
		public readonly void DrawSprite(int x, int y, Ref<SpriteSheet> sheet, uint frame, int w = 0, int h = 0, Flip flip = default, Pixel color = default, Draw flags = default)
		{
			var args = new Native.sr_draw_sprite_args_t { frame = frame, w = Library.Short(w, nameof(w)), h = Library.Short(h, nameof(h)), flags = flip, color = color };
			Native.sr_draw_sprite_with_args(live, (ushort)flags, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), sheet.Live(nameof(sheet)), &args);
		}

		/// <summary>Draws text in a font. The pen starts at (x, y), on the baseline of the first line, so the text's
		/// layout box (Font.TextSize()) has its top-left corner at (x, y - font.baseline). Each '\n' starts a new line
		/// font.yAdvance below, back at x.</summary>
		/// <param name="flags">The clip mask (0, or see Backbuffer.ScissorCheckRect()) with any draw flags
		/// (Draw.Antialias).</param>
		/// <param name="text">The text.</param>
		/// <param name="x">Where the text starts: its layout box's left column.</param>
		/// <param name="y">The first line's baseline: font.baseline rows below the box's top.</param>
		/// <param name="w">A width to clip the text to, from the box's left edge; 0 for none.</param>
		/// <param name="h">A height to clip the text to, from the box's top edge; 0 for none.</param>
		/// <param name="font">The font.</param>
		/// <param name="color">The colour of a bitmap font's glyphs.</param>
		public readonly void DrawText(ReadOnlySpan<char> text, int x, int y, Ref<Font> font, Pixel color, int w = 0, int h = 0, Draw flags = default)
		{
			Span<byte> textBytes = text.Length <= Library.StackSize ? stackalloc byte[Library.StackSize] : new byte[text.Length];
			Library.Latin1(text, textBytes);
			fixed (byte* textPointer = textBytes)
			{
				Native.sr_draw_text(live, (ushort)flags, (uint)text.Length, textPointer, Library.Short(x, nameof(x)), Library.Short(y, nameof(y)), Library.Short(w, nameof(w)), Library.Short(h, nameof(h)), font.Live(nameof(font)), color);
			}
		}

		/// <summary>Starts a 3D frame. It clears the backbuffer within its scissor to a colour or image, and clears the
		/// z-buffer (if provided) as ZBuffer.Clear() does, or initialises it from another z-buffer's depth. On a display
		/// backbuffer, the clear is deferred with subsequent mesh draws that use the same z-buffer and scissor
		/// (Backbuffer.DrawMesh()). Like those draws, it can be called before Native.sr_display_wait(); it writes no
		/// pixels until drawing begins. Meshes already deferred are drawn first.</summary>
		/// <remarks><para>- Keep the image and source depth unchanged until the frame is drawn, or until it is presented
		/// when using a display backbuffer. A banded display redraws a band if either changes (Backbuffer.version,
		/// ZBuffer.version), as it does for any drawn image.</para><para>- An image that differs in size from the
		/// backbuffer is stretched over the whole backbuffer, not just the scissor; the scissor clips it. Depth is never
		/// scaled.</para><para>- Source depth is copied lazily: each part is copied when depth is first tested or written
		/// there, so the cost is proportional to the area drawn. A subsequent clear on a banded display copies the entire
		/// source.</para><para>- A frame can be cleared more than once, each clear starting another pass.</para><para>-
		/// Backbuffer.Clear()'s zBufferOnly clears the whole z-buffer, regardless of the scissor, but leaves the image
		/// unchanged. Use it to draw a weapon or 3D HUD over the world, or the world over a 2D background. It does
		/// nothing without a z-buffer. On a display backbuffer, it is deferred between the mesh draws before and after
		/// it; Native.sr_display_wait() still prepares those meshes together. Previously deferred meshes are drawn before
		/// the clear only if they use a different z-buffer or scissor. The resulting pixels match those drawn to a
		/// pixmap.</para></remarks>
		/// <param name="zBuffer">The z-buffer (ZBuffer), or null for none.</param>
		/// <param name="color">The clear colour, used where there is no image or where a keyed image's key shows
		/// through.</param>
		/// <param name="image">Optional pixmap, drawn over the clear colour as Backbuffer.DrawImage() does. Keyed pixels
		/// show through. If it matches the backbuffer size, pixels within its scissor map directly to the same backbuffer
		/// pixels. Otherwise, its scissored area is stretched across the whole backbuffer using nearest-pixel
		/// sampling.</param>
		/// <param name="depth">Optional z-buffer, the same size as the target and cleared to far with the same
		/// projection. Its depths are copied lazily into the target z-buffer; null means far depth.</param>
		/// <param name="zBufferOnly">Clear only the target z-buffer to far, leaving pixels unchanged, so the next pass
		/// draws over existing content. The colour is ignored; image and depth must be null. False by default; clears
		/// both colour and depth.</param>
		public readonly void Clear(ZBuffer zBuffer, Pixel color, Backbuffer image = default, ZBuffer depth = default, bool zBufferOnly = false)
		{
			var args = new Native.sr_3d_clear_args_t { color = color, image = image.liveOrNull, depth = depth.liveOrNull, z_buffer_only = zBufferOnly };
			Native.sr_3d_clear_with_args(live, zBuffer.liveOrNull, &args);
		}

		/// <summary>Draws a mesh placed in the world by a model transform, as seen by the camera. Its materials determine
		/// how it is culled, lit, clipped, depth-tested and textured.</summary>
		/// <remarks><para>- A mesh whose bounding box is wholly behind the near plane or beyond a side of the scissor is
		/// rejected before any position is transformed.</para><para>- Triangles are clipped against the near plane, but
		/// not the far plane. Clipping is expensive: about 50 microseconds on the ESP32, compared with a few microseconds
		/// for an unclipped triangle.</para><para>- Meshes drawn into the same z-buffer between clears are depth tested
		/// against each other, except where a material turns depth testing or writing off (Material.compositing). Without
		/// a z-buffer, nothing is depth tested: draw what is further away first.</para><para>- Normals are transformed
		/// correctly under both uniform and non-uniform scale. A mesh whose materials all use TextureBlend.Replace,
		/// Shading.Flat or Compositing.ColorWriteOff needs no vertex normals.</para><para>- Backbuffer.DrawMesh()'s
		/// material draws every submesh with one material in place of its own, such as a Compositing.ColorWriteOff one
		/// for a depth pre-pass.</para><para>- Backbuffer.DrawMesh()'s materials draws single submeshes with other
		/// materials, such as one whose texture scrolls. A replacement that blends (Material.Blends()) is still drawn in
		/// call order, so draw it after what is behind it. The mesh needs the normals and texture coordinates that the
		/// replacement uses. The call copies the materials that it draws with, into memory that is allocated as the
		/// scratch memory is, grows to the most that one frame needs and is never freed.</para><para>-
		/// Backbuffer.DrawMesh()'s submeshes draws some of the submeshes, such as a car's body before what is behind its
		/// windows, then the windows. Each call transforms every vertex in the mesh, unless they are prepared together on
		/// threads, as TriangleList.PrepareMeshes() shares that work, with Backbuffer.DrawMesh()'s materials
		/// too.</para><para>- The function is not re-entrant. It keeps scratch memory for transformed positions and
		/// normals, allocated from the display's allocator or, without a display, the z-buffer's. This memory grows to
		/// fit the largest mesh drawn and is never freed. If it cannot grow, nothing is drawn. A pixmap with neither a
		/// display nor a z-buffer has no allocator for this memory.</para><para>- On a display backbuffer, mesh draws are
		/// deferred. Calls made in sequence with the same z-buffer, scissor and thread settings are batched together
		/// after a clear using that z-buffer; the clear need not use the same scissor. Their cameras and lights may
		/// differ and are copied. The batch is drawn when another operation draws to the backbuffer, when ZBuffer.Clear()
		/// clears its z-buffer, or when the frame is presented. You can therefore call this function before
		/// Native.sr_display_wait(), as no pixels are written until drawing begins. Unless the display is banded,
		/// Native.sr_display_wait() prepares the batch before waiting, while the previous frame is being sent. Meshes
		/// with the same camera and light are prepared together, as with TriangleList.PrepareMeshes(). Drawing 2D between
		/// meshes is more expensive than drawing it after them. The pixels are the same as when each mesh is drawn
		/// immediately. Keep the meshes, z-buffer, materials and textures unchanged until presentation, except for the
		/// materials given in Backbuffer.DrawMesh()'s materials, which are copied.</para><para>- On a banded display,
		/// mesh draws are recorded, and Native.sr_display_present() prepares and draws them. A band is drawn and sent
		/// again only if something that can draw in it has changed since the last frame, so a mesh that stands still
		/// costs little while nothing else moves in its bands. A mesh can draw in the rows that its bounding box covers
		/// on the screen (Mesh.positionsExtents), or in every row if it has no bounding box. Call
		/// Native.sr_3d_mesh_identify() after changing a mesh's arrays.</para><para>- On a display backbuffer, or when
		/// threads are used, triangle data is stored in separately allocated memory, like the scratch data. It is
		/// allocated on the first such call, grows to the largest frame's needs and is never freed, as is the storage for
		/// deferred meshes. If it cannot grow, meshes are drawn immediately. On a banded display, they are recorded and
		/// transformed again in every band their bounding boxes intersect.</para><para>- With threads
		/// (Backbuffer.DrawMesh()'s run or the display's), meshes are prepared as in TriangleList.PrepareMeshes(), with
		/// large meshes split between threads. Threads then draw their share of each row band. The pixels are the same
		/// regardless of thread count.</para></remarks>
		/// <param name="zBuffer">The z-buffer (ZBuffer), the backbuffer's size, or null for none.</param>
		/// <param name="camera">The camera (Camera), placed in the world by its transform.</param>
		/// <param name="lighting">The lights (Lighting), placed in the world by their transforms, or null when backbuffer
		/// is null.</param>
		/// <param name="mesh">The mesh (Mesh).</param>
		/// <param name="pose">An animated mesh's pose (Pose), the blend of key frames to draw; or null for its first
		/// frame, and for a mesh that isn't animated.</param>
		/// <param name="model">The mesh's model transform, from model space to world space.</param>
		/// <param name="material">The material to draw every submesh with in place of its own, such as a
		/// Compositing.ColorWriteOff one for a depth pre-pass, or null for their own. Submeshes without a material are
		/// still skipped.</param>
		/// <param name="materials">Materials to draw single submeshes with in place of their own: an array of
		/// Mesh.submeshesCount pointers, each null for the submesh's own. Or null, the default, for every submesh's own.
		/// The array and the materials are copied, so both can change once the call returns. The materials' textures are
		/// not copied. Ignored if material is given. Submeshes without a material are still skipped.</param>
		/// <param name="fog">The fog to draw it in (Fog), or null for none. Like the material, it must stay as it is
		/// until the mesh is drawn: into a display's backbuffer, until the frame is presented.</param>
		/// <param name="fade">How far the mesh is faded out, every material's colour and opacity scaled together by 1 -
		/// fade: 0, the default, for not at all, to 1 for invisible, which draws nothing, depth included. A faded mesh
		/// blends over what is behind it (see Material).</param>
		/// <param name="submeshes">Which submeshes to draw, a bit each: bit i for submesh i. 0, the default, draws them
		/// all. Bits past the mesh's last submesh draw nothing.</param>
		public readonly void DrawMesh(ZBuffer zBuffer, in Camera camera, Lighting? lighting, Ref<Mesh> mesh, Pose? pose, in Transform model, Material? material = null, ReadOnlySpan<Ref<Material>> materials = default, Fog? fog = null, Fixed fade = default, uint submeshes = 0)
		{
			Lighting lightingValue = lighting.GetValueOrDefault();
			Pose poseValue = pose.GetValueOrDefault();
			Material materialValue = material.GetValueOrDefault();
			Library.AtLeast(materials.Length, mesh.value.submeshesCount, nameof(materials));
			Fog fogValue = fog.GetValueOrDefault();
			fixed (Camera* cameraPointer = &camera)
			fixed (Transform* modelPointer = &model)
			fixed (Ref<Material>* materialsPointer = materials)
			{
				var args = new Native.sr_3d_draw_mesh_args_t { model = modelPointer, material = material.HasValue ? &materialValue : null, materials = (Material**)materialsPointer, fog = fog.HasValue ? &fogValue : null, fade = fade, submeshes = submeshes };
				Native.sr_3d_draw_mesh_with_args(live, zBuffer.liveOrNull, cameraPointer, lighting.HasValue ? &lightingValue : null, mesh.Live(nameof(mesh)), pose.HasValue ? &poseValue : null, &args);
			}
		}

		/// <summary>Draws sprites from the camera's viewpoint, in the given order. Each sprite is depth-tested at its
		/// position's depth, according to its compositing settings.</summary>
		/// <remarks><para>- For a sprite with a size in world units, the pixel width is its width, times its instance's
		/// scale, multiplied by camera.x_scale * camera.half_width / -z; the height is calculated in the same way using
		/// y_scale and half_height. A sprite without one is drawn at its frame's pixel size. Its corner is aligned to a
		/// whole pixel, so its columns do not flicker as it moves. Scaling uses the nearest pixel.</para><para>- A sprite
		/// is dropped if its position is nearer than the near plane or its rectangle misses the scissor. Sprites are not
		/// rotated within the screen.</para><para>- On a display backbuffer, sprites are deferred with mesh draws, in
		/// call order, and prepared when those are: during Native.sr_display_wait(), or as a banded display presents the
		/// frame. The sprite instances are copied, but their sheets, the sheets' tables, images and the z-buffer must
		/// remain unchanged until presentation. Sprite storage uses the same memory as Backbuffer.DrawMesh(); if that
		/// memory cannot grow, sprites are drawn immediately.</para></remarks>
		/// <param name="zBuffer">The z-buffer (ZBuffer), the backbuffer's size, or null for none.</param>
		/// <param name="camera">The camera (Camera), placed in the world by its transform.</param>
		/// <param name="sprites">The sprites and their positions, in the order to draw them.</param>
		/// <param name="fog">The fog to draw them in (Fog), or null for none, as Backbuffer.DrawMesh()'s fog.</param>
		public readonly void DrawSprites(ZBuffer zBuffer, in Camera camera, ReadOnlySpan<SpriteInstance> sprites, Fog? fog = null)
		{
			Fog fogValue = fog.GetValueOrDefault();
			fixed (Camera* cameraPointer = &camera)
			fixed (SpriteInstance* spritesPointer = sprites)
			{
				var args = new Native.sr_3d_draw_sprites_args_t { count = (uint)sprites.Length, fog = fog.HasValue ? &fogValue : null };
				Native.sr_3d_draw_sprites_with_args(live, zBuffer.liveOrNull, cameraPointer, spritesPointer, &args);
			}
		}
	}

	/// <summary>@defgroup sr_3d_z_buffer Z-buffer The depth of each pixel, for drawing meshes in any order.
	/// @{</summary>
	public unsafe partial struct ZBuffer : IDisposable, IEquatable<ZBuffer>
	{
		/// <summary>What it is in C, for Native's functions.</summary>
		public Native.sr_3d_z_buffer_t* native;

		/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>
		public static ZBuffer Of(Native.sr_3d_z_buffer_t* native) => new () { native = native };

		/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>
		public readonly bool exists => native != null;

		internal readonly Native.sr_3d_z_buffer_t* live => Library.Live(native, "ZBuffer");
		internal readonly Native.sr_3d_z_buffer_t* liveOrNull => native == null ? null : live;

		public readonly bool Equals(ZBuffer other) => native == other.native;
		public override readonly bool Equals(object other) => other is ZBuffer same && Equals(same);
		public override readonly int GetHashCode() => ((IntPtr)native).GetHashCode();
		public static bool operator ==(ZBuffer a, ZBuffer b) => a.Equals(b);
		public static bool operator !=(ZBuffer a, ZBuffer b) => !a.Equals(b);

		/// <summary>The width in pixels: the backbuffer's.</summary>
		public readonly int width => live->width;

		/// <summary>The height in pixels.</summary>
		public readonly int height => live->height;

		/// <summary>Creates a z-buffer, cleared.</summary>
		/// <param name="width">The width in pixels, at most 16383: the backbuffer's it is drawn with.</param>
		/// <param name="height">The height in pixels: the backbuffer's it is drawn with.</param>
		public ZBuffer(int width, int height)
		{
			native = Library.Created(Native.sr_3d_z_buffer_create(Library.Ushort(width, nameof(width)), Library.Ushort(height, nameof(height))), "ZBuffer");
		}

		/// <summary>Destroys a z-buffer.</summary>
		public void Dispose()
		{
			var disposed = native;
			native = null;
			if (!Library.Disposing(disposed, "ZBuffer")) { return; }
			try { Native.sr_unity_draw_queued(); }
			finally { Native.sr_3d_z_buffer_destroy(disposed); }
		}

		/// <summary>Clears a z-buffer to the far value, lazily: it only resets which parts of it have been cleared. Call
		/// it once a frame, before drawing, or call Backbuffer.Clear(), which clears the backbuffer too. A frame whose
		/// materials neither test nor write depth can skip it. The meshes deferred into a display's backbuffer with this
		/// z-buffer are drawn first.</summary>
		/// <remarks><para>It can be called between two passes of a frame, and the second is then drawn over the first.
		/// Backbuffer.Clear() with Backbuffer.Clear()'s zBufferOnly gives the same pixels and leaves the meshes of both
		/// passes deferred, for Native.sr_display_wait() to prepare together.</para><para>A banded display draws its
		/// frame when it is presented, so until then a z-buffer its frame uses can't be used to draw into another
		/// backbuffer.</para></remarks>
		public readonly void Clear()
		{
			Native.sr_3d_z_buffer_clear(live);
		}
	}

	/// <summary>The nodes of a scene as a game changes them: see new World(...). The fields from camera to clear are
	/// the caller's to change, and are set from the scene to begin with. The others are to read, or the
	/// library's.</summary>
	public unsafe partial struct World : IDisposable, IEquatable<World>
	{
		/// <summary>What it is in C, for Native's functions.</summary>
		public Native.sr_3d_world_t* native;

		/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>
		public static World Of(Native.sr_3d_world_t* native) => new () { native = native };

		/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>
		public readonly bool exists => native != null;

		internal readonly Native.sr_3d_world_t* live => Library.Live(native, "World");
		internal readonly Native.sr_3d_world_t* liveOrNull => native == null ? null : live;

		public readonly bool Equals(World other) => native == other.native;
		public override readonly bool Equals(object other) => other is World same && Equals(same);
		public override readonly int GetHashCode() => ((IntPtr)native).GetHashCode();
		public static bool operator ==(World a, World b) => a.Equals(b);
		public static bool operator !=(World a, World b) => !a.Equals(b);

		/// <summary>The camera node that it is drawn through, or default.</summary>
		public readonly Node camera
		{
			get => new Node(this, live->camera);
			set => live->camera = value.HandleIn(this);
		}

		/// <summary>Every mesh's and sprite's fog, or null for none.</summary>
		public readonly ref Ref<Fog> fog => ref live->fog;

		/// <summary>Drawn behind everything, or null for none.</summary>
		public readonly ref Backbuffer backgroundImage => ref live->background_image;

		/// <summary>The background's red, green and blue, each 0 to 255.</summary>
		public readonly ref ColorRGB backgroundColor => ref live->background_color;

		/// <summary>What a frame clears first: SceneClear.None (0) to SceneClear.Color.</summary>
		public readonly ref SceneClear clear => ref live->clear;

		/// <summary>The node that every other is under, a group: the environment's instance.</summary>
		public readonly Node root => new Node(this, live->root);

		/// <summary>The camera that the last draw drew through.</summary>
		public readonly ref readonly Camera drawnCamera => ref live->drawn_camera;

		/// <summary>Makes a world, with the scene's camera, fog, background and clear. Its root is an instance of the
		/// scene's environment, as World.Instantiate() makes one.</summary>
		/// <param name="scene">The scene, whose environment, fog and background image must stay valid while the world
		/// uses them. null, or a scene with no environment, gives a root with nothing under it. null also gives no
		/// camera, fog or background, with nothing cleared.</param>
		public World(Ref<Scene> scene)
		{
			native = Library.Created(Native.sr_3d_world_create(scene.pointer), "World");
		}

		/// <summary>Destroys a world and frees its memory. Its handles and the pointers to its nodes, animators and
		/// nodes' own materials, lights and cameras can't be used after it.</summary>
		public void Dispose()
		{
			var disposed = native;
			native = null;
			if (!Library.Disposing(disposed, "World")) { return; }
			try { Native.sr_unity_draw_queued(); }
			finally { Native.sr_3d_world_destroy(disposed); }
		}

		/// <summary>Makes an instance of a prefab: a group at the identity, with the prefab's roots as its children in
		/// the prefab's order. The group places, hides, fades or removes the whole instance.</summary>
		/// <remarks><para>Each node that animations with clips, their own or a mesh's, are played on gets an animator, as
		/// does the group. The animator plays their first clip from the start. The nodes begin as that clip's first frame
		/// has them. Each material, light and camera that those animations change is copied for its node
		/// (Node.UnshareMaterial()). Each particle node gets a particle system, with no particles until World.Advance().
		/// It allocates only when the world has no run of free nodes long enough for the prefab's and one more, or too
		/// few free animators, copies or particle systems with room enough.</para></remarks>
		/// <param name="prefab">The prefab, which must stay valid while the world has nodes of it.</param>
		/// <param name="parent">The node to put the instance under, as its first child.</param>
		/// <returns>The group's handle, or default with the world as it was if an allocation fails or the world would
		/// have more than about 65500 nodes or copies.</returns>
		public readonly Node Instantiate(Ref<Prefab> prefab, Node parent = default)
		{
			return new Node(this, Native.sr_3d_world_instantiate(live, prefab.Live(nameof(prefab)), ParentHandle(parent)));
		}

		/// <summary>Advances every animator in the world (Animator.Advance()), then writes each clip's current values
		/// into the nodes it animates, then advances the particles. Call it once per frame, before the game makes its own
		/// changes to nodes.</summary>
		/// <remarks><para>- What is written: the properties that the animation has channels for, at every call, whether
		/// or not the animator is paused or has finished. A node's other properties are the caller's alone.</para><para>-
		/// Between key frames positions, rotations, scales, fades and the properties of materials, lights and cameras are
		/// blended, unless their channel has NodeChannelProperty.Stepped. Such channels, visibility, whether a node can
		/// be picked and sprites' frames are held until the next key frame. While one clip blends into another, they keep
		/// the values that they had when the blend began, until it ends. If another clip is played before then, they keep
		/// them until that clip's blend ends.</para><para>- A skin that the animation poses (PrefabNode.animation) takes
		/// its mesh's clip of the same index at the animator's time, and blends from clip to clip as its animator
		/// does.</para><para>- Nodes that were removed are left out. Reparented ones are still animated, in their new
		/// parent's space, for as long as the node that the animation is played on is there.</para><para>- Particles
		/// (NodeParticles) move on as Particles.Advance() does, and are born at their node's place at the time of this
		/// call. If the game moves the node afterwards, the births follow in the next call. Particles stay where they are
		/// in the world when their node moves.</para><para>- A particle node starts at its first call here while it is
		/// visible, with every ancestor visible, and has its burst (NodeParticles.burst) then. An instance can therefore
		/// be placed after it is made. Hiding the node, or an ancestor, removes its particles at the next call, and costs
		/// next to nothing from then on. Showing it starts it again, burst included, so an explosion can be hidden and
		/// shown again rather than made anew.</para><para>It allocates nothing.</para></remarks>
		/// <param name="seconds">The time since the last call, such as a frame's. 0 writes the nodes again, such as after
		/// Animator.Seek().</param>
		public readonly void Advance(Fixed seconds)
		{
			Native.sr_3d_world_advance(live, seconds);
		}

		/// <summary>Draws a world: works out where its nodes are, clears as World.clear says, then draws its meshes,
		/// sprites and particles as Backbuffer.DrawMesh() and Backbuffer.DrawSprites() do, in its fog.</summary>
		/// <remarks><para>- What is drawn: nodes that are visible, with every ancestor visible, whose scope shares a bit
		/// with the camera's. A node fades out by its fade and its ancestors'. At 255 it isn't drawn. A hidden camera can
		/// still be drawn through.</para><para>- What hiding saves: a hidden node isn't drawn, but it can be picked
		/// (World.Pick()), so each draw still works out its transform and its subtree's, and the bones that nodes hang
		/// from. Nodes are pickable to begin with, so a pool of hidden enemies costs this every frame. Clear
		/// Node.pickable as well on the top node of what is out of use, and the draw skips its whole
		/// subtree:</para><para>- Sprites' sizes: a sprite with a size in world units (Sprite.size) is scaled by its node
		/// and the node's ancestors: its width by the length of the node's x axis in the world, and its height by the y
		/// axis's. Turning the node doesn't turn the sprite, and a negative scale doesn't mirror it. A sprite drawn at
		/// its frame's pixel size keeps that size.</para><para>- Particles: a node's particles are drawn together, from
		/// the oldest to the newest, at its place in the order below: their emitter's sprite gives their layer and
		/// whether they blend, and the node's origin their distance. A long trail can therefore be drawn in the wrong
		/// order with a window that it passes. The node's fade and scale apply to them as to a sprite, on top of their
		/// own. That costs a little more than a node at the scale 1 that isn't faded.</para><para>- The camera: the
		/// viewport is the whole backbuffer. A camera node's scale, and its ancestors', doesn't change what it sees but
		/// for where it puts the camera.</para><para>- The lights: each mesh is lit by the visible lights whose scope
		/// shares a bit with its own and with the camera's. The ambient lights are added up. The directional lights come
		/// next, then the omni and spot lights that reach the mesh's bounding box, up to Native.SR_3D_MAX_LIGHTS in all.
		/// A mesh that no light reaches has only its materials' emissive colours.</para><para>- Too many lights: the
		/// directional lights with the lowest indices are kept, and the omni and spot lights that are strongest at the
		/// mesh. Ties go to the lowest index, so that reparenting nodes changes nothing. An omni or spot light that is
		/// kept is dimmed as its strength comes within a quarter of the strongest one left out, down to black where they
		/// are equal, so that no light appears or disappears at once as things move. A mesh among more lights than it can
		/// have is therefore darker than they would make it. A light that is hidden or turns black gives up its place at
		/// once, so where a mesh has too many lights another can then appear. Split a large mesh, such as a floor, so
		/// that each part has the lights near it, or raise Native.SR_3D_MAX_LIGHTS. Within each instance, lights' indices
		/// are in prefab order; the order among instances is unspecified.</para><para>- The order: by layer, lowest first
		/// (Material.layer, Sprite.layer). In a layer what is opaque is drawn first, from front to back, as what is
		/// hidden costs less to draw after what hides it. What blends (Material.Blends()) follows, from back to front. A
		/// mesh whose materials differ in layer, or in whether they blend, is drawn in parts, each in its own place in
		/// the order: a car's body before a tree behind it, then its windows with the tree seen through them. Everything
		/// in a node that fades blends. Distance is along the camera's view to each node's origin, using one depth for
		/// the whole node. Large blended meshes that extend past each other can therefore be drawn in the wrong order.
		/// Ties follow prefab order within an instance; the order among instances and added nodes is
		/// unspecified.</para><para>- Opaque materials without depth: where the z-buffer doesn't settle what shows,
		/// opaque objects aren't sorted by distance, but ordered as ties are. Without a z-buffer, this is so for all of
		/// them: a prefab whose nodes are listed from far to near is drawn that way. With one, it is so for those with a
		/// material or sprite that has Compositing.DepthTestOff, Compositing.DepthWriteOff or Compositing.ColorWriteOff,
		/// which are drawn before the rest of their layer. A sky is therefore behind everything else in its layer. An
		/// overlay needs a higher layer, as do instances and added nodes that must be drawn after others.</para><para>-
		/// The clear: SceneClear.Color starts a frame, with the background image stretched to the whole backbuffer as
		/// Backbuffer.Clear() does, whatever its size. SceneClear.ZBuffer draws the world over what is drawn already,
		/// whatever its depth. SceneClear.None draws it among what is drawn already, by depth.</para><para>- When: into a
		/// display's backbuffer it is deferred as Backbuffer.DrawMesh() is, so it can be called before
		/// Native.sr_display_wait(). Nodes, and their own copies of materials, lights and cameras, can be changed and
		/// removed as soon as it returns. The meshes, sprites, meshes' materials, textures, fog and background image must
		/// stay as they are until the frame is presented.</para><para>It sets Node.world and World.drawnCamera. Objects
		/// not held by the world can be drawn afterwards with that camera, World.fog and the lights that World.Lighting()
		/// gives. The world itself allocates nothing.</para></remarks>
		/// <param name="backbuffer">The target: a pixmap, or a display's backbuffer.</param>
		/// <param name="zBuffer">The z-buffer, the backbuffer's size, or null for none.</param>
		/// <param name="camera">A camera of the caller's own to draw through, which draws nodes of every scope but 0.
		/// null, the default, for the world's camera node.</param>
		public readonly void Draw(Backbuffer backbuffer, ZBuffer zBuffer, Camera? camera = null)
		{
			Camera cameraValue = camera.GetValueOrDefault();
			var args = new Native.sr_3d_world_draw_args_t { z_buffer = zBuffer.liveOrNull, camera = camera.HasValue ? &cameraValue : null };
			Native.sr_3d_world_draw_with_args(live, backbuffer.live, &args);
		}

		/// <summary>Gives the lights that a world's last draw would have lit a mesh with, had it been in the world, to
		/// draw something that isn't:</summary>
		/// <param name="center">The centre in the world of a sphere around the mesh.</param>
		/// <param name="radius">The sphere's radius, at least 0. The omni and spot lights that reach the sphere are
		/// chosen from.</param>
		/// <param name="scope">The mesh's scope: lights whose scope shares a bit with it light it.
		/// Native.SR_3D_NODE_SCOPE_ALL for every light.</param>
		public readonly Lighting Lighting(in Vector3 center, Fixed radius, uint scope)
		{
			Lighting lightingValue;
			fixed (Vector3* centerPointer = &center)
			{
				Native.sr_3d_world_lighting(live, (Fixed*)centerPointer, radius, scope, &lightingValue);
				return lightingValue;
			}
		}
	}

	/// <summary>A particle system: an emitter and its live particles. Make one with new Particles(...).</summary>
	/// <remarks><para>Particles stay where they are in the world when the emitter moves, so a moving emitter leaves a
	/// trail. The particles born in a time step all come from the emitter's place at the end of it: an emitter that
	/// moves far in each step leaves them in clumps.</para></remarks>
	public unsafe partial struct Particles : IDisposable, IEquatable<Particles>
	{
		/// <summary>What it is in C, for Native's functions.</summary>
		public Native.sr_3d_particles_t* native;

		/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>
		public static Particles Of(Native.sr_3d_particles_t* native) => new () { native = native };

		/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>
		public readonly bool exists => native != null;

		internal readonly Native.sr_3d_particles_t* live => Library.Live(native, "Particles");
		internal readonly Native.sr_3d_particles_t* liveOrNull => native == null ? null : live;

		public readonly bool Equals(Particles other) => native == other.native;
		public override readonly bool Equals(object other) => other is Particles same && Equals(same);
		public override readonly int GetHashCode() => ((IntPtr)native).GetHashCode();
		public static bool operator ==(Particles a, Particles b) => a.Equals(b);
		public static bool operator !=(Particles a, Particles b) => !a.Equals(b);

		/// <summary>The emitter, which can be changed at any time. Every particle takes a change to its acceleration,
		/// scale_birth, scale_death and fades at the next Particles.Advance(). The other fields apply to the particles
		/// born afterwards.</summary>
		public readonly ref ParticlesEmitter emitter => ref live->emitter;

		/// <summary>The emitter's place in the world, which can be changed at any time. It starts as the identity. It
		/// places and turns the particles born afterwards, and its scale applies to their positions and velocities, not
		/// to their sprites' size.</summary>
		public readonly ref Transform transform => ref live->transform;

		/// <summary>How many particles are alive. Set it to 0 to remove them all; don't change it otherwise.</summary>
		public readonly uint count => live->count;

		/// <summary>The most particles that can be alive at once. Read-only.</summary>
		public readonly uint capacity => live->capacity;

		/// <summary>Creates a particle system, with no particles.</summary>
		/// <param name="emitter">The emitter, which is copied. Its sprite isn't.</param>
		/// <param name="capacity">The most particles that can be alive at once. Particles that would be born beyond it
		/// are left out. An emitter needs up to its rate times its longest lifetime, rounded up.</param>
		/// <param name="seed">Where the random numbers start, any value. Two systems with the same seed and emitter,
		/// advanced by the same steps, hold the same particles. Give fires side by side different seeds.</param>
		public Particles(in ParticlesEmitter emitter, uint capacity, uint seed)
		{
			fixed (ParticlesEmitter* emitterPointer = &emitter)
			{
				native = Library.Created(Native.sr_3d_particles_create(emitterPointer, capacity, seed), "Particles");
			}
		}

		/// <summary>Destroys a particle system. Its sprites may have been queued for drawing, as Backbuffer.DrawSprites()
		/// copies them.</summary>
		public void Dispose()
		{
			var disposed = native;
			native = null;
			if (!Library.Disposing(disposed, "Particles")) { return; }
			try { Native.sr_unity_draw_queued(); }
			finally { Native.sr_3d_particles_destroy(disposed); }
		}

		/// <summary>Moves a particle system on: ages and moves its particles, removes those at the end of their lives,
		/// then adds those born. Births are spread over the step, so that a low frame rate doesn't group them.</summary>
		/// <remarks><para>The motion hardly depends on how time is divided into steps. A step longer than the particles'
		/// lives replaces them all.</para></remarks>
		/// <param name="seconds">The time since the last call, at least 0.</param>
		public readonly void Advance(Fixed seconds)
		{
			Native.sr_3d_particles_advance(live, seconds);
		}

		/// <summary>Adds particles at once, as for an explosion or a splash. They can be drawn straight away. They are
		/// born as the emitter says, whatever its rate, at its place at the time of the call.</summary>
		/// <param name="count">How many particles to add. Those beyond the system's capacity are left out.</param>
		public readonly void Burst(uint count)
		{
			Native.sr_3d_particles_burst(live, count);
		}
	}

	/// <summary>A list of prepared triangles, for splitting Backbuffer.DrawMesh() into two stages, like a GPU
	/// pipeline:</summary>
	/// <remarks><para>- TriangleList.PrepareMesh() transforms, culls and lights a mesh, then sets up its triangles
	/// for drawing (Native.sr_set_up_triangle()). It does not draw pixels, so it can run while the backbuffer is
	/// busy, for example while Native.sr_display_present() is sending it.</para><para>- TriangleList.Draw() draws the
	/// triangles, applying their materials' texturing and depth tests.</para><para>Each mesh prepared gets a segment
	/// of the list with memory of its own, so that TriangleList.PrepareMeshes() can prepare several at once. The
	/// memory comes from the list's allocator, grows as needed and is kept from frame to frame: a few tens of KB for
	/// a scene of a few thousand vertices.</para><para>The list is drawn in horizontal bands of rows, which can run
	/// on several threads at once. Each band writes only its own rows of the backbuffer and z-buffer, and draws
	/// triangles in preparation order. The pixels are therefore the same for any number of bands or threads. During
	/// preparation, each triangle is filed under the bands it intersects, as a tiling GPU bins triangles. A band then
	/// examines only its own triangles. Using more bands than threads evens out the workload because rows can take
	/// different amounts of time; a triangle crossing bands has its edges set up in each band.</para><para>For a
	/// banded display's backbuffer, the list's bands split each display band within the scissor, so that no list band
	/// crosses two.</para></remarks>
	public unsafe partial struct TriangleList : IDisposable, IEquatable<TriangleList>
	{
		/// <summary>What it is in C, for Native's functions.</summary>
		public Native.sr_3d_triangle_list_t* native;

		/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>
		public static TriangleList Of(Native.sr_3d_triangle_list_t* native) => new () { native = native };

		/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>
		public readonly bool exists => native != null;

		internal readonly Native.sr_3d_triangle_list_t* live => Library.Live(native, "TriangleList");
		internal readonly Native.sr_3d_triangle_list_t* liveOrNull => native == null ? null : live;

		public readonly bool Equals(TriangleList other) => native == other.native;
		public override readonly bool Equals(object other) => other is TriangleList same && Equals(same);
		public override readonly int GetHashCode() => ((IntPtr)native).GetHashCode();
		public static bool operator ==(TriangleList a, TriangleList b) => a.Equals(b);
		public static bool operator !=(TriangleList a, TriangleList b) => !a.Equals(b);

		/// <summary>Creates an empty triangle list.</summary>
		/// <param name="bands">How many bands of rows to draw it in, at least 1: the number of threads, or twice it to
		/// even out the load. The bands split the scissor's rows when the first mesh is prepared, or for a banded
		/// display's backbuffer each display band's rows within the scissor.</param>
		public TriangleList(int bands)
		{
			native = Library.Created(Native.sr_3d_triangle_list_create(Library.Ushort(bands, nameof(bands))), "TriangleList");
		}

		/// <summary>Destroys a triangle list.</summary>
		public void Dispose()
		{
			var disposed = native;
			native = null;
			if (!Library.Disposing(disposed, "TriangleList")) { return; }
			try { Native.sr_unity_draw_queued(); }
			finally { Native.sr_3d_triangle_list_destroy(disposed); }
		}

		/// <summary>Empties a triangle list without drawing it.</summary>
		public readonly void Clear()
		{
			Native.sr_3d_triangle_list_clear(live);
		}

		/// <summary>Prepares a mesh as Backbuffer.DrawMesh() would, adding its triangles to a list instead of drawing
		/// them. Each submesh uses its own material; MeshInstance.material lets TriangleList.PrepareMeshes() override
		/// them. This function writes nothing to the backbuffer or z-buffer. Draw the list into the same backbuffer and
		/// scissor with TriangleList.Draw(). Until then, keep the z-buffer, materials and textures unchanged. If the list
		/// cannot grow, triangles that do not fit are omitted. After drawing a list to a banded display's backbuffer, do
		/// not prepare more triangles into it until the frame has been presented.</summary>
		/// <param name="backbuffer">The target: only its scissor and allocator are used here. Or null, with a z-buffer,
		/// for depth alone: the list is then drawn into null, and every segment it holds is prepared so.</param>
		/// <param name="zBuffer">The z-buffer (ZBuffer) the triangles will be depth tested against, or null for
		/// none.</param>
		/// <param name="camera">The camera (Camera), placed in the world by its transform.</param>
		/// <param name="lighting">The lights (Lighting), placed in the world by their transforms: or null into a null
		/// backbuffer.</param>
		/// <param name="mesh">The mesh (Mesh).</param>
		/// <param name="pose">An animated mesh's pose (Pose), or null for its first frame, as Backbuffer.DrawMesh() takes
		/// it.</param>
		/// <param name="model">The mesh's model transform, from model space to world space.</param>
		public readonly void PrepareMesh(Backbuffer backbuffer, ZBuffer zBuffer, in Camera camera, Lighting? lighting, Ref<Mesh> mesh, Pose? pose, in Transform model)
		{
			Lighting lightingValue = lighting.GetValueOrDefault();
			Pose poseValue = pose.GetValueOrDefault();
			fixed (Camera* cameraPointer = &camera)
			fixed (Transform* modelPointer = &model)
			{
				Native.sr_3d_prepare_mesh(live, backbuffer.liveOrNull, zBuffer.liveOrNull, cameraPointer, lighting.HasValue ? &lightingValue : null, mesh.Live(nameof(mesh)), pose.HasValue ? &poseValue : null, modelPointer);
			}
		}

		/// <summary>Prepares each mesh as TriangleList.PrepareMesh() would, but in parallel on the display's threads
		/// (Native.sr_display_t.run) or the threads provided. Each mesh gets its own list segment, preserving the order
		/// in which meshes are drawn. A large mesh (see SR_3D_SPLIT_COST) is split into parts that can be prepared in
		/// parallel, so one mesh does not keep a thread busy while the others wait. Its triangles remain unchanged and in
		/// the same order. On threads, instances that draw different submeshes of one mesh (MeshInstance.submeshes), and
		/// are otherwise the same, share the work of transforming its vertices, wherever they are in the order. Profiling
		/// builds prepare on the calling thread.</summary>
		/// <param name="backbuffer">The target: only its scissor, allocator and threads are used here. Or null, with a
		/// z-buffer, for depth alone: the list is then drawn into null, and every segment it holds is prepared
		/// so.</param>
		/// <param name="zBuffer">The z-buffer (ZBuffer) the triangles will be depth tested against, or null for
		/// none.</param>
		/// <param name="camera">The camera (Camera), placed in the world by its transform.</param>
		/// <param name="lighting">The lights (Lighting), placed in the world by their transforms: or null into a null
		/// backbuffer.</param>
		/// <param name="instances">The meshes, their model transforms and poses, in the order to draw them.</param>
		public readonly void PrepareMeshes(Backbuffer backbuffer, ZBuffer zBuffer, in Camera camera, Lighting? lighting, ReadOnlySpan<MeshInstance> instances)
		{
			Lighting lightingValue = lighting.GetValueOrDefault();
			fixed (Camera* cameraPointer = &camera)
			fixed (MeshInstance* instancesPointer = instances)
			{
				var args = new Native.sr_3d_prepare_meshes_args_t { count = (uint)instances.Length };
				Native.sr_3d_prepare_meshes_with_args(live, backbuffer.liveOrNull, zBuffer.liveOrNull, cameraPointer, lighting.HasValue ? &lightingValue : null, instancesPointer, &args);
			}
		}

		/// <summary>Prepares sprites as Backbuffer.DrawSprites() would, adding each sprite as two triangles that cover
		/// its rectangle. Sprites are added in the given order, after the triangles already in the list. Keep their
		/// sheets, images and the z-buffer unchanged until the list is drawn.</summary>
		/// <param name="backbuffer">The target: only its scissor and allocator are used here. Or null, with a z-buffer,
		/// for depth alone: the list is then drawn into null, and every segment it holds is prepared so.</param>
		/// <param name="zBuffer">The z-buffer (ZBuffer) the sprites will be depth tested against, or null for
		/// none.</param>
		/// <param name="camera">The camera (Camera), placed in the world by its transform.</param>
		/// <param name="sprites">The sprites and their positions, in the order to draw them.</param>
		/// <param name="fog">The fog to draw them in, as Backbuffer.DrawMesh()'s fog, or null for none.</param>
		public readonly void PrepareSprites(Backbuffer backbuffer, ZBuffer zBuffer, in Camera camera, ReadOnlySpan<SpriteInstance> sprites, Fog? fog = null)
		{
			Fog fogValue = fog.GetValueOrDefault();
			fixed (Camera* cameraPointer = &camera)
			fixed (SpriteInstance* spritesPointer = sprites)
			{
				var args = new Native.sr_3d_prepare_sprites_args_t { count = (uint)sprites.Length, fog = fog.HasValue ? &fogValue : null };
				Native.sr_3d_prepare_sprites_with_args(live, backbuffer.liveOrNull, zBuffer.liveOrNull, cameraPointer, spritesPointer, &args);
			}
		}

		/// <summary>Draws the list's triangles in preparation order, producing the same pixels as Backbuffer.DrawMesh(),
		/// then empties the list. Bands are drawn in parallel on the display's threads (Native.sr_display_t.run) or the
		/// threads provided; otherwise, they are drawn in sequence on the calling thread. Profiling builds always draw on
		/// the calling thread.</summary>
		/// <remarks><para>On a banded display backbuffer, drawing is recorded and occurs when the frame is presented.
		/// Each display band draws the list bands within it. The list is emptied after its final row is drawn. Until
		/// then, do not prepare into or draw the list again, and keep the z-buffer, materials and textures
		/// unchanged.</para></remarks>
		/// <param name="backbuffer">The target.</param>
		public readonly void Draw(Backbuffer backbuffer)
		{
			var args = new Native.sr_3d_draw_triangle_list_args_t { backbuffer = backbuffer.live };
			Native.sr_3d_draw_triangle_list_with_args(live, &args);
		}
	}

	/// <summary>A loaded pack: see Assets.Load(). Its fields are internal.</summary>
	public unsafe partial struct Assets : IDisposable, IEquatable<Assets>
	{
		/// <summary>What it is in C, for Native's functions.</summary>
		public Native.sr_assets_t* native;

		/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>
		public static Assets Of(Native.sr_assets_t* native) => new () { native = native };

		/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>
		public readonly bool exists => native != null;

		internal readonly Native.sr_assets_t* live => Library.Live(native, "Assets");
		internal readonly Native.sr_assets_t* liveOrNull => native == null ? null : live;

		public readonly bool Equals(Assets other) => native == other.native;
		public override readonly bool Equals(object other) => other is Assets same && Equals(same);
		public override readonly int GetHashCode() => ((IntPtr)native).GetHashCode();
		public static bool operator ==(Assets a, Assets b) => a.Equals(b);
		public static bool operator !=(Assets a, Assets b) => !a.Equals(b);

		/// <summary>Returns how many named assets of a type a pack holds. Use it with Assets.At() to list a pack's
		/// contents, for example in a viewer or a tool. Assets without a name, which are reached only through other
		/// assets, are not counted.</summary>
		/// <param name="type">The asset type.</param>
		/// <returns>The number of named assets, or 0 if the pack has none of that type or this build does not know the
		/// type.</returns>
		public readonly uint Count(AssetType type)
		{
			return Native.sr_assets_count(live, type);
		}

		/// <summary>An asset's id: the 32-bit FNV-1a hash of its name. The exporter writes the same values as constants,
		/// and refuses names of one type whose ids are the same.</summary>
		/// <param name="name">The name, nul terminated: its bytes, so UTF-8 names hash as written.</param>
		/// <returns>The id.</returns>
		public static uint Hash(ReadOnlySpan<char> name)
		{
			Span<byte> nameBytes = Library.Utf8Size(name) <= Library.StackSize ? stackalloc byte[Library.StackSize] : new byte[Library.Utf8Size(name)];
			Library.Utf8(name, nameBytes);
			fixed (byte* namePointer = nameBytes)
			{
				return Native.sr_assets_hash(namePointer);
			}
		}

		/// <summary>Returns the name that an id was made from by Assets.Hash(). A pack holds names only if it was written
		/// with them (Native.sr_assets_write_args_t.names). It then has a name for each of its assets and for any other
		/// ids it was written with, such as node ids. Viewers and tools use the names; games find assets by id and don't
		/// need them.</summary>
		/// <param name="id">The id to look up.</param>
		/// <returns>The null-terminated name, valid until Assets.Dispose(), or null if the pack has no names or no name
		/// for this id.</returns>
		public readonly string Name(uint id)
		{
			return Library.Text(Native.sr_assets_name(live, id));
		}
	}

	public unsafe partial struct Node : IEquatable<Node>
	{
		public readonly bool Equals(Node other) => handle == other.handle && world == other.world;
		public override readonly bool Equals(object other) => other is Node same && Equals(same);
		public override readonly int GetHashCode() => (int)handle;
		public static bool operator ==(Node a, Node b) => a.Equals(b);
		public static bool operator !=(Node a, Node b) => !a.Equals(b);

		/// <summary>The pose of a mesh with a skin. The library's if an animation poses the skin.</summary>
		public readonly ref Pose pose => ref live->pose;

		/// <summary>What it is found by, or 0 for none.</summary>
		public readonly ref uint id => ref live->id;

		/// <summary>Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it. 0
		/// for none.</summary>
		public readonly ref uint scope => ref live->scope;

		/// <summary>Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the
		/// mesh at rest.</summary>
		public readonly ref Placement placement => ref live->placement;

		/// <summary>How far it is faded out, from 0 for opaque to 255 for invisible. Its ancestors fade it too: what each
		/// leaves of it is multiplied.</summary>
		public readonly ref byte fade => ref live->fade;

		/// <summary>False hides it and its subtree. They can still be picked, so each draw still works out where they
		/// are: clear pickable too to save that (World.Draw()).</summary>
		public readonly ref bool visible => ref live->visible;

		/// <summary>False excludes this node and its subtree from picking, regardless of visibility.</summary>
		public readonly ref bool pickable => ref live->pickable;

		/// <summary>What it holds, NodeKind.Group (0) to NodeKind.Particles.</summary>
		public readonly NodeKind kind => live->kind;

		/// <summary>The bone of its parent's skin that it hangs from, or Native.SR_3D_WORLD_NODE_NO_BONE.</summary>
		public readonly int bone => live->bone;

		/// <summary>Its parent, or default for the world's root alone.</summary>
		public readonly Node parent => new Node(world, live->parent);

		/// <summary>Its first child, or default.</summary>
		public readonly Node firstChild => new Node(world, live->first_child);

		/// <summary>Its parent's next child, or default.</summary>
		public readonly Node nextSibling => new Node(world, live->next_sibling);

		/// <summary>Its transform to world space, as the last draw made it. One in a subtree both hidden and not pickable
		/// keeps an older one. Node.Transform() gives it as it is now.</summary>
		public readonly ref readonly Transform drawnTransform => ref live->world;

		/// <summary>A sprite's frame of its sheet.</summary>
		public readonly ref ushort frame => ref live->frame;

		/// <summary>Removes a node and its subtree, with any other instances in it. Their handles name nothing from then
		/// on. Reparent what should stay first. It frees no memory: the world keeps it for other nodes. An instance's
		/// nodes are used again once all of them are removed, any reparented out of it included. A particle node's
		/// particles vanish with it. To let them live out their lives, take the node out first, stop it, and remove it
		/// once it is empty:</summary>
		public readonly void Remove()
		{
			Native.sr_3d_world_node_remove(world.live, handle);
		}

		/// <summary>Puts a node and its subtree under another parent, as its first child. It remains part of the instance
		/// it was made in, for Node.NodeAt() and Node.Find(). It takes its new parent's visibility, fade and bone pose,
		/// and no longer inherits those from its old parent. Any clip animating the node continues in the new parent's
		/// space.</summary>
		/// <remarks><para>- By default the node keeps its placement, which is then in the new parent's space, so it moves
		/// in the world: a sword at the identity goes into the hand it is put under.</para><para>- In place it stays
		/// where it is in the world, as the placements and poses are now, and its placement changes to suit: a sword is
		/// dropped where the hand had it. A clip that animates its placement writes over that at the next
		/// World.Advance().</para><para>- Limits of a placement: turning a node under a parent with non-uniform scale can
		/// shear its transform. In-place reparenting preserves its position, except for rounding, but its rotation and
		/// scale are approximate. If the parent's scale has rounded to zero, the node keeps its placement.</para><para>It
		/// allocates nothing.</para></remarks>
		/// <param name="parent">The node's new parent, which can't be the node or in its subtree.</param>
		/// <param name="inPlace">True to keep the node where it is in the world. False, the default, to keep its
		/// placement.</param>
		public readonly void Reparent(Node parent, bool inPlace = false)
		{
			var args = new Native.sr_3d_world_node_reparent_args_t { parent = parent.HandleIn(world), in_place = inPlace };
			Native.sr_3d_world_node_reparent_with_args(world.live, handle, &args);
		}

		/// <summary>Puts a node and its subtree on a bone of another parent's skin, to move with it. It is otherwise
		/// Node.Reparent(). Its placement is then in the parent's mesh's space, against the mesh at rest.</summary>
		/// <param name="parent">Its new parent, a mesh with a skin, which can't be the node or in its subtree.</param>
		/// <param name="bone">The bone of the new parent's skin to hang the node from.</param>
		/// <param name="inPlace">True to keep the node where it is in the world. False, the default, to keep its
		/// placement.</param>
		public readonly void ReparentToBone(Node parent, uint bone, bool inPlace = false)
		{
			var args = new Native.sr_3d_world_node_reparent_to_bone_args_t { bone = bone, in_place = inPlace };
			Native.sr_3d_world_node_reparent_to_bone_with_args(world.live, handle, parent.HandleIn(world), &args);
		}

		/// <summary>Gives an instance's own node for one of its prefab's, with no search. It does so wherever the node
		/// has been reparented to.</summary>
		/// <param name="index">The node's index in the instance's prefab, as Prefab.FindNode() gives it.</param>
		/// <returns>The node's handle, or default if it was removed or the index is 0, which is no node's: the instance's
		/// group is the instance itself.</returns>
		public readonly Node NodeAt(uint index)
		{
			return new Node(world, Native.sr_3d_world_instance_node(world.live, handle, index));
		}

		/// <summary>Finds an instance's node by its id, searching those made with it in its prefab's order. It doesn't
		/// find nodes put under the instance afterwards, such as another instance's: search that instance, or walk the
		/// subtree with Node.Next(). To find the same node of many instances use Prefab.FindNode() once.</summary>
		/// <param name="id">The id, as Node.id has it now.</param>
		/// <returns>The handle of the first node with the id that isn't removed, or default if there is none or the id is
		/// 0.</returns>
		public readonly Node Find(uint id)
		{
			return new Node(world, Native.sr_3d_world_node_find(world.live, handle, id));
		}

		/// <summary>Gives the next node of a walk through a subtree, depth first, each node before its
		/// children:</summary>
		/// <remarks><para>The walk keeps nothing but the node it is at. To remove or reparent that node, take the next
		/// one first with its children skipped.</para></remarks>
		/// <param name="node">The node the walk is at: within, or a node under it.</param>
		/// <param name="skipChildren">True to leave out the rest of node's subtree.</param>
		/// <returns>The next node, or default after the last.</returns>
		public readonly Node Next(Node node, bool skipChildren)
		{
			return new Node(world, Native.sr_3d_world_node_next(world.live, handle, node.HandleIn(world), skipChildren));
		}

		/// <summary>Computes a node's transform in world space from the current placements and poses. Use it when the
		/// transform is needed before drawing, for example to position a camera that follows the node. It gives the same
		/// transform as a draw would; hidden nodes have transforms too.</summary>
		/// <remarks><para>It works through all the node's ancestors at each call. After a draw, Node.world has the same
		/// for nothing until something moves.</para></remarks>
		public readonly Transform Transform()
		{
			Transform transformValue;
			Native.sr_3d_world_node_transform(world.live, handle, &transformValue);
			return transformValue;
		}

		/// <summary>Plays a clip on a node's animator, as Animator.Play() does, then immediately writes its values into
		/// the animated nodes. This lets a clip played after World.Advance() appear in the same frame. Every animation
		/// played on the node changes to its clip of that index.</summary>
		/// <param name="clip">The clip, an index into the animation's, or the mesh's if it has none.</param>
		/// <param name="blendSeconds">How long the blend into it takes, 0 or more: 0 changes at once.</param>
		/// <param name="flags">Play.FromStart, or Play.Synced, with Play.Once or not.</param>
		public readonly void Play(uint clip, Fixed blendSeconds = default, Play flags = default)
		{
			Native.sr_3d_world_node_play(world.live, handle, clip, blendSeconds, (uint)flags);
		}

		/// <summary>Returns a node's animator so the caller can read its events, clip and time; change its speed or
		/// paused state; or call Animator.Passed(), Animator.Finished() or Animator.Seek(). Changes to the animator take
		/// effect at the next World.Advance(), in every animation played on the node. Its clips are those of the first of
		/// them in the prefab. Use Node.Play(), not Animator.Play(), to play clips; calling the latter directly will
		/// leave the node's other animations, and any skins posed by this animator, out of sync with its blend. The
		/// pointer stays valid until the node is removed or the world is destroyed.</summary>
		/// <returns>The animator, or null if no animation is played on the node.</returns>
		public readonly Ref<Animator> Animator()
		{
			return new Ref<Animator>(Native.sr_3d_world_node_animator(world.live, handle));
		}

		/// <summary>Gives a mesh node its own copy of one of its mesh's materials, which it is drawn with from then on.
		/// Changing the copy changes that part of that node alone. A node that already has a copy, as one whose material
		/// is animated does, keeps it as it is.</summary>
		/// <remarks><para>- What can change: every field, at any time, the texture and layer included. The copy is read
		/// by World.Draw(), which copies it in turn, so it can change as soon as a draw returns. A texture must stay as
		/// it is until the frame is presented.</para><para>- Animated properties are written again by each
		/// World.Advance(). The copy's other fields are the caller's.</para><para>- Picking doesn't read the copy: it
		/// goes by the culling of the mesh's own material.</para><para>- How long it lasts: until the node is removed.
		/// Assign the mesh's material to the copy to make the node look as it did.</para><para>It allocates only when the
		/// node has no copy yet and the world has none free. Drawing a node that has copies costs a little more than one
		/// that shares all of its materials.</para></remarks>
		/// <param name="submesh">The submesh, by its index in the mesh. It must have a material.</param>
		/// <returns>The copy, which stays where it is until the node is removed or the world is destroyed. null, with the
		/// world as it was, if an allocation fails or the world has about 65500 copies, lights' and cameras'
		/// included.</returns>
		public readonly Ref<Material> UnshareMaterial(uint submesh)
		{
			return new Ref<Material>(Native.sr_3d_world_node_unshare_material(world.live, handle, submesh));
		}

		/// <summary>Returns a mesh node's own copy of one of its mesh's materials, if it has one: one that
		/// Node.UnshareMaterial() made, or that an animation changes. It allocates nothing. null means the mesh's own
		/// material, as it does to Hit.Texcoords():</summary>
		/// <param name="submesh">The submesh, by its index in the mesh.</param>
		/// <returns>The copy, or null if the node shares its mesh's.</returns>
		public readonly Ref<Material> Material(uint submesh)
		{
			return new Ref<Material>(Native.sr_3d_world_node_material(world.live, handle, submesh));
		}

		/// <summary>Gives a light node its own copy of the light that it holds, which it shines with from then on.
		/// Changing the copy changes that node alone. A node that already has a copy, as one whose light is animated
		/// does, keeps it as it is.</summary>
		/// <remarks><para>- What can change: every field, at any time. World.Draw() copies what it reads, so the light
		/// can change as soon as a draw returns.</para><para>- Animated properties are written again by each
		/// World.Advance(). The copy's other fields are the caller's.</para><para>- Where to read it: Node.@object points
		/// to the copy, no longer to the light that the node was made with.</para><para>It allocates only when the node
		/// has no copy yet and the world has none free. A light with a copy costs a draw no more than one
		/// without.</para></remarks>
		/// <returns>The copy, which stays where it is until the node is removed or the world is destroyed. null, with the
		/// world as it was, if an allocation fails or the world has about 65500 copies, materials' and cameras'
		/// included.</returns>
		public readonly Ref<NodeLight> UnshareLight()
		{
			return new Ref<NodeLight>(Native.sr_3d_world_node_unshare_light(world.live, handle));
		}

		/// <summary>Gives a camera node its own copy of the camera that it holds, as Node.UnshareLight() does a light,
		/// such as to zoom:</summary>
		/// <remarks><para>Its values must stay in the ranges that NodeCamera gives.</para></remarks>
		/// <returns>The copy, which stays where it is until the node is removed or the world is destroyed. null, with the
		/// world as it was, if an allocation fails or the world has about 65500 copies, materials' and lights'
		/// included.</returns>
		public readonly Ref<NodeCamera> UnshareCamera()
		{
			return new Ref<NodeCamera>(Native.sr_3d_world_node_unshare_camera(world.live, handle));
		}

		/// <summary>Returns a particle node's particle system, to change its emitter or read how many particles are
		/// alive. It is the node's alone.</summary>
		/// <remarks><para>The emitter's animated properties are written again by each World.Advance(), which also sets
		/// the system's transform from the node. Don't advance the system, and add to it through
		/// Node.Burst().</para></remarks>
		/// <returns>The system, which stays valid until the node is removed or the world is destroyed.</returns>
		public readonly Particles Particles()
		{
			return SR.Particles.Of(Native.sr_3d_world_node_particles(world.live, handle));
		}

		/// <summary>Adds particles to a particle node at once, as Particles.Burst() does, at the node's place at the time
		/// of the call. They are in the next draw. Those of a hidden node are removed at the next World.Advance(). It
		/// allocates nothing.</summary>
		/// <param name="count">How many particles to add. Those beyond the system's capacity (NodeParticles.capacity) are
		/// left out.</param>
		public readonly void Burst(uint count)
		{
			Native.sr_3d_world_node_burst(world.live, handle, count);
		}

		/// <summary>Sets a sprite instance to what the world's last draw placed for a sprite node: its sprite, its frame,
		/// its position and its scale. Use it to draw or pick the sprite again in another way, as for an outline. The
		/// instance isn't faded, whatever the node's fade.</summary>
		public readonly SpriteInstance SpriteInstance()
		{
			SpriteInstance instanceValue;
			Native.sr_3d_world_node_sprite_instance(world.live, handle, &instanceValue);
			return instanceValue;
		}
	}

	public unsafe partial struct Fixed
	{
		/// <summary>Works out the sine and cosine of an angle from tables, to 1/64 of a degree.</summary>
		/// <param name="a">The angle in degrees, at least 0 and under 360.</param>
		/// <param name="sina">The sine.</param>
		/// <param name="cosa">The cosine.</param>
		public static void Trig(Fixed a, out Fixed sina, out Fixed cosa)
		{
			Fixed sinaValue;
			Fixed cosaValue;
			Native.sr_maths_trig(a, &sinaValue, &cosaValue);
			sina = sinaValue;
			cosa = cosaValue;
		}

		/// <summary>Works out 1 / sqrt(n) with integer multiplies, without dividing. The result is the nearest Fixed to
		/// it, or for a few inputs one unit off (under 0.001% of them).</summary>
		/// <param name="n">The number, 0 or more.</param>
		/// <returns>1 / sqrt(n), or Fixed.MaxValue if n is 0.</returns>
		public static Fixed ReciprocalSqrt(Fixed n)
		{
			return Native.sr_maths_reciprocal_sqrt(n);
		}
	}

	public unsafe partial struct Font
	{
		/// <summary>Measures text in a font, including all its lines.</summary>
		/// <remarks><para>The result is the text's layout box, not the bounds of its drawn pixels:</para><para>- the
		/// width is the widest line's sum of glyph x_advance values;</para><para>- the height is the number of lines
		/// times the font's y_advance.</para><para>Use the box to position and align text. A glyph's pixels can lie
		/// outside it: left of the pen (a negative x_offset), past its advance, above the line or below it. So don't use
		/// the box as a bound on what will be drawn, such as to skip clipping. Backbuffer.DrawText() clips each
		/// glyph.</para></remarks>
		/// <param name="text">The text, with '\n' between lines.</param>
		/// <param name="w">The width in pixels.</param>
		/// <param name="h">The height in pixels.</param>
		public readonly void TextSize(ReadOnlySpan<char> text, out int w, out int h)
		{
			Span<byte> textBytes = text.Length <= Library.StackSize ? stackalloc byte[Library.StackSize] : new byte[text.Length];
			Library.Latin1(text, textBytes);
			short wValue;
			short hValue;
			fixed (Font* self = &this)
			fixed (byte* textPointer = textBytes)
			{
				Native.sr_font_text_size(self, (uint)text.Length, textPointer, &wValue, &hValue);
				w = wValue;
				h = hValue;
			}
		}
	}

	public unsafe partial struct SpriteSheet
	{
		/// <summary>Gets the size of a sheet's frames, for example to place a sprite or to test whether a point is inside
		/// a sprite. If the sheet has a frame table (SpriteSheet.frames), this is the size of the whole frame, not the
		/// size of the rectangle that holds its pixels.</summary>
		/// <param name="w">Receives the width of a frame, in pixels.</param>
		/// <param name="h">Receives the height of a frame, in pixels.</param>
		public readonly void FrameSize(out int w, out int h)
		{
			short wValue;
			short hValue;
			fixed (SpriteSheet* self = &this)
			{
				Native.sr_sprite_sheet_frame_size(self, &wValue, &hValue);
				w = wValue;
				h = hValue;
			}
		}

		/// <summary>Returns the rectangle of the image that holds a frame's pixels, and the position of that rectangle in
		/// the whole frame. If the sheet has no frame table (SpriteSheet.frames), the rectangle is the whole frame and
		/// both offsets are 0.</summary>
		/// <param name="frame">The index of the frame. It must be less than the sheet's count (asserted).</param>
		/// <returns>The frame's rectangle and offsets.</returns>
		public readonly SpriteFrame Frame(uint frame)
		{
			fixed (SpriteSheet* self = &this)
			{
				return Native.sr_sprite_sheet_frame(self, frame);
			}
		}
	}

	public unsafe partial struct Transform
	{
		/// <summary>Sets a transform to the identity.</summary>
		public static Transform Identity()
		{
			Transform made;
			Native.sr_3d_transform_identity(&made);
			return made;
		}

		/// <summary>Multiplies two transforms: the result applies b, then a.</summary>
		/// <param name="a">The left-hand transform.</param>
		/// <param name="b">The right-hand transform.</param>
		public static Transform Multiply(in Transform a, in Transform b)
		{
			Transform made;
			fixed (Transform* aPointer = &a)
			fixed (Transform* bPointer = &b)
			{
				Native.sr_3d_transform_multiply(&made, aPointer, bPointer);
				return made;
			}
		}

		/// <summary>Multiplies a transform on the right by a translation.</summary>
		/// <param name="x">The translation along x.</param>
		/// <param name="y">The translation along y.</param>
		/// <param name="z">The translation along z.</param>
		public void Translate(Fixed x, Fixed y, Fixed z)
		{
			fixed (Transform* self = &this)
			{
				Native.sr_3d_transform_translate(self, x, y, z);
			}
		}

		/// <summary>Multiplies a transform on the right by a rotation about the x axis: counter-clockwise looking from +x
		/// towards the origin, turning y towards z, as glRotate does.</summary>
		/// <param name="sina">The sine of the angle (Fixed.Trig()).</param>
		/// <param name="cosa">The cosine of the angle.</param>
		public void RotateX(Fixed sina, Fixed cosa)
		{
			fixed (Transform* self = &this)
			{
				Native.sr_3d_transform_rotate_x(self, sina, cosa);
			}
		}

		/// <summary>Multiplies a transform on the right by a rotation about the y axis: counter-clockwise looking from +y
		/// towards the origin, turning z towards x.</summary>
		/// <param name="sina">The sine of the angle (Fixed.Trig()).</param>
		/// <param name="cosa">The cosine of the angle.</param>
		public void RotateY(Fixed sina, Fixed cosa)
		{
			fixed (Transform* self = &this)
			{
				Native.sr_3d_transform_rotate_y(self, sina, cosa);
			}
		}

		/// <summary>Multiplies a transform on the right by a rotation about the z axis: counter-clockwise looking from +z
		/// towards the origin, turning x towards y.</summary>
		/// <param name="sina">The sine of the angle (Fixed.Trig()).</param>
		/// <param name="cosa">The cosine of the angle.</param>
		public void RotateZ(Fixed sina, Fixed cosa)
		{
			fixed (Transform* self = &this)
			{
				Native.sr_3d_transform_rotate_z(self, sina, cosa);
			}
		}

		/// <summary>Multiplies a transform on the right by a scale along each axis. A negative scale mirrors the mesh,
		/// which is still drawn the right way out: its front faces are found and lit as they would be without the
		/// mirror.</summary>
		/// <param name="x">The scale along x, not 0.</param>
		/// <param name="y">The scale along y, not 0.</param>
		/// <param name="z">The scale along z, not 0.</param>
		public void Scale(Fixed x, Fixed y, Fixed z)
		{
			fixed (Transform* self = &this)
			{
				Native.sr_3d_transform_scale(self, x, y, z);
			}
		}

		/// <summary>Transforms a point.</summary>
		/// <param name="point">The point, 3 entries.</param>
		public readonly Vector3 Point(in Vector3 point)
		{
			Vector3 resultValue;
			fixed (Transform* self = &this)
			fixed (Vector3* pointPointer = &point)
			{
				Native.sr_3d_transform_point((Fixed*)&resultValue, self, (Fixed*)pointPointer);
				return resultValue;
			}
		}

		/// <summary>Transforms a direction: by the linear part only, without the translation.</summary>
		/// <param name="direction">The direction, 3 entries.</param>
		public readonly Vector3 Direction(in Vector3 direction)
		{
			Vector3 resultValue;
			fixed (Transform* self = &this)
			fixed (Vector3* directionPointer = &direction)
			{
				Native.sr_3d_transform_direction((Fixed*)&resultValue, self, (Fixed*)directionPointer);
				return resultValue;
			}
		}

		/// <summary>Multiplies a transform on the right by a rotation, as Transform.RotateX() does by one about x: the
		/// rotation turns the mesh first, then the rest of the transform applies.</summary>
		/// <param name="q">The rotation, a unit quaternion.</param>
		public void Rotate(in Quaternion q)
		{
			fixed (Transform* self = &this)
			fixed (Quaternion* qPointer = &q)
			{
				Native.sr_3d_transform_rotate(self, qPointer);
			}
		}

		/// <summary>Builds a transform from a placement by applying its scale, rotation and translation, rounding each
		/// entry once. To place one object relative to another, multiply their transforms
		/// (Transform.Multiply()).</summary>
		/// <param name="placement">The placement.</param>
		public static Transform FromPlacement(in Placement placement)
		{
			Transform made;
			fixed (Placement* placementPointer = &placement)
			{
				Native.sr_3d_transform_from_placement(&made, placementPointer);
				return made;
			}
		}

		/// <summary>Sets a transform like gluLookAt(): the -z axis points from eye to target, and +y points as close as
		/// possible to up. Use it to place a camera or aim a light, which also shines along -z. The transform contains
		/// only rotation and translation; it has no scale.</summary>
		/// <param name="eye">Where it is, 3 entries.</param>
		/// <param name="target">What it looks at, 3 entries, not eye.</param>
		/// <param name="up">Which way is up, 3 entries of any length but 0, not along target - eye.</param>
		public static Transform LookAt(in Vector3 eye, in Vector3 target, in Vector3 up)
		{
			Transform made;
			fixed (Vector3* eyePointer = &eye)
			fixed (Vector3* targetPointer = &target)
			fixed (Vector3* upPointer = &up)
			{
				Native.sr_3d_transform_look_at(&made, (Fixed*)eyePointer, (Fixed*)targetPointer, (Fixed*)upPointer);
				return made;
			}
		}
	}

	public unsafe partial struct Quaternion
	{
		/// <summary>Sets a quaternion to a rotation about an axis: counter-clockwise looking from the axis towards the
		/// origin, as glRotate does and Transform.RotateX() turns about x.</summary>
		/// <param name="degrees">The angle in degrees, any value: negative or a turn and more.</param>
		/// <param name="x">The axis's x.</param>
		/// <param name="y">The axis's y.</param>
		/// <param name="z">The axis's z. The axis can have any length. A length of 0 gives the identity.</param>
		public static Quaternion Rotation(Fixed degrees, Fixed x, Fixed y, Fixed z)
		{
			Quaternion made;
			Native.sr_3d_quaternion_rotation(&made, degrees, x, y, z);
			return made;
		}

		/// <summary>Multiplies two rotations: the result turns by b, then by a. To turn q about a fixed axis of the space
		/// it turns in, multiply on the left (q = turn * q). To turn it about one of its own axes, multiply on the right
		/// (q = q * turn), as Transform.RotateX() does.</summary>
		/// <param name="a">The left-hand rotation, a unit quaternion.</param>
		/// <param name="b">The right-hand rotation, a unit quaternion.</param>
		public static Quaternion Multiply(in Quaternion a, in Quaternion b)
		{
			Quaternion made;
			fixed (Quaternion* aPointer = &a)
			fixed (Quaternion* bPointer = &b)
			{
				Native.sr_3d_quaternion_multiply(&made, aPointer, bPointer);
				return made;
			}
		}

		/// <summary>Blends two rotations, the short way round: a straight line between them, brought back to unit length.
		/// Between nearby rotations, such as two updates of an animation, it turns at close to an even rate. Between
		/// rotations far apart it turns faster in the middle than at the ends.</summary>
		/// <param name="a">The rotation at f = 0, a unit quaternion.</param>
		/// <param name="b">The rotation at f = 1, a unit quaternion.</param>
		/// <param name="f">How far from a to b, from 0 to 1.</param>
		public static Quaternion Interpolate(in Quaternion a, in Quaternion b, Fixed f)
		{
			Quaternion made;
			fixed (Quaternion* aPointer = &a)
			fixed (Quaternion* bPointer = &b)
			{
				Native.sr_3d_quaternion_interpolate(&made, aPointer, bPointer, f);
				return made;
			}
		}

		/// <summary>Scales a quaternion to unit length, for one made or changed by the caller. A quaternion of length 0
		/// becomes the identity.</summary>
		public void Normalize()
		{
			fixed (Quaternion* self = &this)
			{
				Native.sr_3d_quaternion_normalize(self);
			}
		}
	}

	public unsafe partial struct Projection
	{
		/// <summary>Sets up a perspective projection, as gluPerspective() does. What the camera sees depends on fovy and
		/// aspect alone, as nothing is clipped against the far plane.</summary>
		/// <param name="fovy">The field of view in degrees, between the viewport's top and bottom edges: more than 0 and
		/// less than 180.</param>
		/// <param name="aspect">The viewport's width / height.</param>
		/// <param name="near">The distance to the near plane, at least 1/128. Triangles are clipped against it.</param>
		/// <param name="far">The distance to the far plane, more than near.</param>
		public static Projection Perspective(Fixed fovy, Fixed aspect, Fixed near, Fixed far)
		{
			Projection made;
			Native.sr_3d_perspective_init(&made, fovy, aspect, near, far);
			return made;
		}

		/// <summary>Sets up an orthographic projection, as glOrtho(-width / 2, width / 2, -height / 2, height / 2, near,
		/// far) does: the camera sees a box of width by height world units, centred on its view axis, from near to far
		/// along it. Give width / height the viewport's aspect, or the picture stretches. Every material is drawn affine
		/// (Perspective.Affine), which is exact here. Sprites with a size in world units keep it at every
		/// distance.</summary>
		/// <remarks><para>The z-buffer tells depths apart (far - near) / 65535 units apart at every distance. What lies
		/// beyond the far plane is still drawn, all of it at the farthest depth.</para></remarks>
		/// <param name="width">The box's width in world units, more than 0.</param>
		/// <param name="height">The box's height in world units, more than 0.</param>
		/// <param name="near">The distance to the near plane, at least 0. Triangles are clipped against it.</param>
		/// <param name="far">The distance to the far plane, at least 1/64 more than near.</param>
		public static Projection Orthographic(Fixed width, Fixed height, Fixed near, Fixed far)
		{
			Projection made;
			Native.sr_3d_orthographic_init(&made, width, height, near, far);
			return made;
		}
	}

	public unsafe partial struct Mesh
	{
		/// <summary>Works out a mesh's bounding box (Mesh.positionsExtents) from its positions: the smallest box about
		/// positions_center, aligned with model space's axes, that holds them all. For a mesh built as the program runs,
		/// as exported meshes have theirs. Call it again if the positions change. A centre in the middle of the positions
		/// gives the tightest box. An animated mesh's box holds every key frame: with a skin, its vertices posed in each
		/// of the skin's frames, which costs a pass over the vertices for each bone of each frame. The function also
		/// identifies the mesh, as Native.sr_3d_mesh_identify() does.</summary>
		public void ComputeExtents()
		{
			fixed (Mesh* self = &this)
			{
				Native.sr_3d_mesh_compute_extents(self);
			}
		}

		/// <summary>Gets the model-space transform that moves a point from the mesh's rest pose to the bone's pose. To
		/// attach something to the bone, such as a sword to a hand, multiply the mesh's model transform by this
		/// transform:</summary>
		/// <remarks><para>The sword is then placed as it was modelled against the mesh at rest. Unlike M3G's
		/// getBoneTransform(), which gives a bone's at-rest transform, it gives the posed one.</para></remarks>
		/// <param name="pose">The pose (Pose), or null for its first frame.</param>
		/// <param name="bone">The bone, under the skin's bones_count.</param>
		public readonly Transform SkinBoneTransform(Pose? pose, uint bone)
		{
			Pose poseValue = pose.GetValueOrDefault();
			Transform transformValue;
			fixed (Mesh* self = &this)
			{
				Native.sr_3d_skin_bone_transform(self, pose.HasValue ? &poseValue : null, bone, &transformValue);
				return transformValue;
			}
		}
	}

	public unsafe partial struct Material
	{
		/// <summary>Whether a material blends with the background (see Material). Materials with non-zero transparency,
		/// Compositing.BlendAdd or an alpha diffuse map blend and should be drawn after the objects in front of which
		/// they appear. Materials that write no colour (Compositing.ColorWriteOff) or use a keyed map do not blend. This
		/// function does not account for a mesh-wide fade (Backbuffer.DrawMesh()'s fade), which makes even opaque
		/// materials blend.</summary>
		/// <returns>True if it blends, false if it is opaque.</returns>
		public readonly bool Blends()
		{
			fixed (Material* self = &this)
			{
				return Native.sr_3d_material_blends(self);
			}
		}
	}

	public unsafe partial struct AnimationClip
	{
		/// <summary>Finds the key frames either side of a time in the clip and how far to blend between them. Looping
		/// clips wrap the time, including negative times. Non-looping clips hold their first frame before time 0 and
		/// their last frame after the clip ends.</summary>
		/// <param name="time">The clip's time in seconds: the game's time less the time the clip started. Any value: a
		/// looping clip wraps it, and one that doesn't loop clamps it.</param>
		public readonly Pose Pose(Fixed time)
		{
			Pose poseValue;
			fixed (AnimationClip* self = &this)
			{
				Native.sr_3d_animation_pose(self, time, &poseValue);
				return poseValue;
			}
		}
	}

	public unsafe partial struct Animator
	{
		/// <summary>Initialises an animator to play a clip from its start at normal speed, unpaused.</summary>
		/// <param name="clips">The clips it plays, such as an animated mesh's (Mesh.clips). They must stay valid while
		/// the animator is used.</param>
		/// <param name="clipsCount">How many clips there are, at least 1.</param>
		/// <param name="clip">The clip, an index into clips.</param>
		public Animator(Ref<AnimationClip> clips, uint clipsCount, uint clip = 0)
		{
			Animator made;
			Native.sr_3d_animator_init(&made, clips.Live(nameof(clips)), clipsCount, clip);
			this = made;
		}

		/// <summary>Plays a clip, blending from the animator's current pose. If it is already playing that clip, this
		/// restarts it.</summary>
		/// <param name="clip">The clip, an index into the animator's clips.</param>
		/// <param name="blendSeconds">How long the blend takes, 0 or more: 0 changes at once.</param>
		/// <param name="flags">Play.FromStart, or Play.Synced, with Play.Once or not.</param>
		public void Play(uint clip, Fixed blendSeconds = default, Play flags = default)
		{
			fixed (Animator* self = &this)
			{
				Native.sr_3d_animator_play(self, clip, blendSeconds, (uint)flags);
			}
		}

		/// <summary>Advances the animator's blend and clip time. Unless paused, the clip advances by seconds times its
		/// speed. Looping clips wrap around; non-looping clips and clips played once hold at the end. Steps too small to
		/// represent in Fixed, such as short frames at low speed, accumulate across calls instead of being lost. The
		/// return value reports events for the caller to handle in the same frame, such as playing the next clip when one
		/// finishes.</summary>
		/// <param name="seconds">Elapsed time in seconds since the previous call, usually one frame's duration.</param>
		/// <returns>What happened: AnimatorEvents.Looped, AnimatorEvents.Finished and AnimatorEvents.Blended, or
		/// 0.</returns>
		public AnimatorEvents Advance(Fixed seconds)
		{
			fixed (Animator* self = &this)
			{
				return (AnimatorEvents)Native.sr_3d_animator_advance(self, seconds);
			}
		}

		/// <summary>Sets the animator's time in its current clip and ends any blend, for example when scrubbing a
		/// timeline.</summary>
		/// <param name="time">The clip's time in seconds, wrapped or held as Animator.Advance() does.</param>
		public void Seek(Fixed time)
		{
			fixed (Animator* self = &this)
			{
				Native.sr_3d_animator_seek(self, time);
			}
		}

		/// <summary>Gets the animator's current pose, for drawing its mesh or interpolating caller-defined key-frame
		/// data.</summary>
		public readonly Pose Pose()
		{
			Pose poseValue;
			fixed (Animator* self = &this)
			{
				Native.sr_3d_animator_pose(self, &poseValue);
				return poseValue;
			}
		}

		/// <summary>Whether the last Animator.Advance() crossed a given time in the clip. This can trigger a footstep or
		/// sound at a particular point in the animation. The step includes times after its start and up to and including
		/// its end. It also accounts for wrapping between the clip's end and start, in either direction. If a step wraps
		/// more than once, the time counts as crossed once. Call this before changing the animator's speed; the current
		/// speed determines the direction of the step.</summary>
		/// <param name="time">The time in the clip, in seconds.</param>
		/// <returns>Whether the step went past it.</returns>
		public readonly bool Passed(Fixed time)
		{
			fixed (Animator* self = &this)
			{
				return Native.sr_3d_animator_passed(self, time);
			}
		}

		/// <summary>Whether the animator's clip has finished and no blend is under way. This is true for a clip played
		/// once, or a non-looping clip, when it reaches its end (or its start when played backwards). A looping clip
		/// played normally never finishes.</summary>
		/// <returns>Whether it has finished.</returns>
		public readonly bool Finished()
		{
			fixed (Animator* self = &this)
			{
				return Native.sr_3d_animator_finished(self);
			}
		}
	}

	public unsafe partial struct Camera
	{
		/// <summary>Makes a ray through a point in the camera's viewport, for picking with Ray.PickMesh() or
		/// Ray.PickSprite(). The ray's t is depth from the camera, so points at the same t on rays through different
		/// viewport positions lie at the same depth. This lets you drag a hit at its original depth using rays through
		/// the pointer's new positions.</summary>
		/// <param name="x">The column in the viewport, in pixels, which spans 0 to twice the camera's half_width. A whole
		/// number is a pixel's centre, where drawing samples it.</param>
		/// <param name="y">The row in the viewport, in pixels, from 0 at the top to twice half_height.</param>
		public readonly Ray Ray(Fixed x, Fixed y)
		{
			Ray rayValue;
			fixed (Camera* self = &this)
			{
				Native.sr_3d_camera_ray(&rayValue, self, x, y);
				return rayValue;
			}
		}
	}

	public unsafe partial struct Ray
	{
		/// <summary>Finds the nearest drawn triangle of a mesh that the ray meets at t &gt;= ray.near and nearer than
		/// hit.t. If found, it sets hit to that triangle. To find the nearest of several meshes, check each in turn using
		/// the same hit:</summary>
		/// <remarks><para>- A triangle is hit on the sides allowed by its submesh material's culling, including under a
		/// mirrored model transform. Submeshes without a material and degenerate triangles are skipped. Animated meshes
		/// are tested in their posed state.</para><para>- Textures are not read: pixels omitted by a keyed or alpha
		/// diffuse map are hit like any other. To pick through one, get the texel with Hit.Texcoords(). If it is the key
		/// or has alpha 0, set ray.near just past hit.t, reset hit.t, and pick again.</para><para>- A ray that meets a
		/// shared triangle edge always hits at least one of the triangles; it cannot pass between them. Near a shared
		/// mesh edge, it may hit a mesh that drawing missed by less than a pixel.</para><para>- If the ray misses the
		/// mesh's bounding box (Mesh.positionsExtents), or reaches it only beyond hit.t, the mesh costs only the
		/// bounding-box test. Otherwise, each strip's vertices are transformed once, as they are for
		/// drawing.</para><para>- The function allocates nothing and only reads the mesh, so it can run while the mesh is
		/// drawn or on several threads at once. For full precision, keep the mesh, its points and the ray within about
		/// 512 units of the ray's origin. Precision decreases with each doubling of that distance.</para></remarks>
		/// <param name="mesh">The mesh (Mesh).</param>
		/// <param name="pose">An animated mesh's pose (Pose), or null for its first frame, as Backbuffer.DrawMesh() takes
		/// it.</param>
		/// <param name="model">The mesh's model transform, from model space to world space.</param>
		/// <param name="hit">The hit record. Its t is the farthest distance to search; if a nearer triangle is found, all
		/// fields are set.</param>
		/// <returns>True if the mesh was hit nearer than the previous hit.t, and hit was updated.</returns>
		public readonly bool PickMesh(Ref<Mesh> mesh, Pose? pose, in Transform model, ref Hit hit)
		{
			Pose poseValue = pose.GetValueOrDefault();
			fixed (Ray* self = &this)
			fixed (Transform* modelPointer = &model)
			fixed (Hit* hitPointer = &hit)
			{
				return Native.sr_3d_pick_mesh(self, mesh.Live(nameof(mesh)), pose.HasValue ? &poseValue : null, modelPointer, hitPointer);
			}
		}

		/// <summary>Tests whether the ray hits a pixel drawn for the sprite by the camera, at a t from ray.near to hit.t.
		/// If so, it updates hit. A keyed pixel or a clear bit in a bitmap is not drawn, so a ray through it misses the
		/// sprite and may hit an object behind it. Use the same hit record when checking sprites and meshes in turn; it
		/// retains the nearest hit:</summary>
		/// <remarks><para>- The ray meets the sprite in the camera-facing plane at the sprite's depth. A ray from
		/// Camera.Ray() meets it at that depth from the camera. The hit point is projected into the viewport; the sprite
		/// is hit if drawing it would cover the nearest pixel centre. The returned texel is the one drawn at that
		/// pixel.</para><para>- This applies to scaled and unscaled sprites under either projection. An unscaled sprite
		/// is tested at the size the camera draws it, regardless of distance. A custom ray, such as a line of sight, is
		/// tested against the rectangle visible to the camera at the sprite's depth.</para><para>- A sprite that drawing
		/// would drop is not hit: this includes sprites nearer than the near plane, too large or small to draw, fully
		/// faded (fade 255) or outside the viewport. Alpha texels with value 0 and keyed pixels are not hit. A ray
		/// parallel to the sprite's plane does not hit it. Compositing is ignored, so a sprite drawn over everything
		/// (Compositing.DepthTestOff) is still hit at its depth.</para><para>- The function allocates nothing and only
		/// reads the sprite, its sheet and image, so it can run while they are drawn or on several threads at
		/// once.</para></remarks>
		/// <param name="camera">The camera (Camera) the sprite is drawn with, perspective or orthographic.</param>
		/// <param name="sprite">The sprite and its position (SpriteInstance), as Backbuffer.DrawSprites() takes
		/// them.</param>
		/// <param name="hit">The hit record. Its t is the farthest distance to search; if the sprite is hit nearer, all
		/// fields are set.</param>
		/// <returns>True if the sprite was hit nearer than the previous hit.t, and hit was updated.</returns>
		public readonly bool PickSprite(in Camera camera, in SpriteInstance sprite, ref Hit hit)
		{
			fixed (Ray* self = &this)
			fixed (Camera* cameraPointer = &camera)
			fixed (SpriteInstance* spritePointer = &sprite)
			fixed (Hit* hitPointer = &hit)
			{
				return Native.sr_3d_pick_sprite(self, cameraPointer, spritePointer, hitPointer);
			}
		}
	}

	public unsafe partial struct Hit
	{
		/// <summary>Gives a mesh's texture coordinates where a ray hit it: its vertices' texcoords0 blended by the hit's
		/// weights, scaled by texcoords0_scale, then scaled and offset as the material says (Material.texcoordScale and
		/// texcoord_offset). The texel under the hit is at u times the diffuse map's width and v times its height, from
		/// its top left corner; coordinates outside 0 to 1 repeat the map or are clamped to it, as the material's
		/// texture_wrap says.</summary>
		/// <param name="mesh">The mesh (Mesh) the hit was picked on with Ray.PickMesh().</param>
		/// <param name="material">The material that the submesh hit was drawn with in place of its own, or null for its
		/// own.</param>
		public readonly Vector2 Texcoords(Ref<Mesh> mesh, Material? material)
		{
			Material materialValue = material.GetValueOrDefault();
			Vector2 uvValue;
			fixed (Hit* self = &this)
			{
				Native.sr_3d_hit_texcoords(mesh.Live(nameof(mesh)), self, material.HasValue ? &materialValue : null, (Fixed*)&uvValue);
				return uvValue;
			}
		}
	}

	public unsafe partial struct Prefab
	{
		/// <summary>Finds a prefab's node by its id. Its index is the same in every instance: Node.NodeAt() gives an
		/// instance's node from it with no search.</summary>
		/// <param name="id">The id.</param>
		/// <returns>The index of the first node with the id, or 0 if there is none or the id is 0.</returns>
		public readonly uint FindNode(uint id)
		{
			fixed (Prefab* self = &this)
			{
				return Native.sr_3d_prefab_node_find(self, id);
			}
		}
	}
}
