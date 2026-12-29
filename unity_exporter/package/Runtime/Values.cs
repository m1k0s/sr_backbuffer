using System;
using System.Globalization;
using System.Runtime.InteropServices;
using Unity.Collections;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;

namespace SR
{
	/// <summary>
	/// The library's number: 20.12 fixed point (sr_fixed_t), from -524288 to just under 524288 in steps of
	/// 1/4096. A float or an int becomes one by itself, and one becomes a float or an int by a cast.
	/// </summary>
	[StructLayout(LayoutKind.Sequential)]
	public readonly partial struct Fixed : IEquatable<Fixed>, IComparable<Fixed>
	{
		/// <summary>The number of fraction bits (SR_FIXED_SHIFT).</summary>
		public const int Shift = 12;

		/// <summary>The number times 4096.</summary>
		public readonly int bits;

		/// <summary>The number that is bits / 4096.</summary>
		public Fixed(int bits) => this.bits = bits;

		public static readonly Fixed MaxValue = new (int.MaxValue);
		public static readonly Fixed MinValue = new (int.MinValue);
		/// <summary>The smallest number over 0.</summary>
		public static readonly Fixed Epsilon = new (1);

		/// <summary>The nearest one to a float, which is cut to the range that there is. NaN gives 0.</summary>
		public static implicit operator Fixed(float value)
		{
			double scaled = Math.Round(value * (double)(1 << Shift));
			return new Fixed(scaled >= int.MaxValue ? int.MaxValue : scaled <= int.MinValue ? int.MinValue : double.IsNaN(scaled) ? 0 : (int)scaled);
		}

		/// <summary>An int, which must be from -524288 to 524287.</summary>
		public static implicit operator Fixed(int value) => new (checked(value * (1 << Shift)));

		public static explicit operator float(Fixed value) => value.bits * (1.0f / (1 << Shift));

		/// <summary>Rounds down (SR_FIXED_TO_INT32()).</summary>
		public static explicit operator int(Fixed value) => value.bits >> Shift;

		public static Fixed operator +(Fixed a, Fixed b) => new (a.bits + b.bits);
		public static Fixed operator -(Fixed a, Fixed b) => new (a.bits - b.bits);
		public static Fixed operator -(Fixed a) => new (-a.bits);
		public static Fixed operator *(Fixed a, Fixed b) => new ((int)((long)a.bits * b.bits >> Shift));
		public static Fixed operator /(Fixed a, Fixed b) => new ((int)((long)a.bits * (1 << Shift) / b.bits));
		public static bool operator ==(Fixed a, Fixed b) => a.bits == b.bits;
		public static bool operator !=(Fixed a, Fixed b) => a.bits != b.bits;
		public static bool operator <(Fixed a, Fixed b) => a.bits < b.bits;
		public static bool operator >(Fixed a, Fixed b) => a.bits > b.bits;
		public static bool operator <=(Fixed a, Fixed b) => a.bits <= b.bits;
		public static bool operator >=(Fixed a, Fixed b) => a.bits >= b.bits;

		public int CompareTo(Fixed other) => bits.CompareTo(other.bits);
		public bool Equals(Fixed other) => bits == other.bits;
		public override bool Equals(object other) => other is Fixed same && Equals(same);
		public override int GetHashCode() => bits;
		public override string ToString() => ((float)this).ToString(CultureInfo.InvariantCulture);

		/// <summary>Interpolates arrays of the same length: result = a + (b - a) * f.</summary>
		/// <param name="f">How far from a to b, from 0 to 1.</param>
		public static unsafe void LinearInterpolate(ReadOnlySpan<Fixed> a, ReadOnlySpan<Fixed> b, Fixed f, Span<Fixed> result)
		{
			if (a.Length != result.Length || b.Length != result.Length) { throw new ArgumentException("The arrays' lengths differ."); }
			fixed (Fixed* aPointer = a, bPointer = b, resultPointer = result)
			{
				Native.sr_3d_linear_interpolate(resultPointer, aPointer, bPointer, f, (uint)result.Length);
			}
		}
	}

#if SR_PIXEL_RGB565_SWAPPED
#error SR_PIXEL_RGB565_SWAPPED is for a board's panel. In Unity, define SR_PIXEL_RGB565, which has the same colours.
#endif

	/// <summary>
	/// A colour as a pixmap holds it (sr_pixel_t), in the project's pixel format: SR_PIXEL_XRGB8888, or a board's
	/// SR_PIXEL_RGB565 if that is among its scripting define symbols. Unity's Color and Color32 become one by
	/// themselves, without their alpha, and in RGB565 without the low bits that it has no room for: compare two
	/// pixels, not a pixel's Color32 with the one that it was made from.
	/// </summary>
	[StructLayout(LayoutKind.Sequential)]
	public readonly struct Pixel : IEquatable<Pixel>
	{
#if SR_PIXEL_RGB565
		/// <summary>Red in bits 11 to 15, green in 5 to 10 and blue in 0 to 4. In SR_PIXEL_XRGB8888 it is a uint, laid out otherwise.</summary>
		public readonly ushort bits;

		public Pixel(ushort bits) => this.bits = bits;
		public Pixel(byte r, byte g, byte b) => bits = (ushort)(r >> 3 << 11 | g >> 2 << 5 | b >> 3);

		// The low bits are each channel's top ones again, so that white stays white, as in SR.Display's texture.
		public static implicit operator Color32(Pixel pixel)
		{
			int r = pixel.bits >> 11, g = pixel.bits >> 5 & 63, b = pixel.bits & 31;
			return new Color32((byte)(r << 3 | r >> 2), (byte)(g << 2 | g >> 4), (byte)(b << 3 | b >> 2), 255);
		}

		public override string ToString() => $"0x{bits:x4}";
#else
		/// <summary>0x00RRGGBB. In SR_PIXEL_RGB565 it is a ushort, laid out otherwise.</summary>
		public readonly uint bits;

		public Pixel(uint bits) => this.bits = bits;
		public Pixel(byte r, byte g, byte b) => bits = (uint)r << 16 | (uint)g << 8 | b;

		public static implicit operator Color32(Pixel pixel) => new ((byte)(pixel.bits >> 16), (byte)(pixel.bits >> 8), (byte)pixel.bits, 255);

		public override string ToString() => $"#{bits:x6}";
#endif

		public static implicit operator Pixel(Color32 color) => new (color.r, color.g, color.b);
		public static implicit operator Pixel(UnityEngine.Color color) => (Color32)color;
		public static implicit operator UnityEngine.Color(Pixel pixel) => (Color32)pixel;

		public static bool operator ==(Pixel a, Pixel b) => a.bits == b.bits;
		public static bool operator !=(Pixel a, Pixel b) => a.bits != b.bits;
		public bool Equals(Pixel other) => bits == other.bits;
		public override bool Equals(object other) => other is Pixel same && Equals(same);
		public override int GetHashCode() => (int)bits;
	}

	/// <summary>A point of a polygon or a line, in pixels.</summary>
	[StructLayout(LayoutKind.Sequential)]
	public struct Point
	{
		public short x, y;

		public Point(int x, int y)
		{
			this.x = Library.Short(x, nameof(x));
			this.y = Library.Short(y, nameof(y));
		}
	}

	/// <summary>Two numbers, as C's sr_fixed_t[2].</summary>
	[StructLayout(LayoutKind.Sequential)]
	public struct Vector2
	{
		public Fixed x, y;

		public Vector2(Fixed x, Fixed y)
		{
			this.x = x;
			this.y = y;
		}

		public override readonly string ToString() => $"({x}, {y})";
	}

	/// <summary>
	/// A point or a direction, as C's sr_fixed_t[3]. The library's z is towards the viewer and Unity's away
	/// from it: Convert turns one into the other.
	/// </summary>
	[StructLayout(LayoutKind.Sequential)]
	public struct Vector3
	{
		public Fixed x, y, z;

		public Vector3(Fixed x, Fixed y, Fixed z)
		{
			this.x = x;
			this.y = y;
			this.z = z;
		}

		public static Vector3 operator +(in Vector3 a, in Vector3 b) => new (a.x + b.x, a.y + b.y, a.z + b.z);
		public static Vector3 operator -(in Vector3 a, in Vector3 b) => new (a.x - b.x, a.y - b.y, a.z - b.z);
		public static Vector3 operator *(in Vector3 a, Fixed b) => new (a.x * b, a.y * b, a.z * b);

		public override readonly string ToString() => $"({x}, {y}, {z})";
	}

	/// <summary>A rotation and scale, as C's sr_fixed_t[3][3].</summary>
	[StructLayout(LayoutKind.Sequential)]
	public unsafe struct Matrix3
	{
		private Fixed _m00, _m01, _m02, _m10, _m11, _m12, _m20, _m21, _m22;

		public Fixed this[int row, int column]
		{
			readonly get { fixed (Fixed* first = &_m00) { return first[Library.Index(row, 3) * 3 + Library.Index(column, 3)]; } }
			set { fixed (Fixed* first = &_m00) { first[Library.Index(row, 3) * 3 + Library.Index(column, 3)] = value; } }
		}
	}

	/// <summary>Red, green and blue from 0 to 255, as C's uint8_t[3].</summary>
	[StructLayout(LayoutKind.Sequential)]
	public struct ColorRGB
	{
		public byte r, g, b;

		public static implicit operator ColorRGB(Color32 color) => new () { r = color.r, g = color.g, b = color.b };
		public static implicit operator ColorRGB(UnityEngine.Color color) => (Color32)color;
	}

	/// <summary>Red, green, blue and alpha from 0 to 255, as C's uint8_t[4].</summary>
	[StructLayout(LayoutKind.Sequential)]
	public struct ColorRGBA
	{
		public byte r, g, b, a;

		public static implicit operator ColorRGBA(Color32 color) => new () { r = color.r, g = color.g, b = color.b, a = color.a };
		public static implicit operator ColorRGBA(UnityEngine.Color color) => (Color32)color;
	}

	public partial struct Color
	{
		public Color(Fixed r, Fixed g, Fixed b)
		{
			this.r = r;
			this.g = g;
			this.b = b;
		}

		/// <summary>Unity's colour as it is, channels over 1 too, without its alpha.</summary>
		public static implicit operator Color(UnityEngine.Color color) => new (color.r, color.g, color.b);
		public static explicit operator UnityEngine.Color(Color color) => new ((float)color.r, (float)color.g, (float)color.b);
	}

	/// <summary>
	/// The address of one or more of the library's structs, such as an asset of a pack's. It says nothing of how
	/// many there are, nor when they go: whatever gave it does. default is none, C's NULL.
	/// </summary>
	public readonly unsafe struct Ref<T> : IEquatable<Ref<T>> where T : unmanaged
	{
		/// <summary>The address, for Native's functions.</summary>
		public readonly T* pointer;

		public Ref(T* pointer) => this.pointer = pointer;

		public bool exists => pointer != null;

		/// <summary>The struct itself, to read or to change in place. An asset is shared by all that draw it.</summary>
		public ref T value => ref *Live("this");

		/// <summary>The one at an index, where there are several. The index isn't checked.</summary>
		public ref T this[int index] => ref Live("this")[index];

		internal T* Live(string name)
		{
			return pointer != null ? pointer : throw new ArgumentNullException(name, $"This SR.Ref<{typeof(T).Name}> is default: there is nothing there.");
		}

		public bool Equals(Ref<T> other) => pointer == other.pointer;
		public override bool Equals(object other) => other is Ref<T> same && Equals(same);
		public override int GetHashCode() => ((IntPtr)pointer).GetHashCode();
		public static bool operator ==(Ref<T> a, Ref<T> b) => a.Equals(b);
		public static bool operator !=(Ref<T> a, Ref<T> b) => !a.Equals(b);
	}

	/// <summary>Makes a Ref of a game's own memory.</summary>
	public static unsafe class Ref
	{
		/// <summary>The array's first entry. The array must outlive the Ref and all that holds it.</summary>
		public static Ref<T> Of<T>(NativeArray<T> array) where T : unmanaged
		{
			return new Ref<T>(array.Length > 0 ? (T*)array.GetUnsafePtr() : null);
		}
	}
}
