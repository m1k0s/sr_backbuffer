#if !UNITY_EDITOR && ENABLE_IL2CPP && (UNITY_IOS || UNITY_ANDROID || UNITY_WEBGL)
#define SR_COMPILED_IN
#endif
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using UnityEngine;

[assembly: InternalsVisibleTo("SrBackbuffer.Editor")]
[assembly: InternalsVisibleTo("BindingsCheck")]
[assembly: InternalsVisibleTo("InspectorCheck")]

namespace SR
{
	/// <summary>An assert of the library's that failed: the call broke its contract, and did nothing more.</summary>
	public sealed class AssertException : Exception
	{
		internal AssertException(string message) : base(message) { }
	}

	/// <summary>
	/// The library in C (native/sr_unity.c), and what the generated methods need. native/build.sh builds
	/// two of it into Plugins/ for each pixel format: with asserts for the editor and Development Builds,
	/// and without for other players, each of which ships with its own (Editor/PlayerLibraries.cs), found by
	/// DllImport. The editor loads it from its file (LibraryFile.cs), and a rebuilt one takes its place at
	/// the next script reload. On iOS, Android and the Web, IL2CPP compiles it into the player from Source/.
	/// </summary>
#if UNITY_6000_7_OR_NEWER
	[Unity.Scripting.LifecycleManagement.NoAutoStaticsCleanup]	// The library stays loaded through Play Mode.
#endif
	internal static unsafe class Library
	{
		/// <summary>The library's name in this project's pixel format, without asserts and with them.</summary>
#if SR_PIXEL_RGB565
		public const string Release = "sr_unity_rgb565", Development = "sr_unity_rgb565_development";
#else
		public const string Release = "sr_unity", Development = "sr_unity_development";
#endif

		// Unity 6000.7 deprecates DEVELOPMENT_BUILD, but which library a player ships with goes by it.
#pragma warning disable UAC0009
#if SR_COMPILED_IN
		[DllImport("__Internal")] private static extern Exports* sr_unity_library();
#elif UNITY_STANDALONE && DEVELOPMENT_BUILD && !UNITY_EDITOR
		[DllImport(Development)] private static extern Exports* sr_unity_library();
#elif UNITY_STANDALONE && !UNITY_EDITOR
		[DllImport(Release)] private static extern Exports* sr_unity_library();
#endif
#pragma warning restore UAC0009

		// sr_unity.h's sr_unity_library_t.
		[StructLayout(LayoutKind.Sequential)]
		private struct Exports
		{
			public uint hash;
			public uint functionsCount;
			public void** functions;
			public uint layoutsCount;
			public uint* layouts;
		}

		private static Exports* _exports = null;
		private static void** _functions = null;

		/// <summary>The C function at an index of Native.cs's.</summary>
		[MethodImpl(MethodImplOptions.AggressiveInlining)]
		public static void* Function(int index)
		{
			if (_functions == null) { Load(); }
			return _functions[index];
		}

		// Whether a library is there and was built from the headers that the C# was made from.
		private static bool Fits(Exports* exports) => exports != null && exports->hash == Native.Hash && exports->functionsCount == Native.FunctionsCount;

#if UNITY_EDITOR
		private static LibraryFile _library;
		private static DateTime _built;

		/// <summary>Where the library is.</summary>
		public static string path
		{
			get => _path ??= Path.GetFullPath(Path.Combine(UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(Library).Assembly).resolvedPath,
				"Runtime", "Plugins", LibraryFile.Name(Development)));
			set => _path = value;
		}
		private static string _path;

		/// <summary>The file that is loaded, a copy of path's on Windows, or null before the first call.</summary>
		public static string loaded => _library?.loaded;

		/// <summary>Whether there is a library to load.</summary>
		public static bool exists => File.Exists(path);

		/// <summary>When the library that is loaded was built, or the one that would be if none is: default for none.</summary>
		public static DateTime built => _library != null ? _built : exists ? File.GetLastWriteTimeUtc(path) : default;

		private static void Load()
		{
			if (!exists) { throw new FileNotFoundException($"SR's library isn't built: {BuildIt}.", path); }
			_built = File.GetLastWriteTimeUtc(path);
			_library = new LibraryFile(path);
			var get = _library.Find("sr_unity_library");
			var exports = get != IntPtr.Zero ? ((delegate* unmanaged[Cdecl]<Exports*>)get)() : null;
			if (!Fits(exports))
			{
				_library.Dispose();
				_library = null;
				throw new IOException($"SR's library is of other headers than its C#: {BuildIt}.");
			}
			_exports = exports;
			_functions = exports->functions;
		}

		// How, in a checkout. A package that came in one file has its libraries in it.
		private static string BuildIt => "run unity_exporter/native/build.sh (build.bat on Windows) in sr_backbuffer's checkout, or press Build It in Window > SR > Live View";
#elif UNITY_STANDALONE || SR_COMPILED_IN
		private static void Load()
		{
			var exports = sr_unity_library();
			if (!Fits(exports))
			{
				var what = exports == null ? "isn't in this player" : "is of other headers than its C#";
				throw new InvalidOperationException($"SR's library {what}: run unity_exporter/native/build.sh (build.bat on Windows) in sr_backbuffer's checkout, and build the player again.");
			}
			_exports = exports;
			_functions = exports->functions;
		}
#else
		/// <summary>Whether there is a library to load.</summary>
		public static bool exists => false;

		/// <summary>When the library was built: default for none.</summary>
		public static DateTime built => default;

		/// <summary>Does nothing where there is none.</summary>
		public static void ReloadIfRebuilt() { }

		private static void Load() => throw new PlatformNotSupportedException(
#if UNITY_ANDROID
			"SR's library is compiled into an Android player by IL2CPP, not Mono: choose it in Project Settings > Player > Scripting Backend.");
#else
			"SR's library is for players on macOS, Windows, Linux, iOS, Android and the Web alone.");
#endif
#endif

		/// <summary>Each struct's size and then its fields' offsets, as C lays them out, for BindingsCheck.cs.</summary>
		public static uint[] Layouts()
		{
			if (_functions == null) { Load(); }
			return new Span<uint>(_exports->layouts, (int)_exports->layoutsCount).ToArray();
		}

#if UNITY_EDITOR
		/// <summary>Frees all that the library has allocated and closes it. The next call loads it again.</summary>
		public static void Close()
		{
			if (_library == null) { return; }
			Native.sr_unity_free_all();
			_functions = null;
			_exports = null;
			_library.Dispose();
			_library = null;
			lock (_made) { _made.Clear(); }
		}
#endif

		/// <summary>What to throw for a function in which an assert failed.</summary>
		public static Exception Failed(string function)
		{
			return new AssertException($"{function}(): {Text(Native.sr_unity_error())}");
		}

		// Objects ---------------------------------------------------------------------------------

		// What was made and not yet disposed of, by its kind.
		private static readonly Dictionary<IntPtr, string> _made = new ();

		/// <summary>Notes an object that was just made, for Disposing(), and gives it back.</summary>
		public static T* Created<T>(T* native, string kind) where T : unmanaged
		{
			if (native == null) { throw new OutOfMemoryException($"There was no memory for the SR.{kind}."); }
			lock (_made) { _made[(IntPtr)native] = kind; }
			return native;
		}

		/// <summary>Whether there is an object to destroy: not for null, which is let be.</summary>
		public static bool Disposing<T>(T* native, string kind) where T : unmanaged
		{
			if (native == null) { return false; }
			lock (_made)
			{
				if (_made.TryGetValue((IntPtr)native, out var made) && made == kind) { return _made.Remove((IntPtr)native); }
			}
			throw new InvalidOperationException($"This SR.{kind} was disposed of already, or isn't yours to dispose of, as a pack's textures aren't, nor an SR.Pack's assets.");
		}

		/// <summary>How many objects of each kind haven't been disposed of, as text, or null for none.</summary>
		public static string Undisposed()
		{
			var counts = new SortedDictionary<string, int>();
			lock (_made)
			{
				foreach (var kind in _made.Values)
				{
					counts.TryGetValue(kind, out int count);
					counts[kind] = count + 1;
				}
			}
			counts.Remove(PackKind);
			if (counts.Count == 0) { return null; }
			var texts = new List<string>();
			foreach (var pair in counts) { texts.Add($"{pair.Value} SR.{pair.Key}"); }
			return string.Join(", ", texts);
		}

		/// <summary>The assets of an SR.Pack, which stay until the scripts are reloaded.</summary>
		public const string PackKind = "Pack";

		// What sr_unity.c marks a freed block with.
		private const ulong Dead = 0xdeadb10cdeadb10c;

		/// <summary>An object that is about to be used, or what to say if it can't be.</summary>
		[MethodImpl(MethodImplOptions.AggressiveInlining)]
		public static T* Live<T>(T* native, string kind) where T : unmanaged
		{
			if (native == null || ((ulong*)native)[-1] == Dead) { Refuse(native == null, kind); }
			return native;
		}

		private static void Refuse(bool isNull, string kind)
		{
			if (isNull) { throw new InvalidOperationException($"There is no SR.{kind} here: it was never made, or was disposed of."); }
			throw new ObjectDisposedException($"SR.{kind}", "It was disposed of through another copy of this handle.");
		}

#if UNITY_EDITOR
		[UnityEditor.InitializeOnLoadMethod]
		private static void Watch()
		{
			// After every OnDisable, where what is still to be disposed of is: Unity's own event for a
			// reload comes before them.
			AppDomain.CurrentDomain.DomainUnload += (_, _) =>
			{
				var undisposed = Undisposed();
				if (undisposed != null) { Debug.LogWarning($"SR: {undisposed} not disposed of before the scripts were reloaded. Call Dispose() on each, such as in OnDisable()."); }
				Close();
			};
			UnityEditor.EditorApplication.focusChanged += focused =>
			{
				if (focused && !UnityEditor.EditorApplication.isPlayingOrWillChangePlaymode) { ReloadIfRebuilt(); }
			};
		}

		/// <summary>Reloads the scripts, and so the library, if its file has changed since it was loaded.</summary>
		public static void ReloadIfRebuilt()
		{
			if (_library != null && File.Exists(path) && File.GetLastWriteTimeUtc(path) != _built) { UnityEditor.EditorUtility.RequestScriptReload(); }
		}
#endif

		// Values ----------------------------------------------------------------------------------

		public static short Short(int value, string name) => value == (short)value ? (short)value : throw OutOfRange(value, name, short.MinValue, short.MaxValue);
		public static ushort Ushort(int value, string name) => value == (ushort)value ? (ushort)value : throw OutOfRange(value, name, ushort.MinValue, ushort.MaxValue);
		public static byte Byte(int value, string name) => value == (byte)value ? (byte)value : throw OutOfRange(value, name, byte.MinValue, byte.MaxValue);

		private static Exception OutOfRange(int value, string name, int min, int max)
		{
			return new ArgumentOutOfRangeException(name, value, $"It must be from {min} to {max}.");
		}

		/// <summary>An index in an array, or an exception if it is outside it.</summary>
		public static int Index(int index, int length) => (uint)index < (uint)length ? index : throw new IndexOutOfRangeException();

		/// <summary>Refuses an array that is there and has too few entries.</summary>
		public static void AtLeast(int length, int needed, string name)
		{
			if (length != 0 && length < needed) { throw new ArgumentException($"It has {length} entries and needs {needed}.", name); }
		}

		public static uint Argb(Color32 color) => (uint)color.a << 24 | (uint)color.r << 16 | (uint)color.g << 8 | color.b;

		// Text ------------------------------------------------------------------------------------

		/// <summary>The most bytes of text that a call keeps on the stack.</summary>
		public const int StackSize = 256;

		public static string Text(byte* text) => text != null ? Marshal.PtrToStringUTF8((IntPtr)text) : null;

		/// <summary>Writes text as the library draws it: a byte a character, and '?' for one that Latin-1 hasn't.</summary>
		public static void Latin1(ReadOnlySpan<char> text, Span<byte> bytes)
		{
			for (int i = 0; i < text.Length; ++i) { bytes[i] = text[i] <= 0xff ? (byte)text[i] : (byte)'?'; }
		}

		/// <summary>How many bytes Utf8() writes.</summary>
		public static int Utf8Size(ReadOnlySpan<char> text) => System.Text.Encoding.UTF8.GetByteCount(text) + 1;

		/// <summary>Writes a name as packs hold them, with a 0 after it.</summary>
		public static void Utf8(ReadOnlySpan<char> text, Span<byte> bytes)
		{
			bytes[System.Text.Encoding.UTF8.GetBytes(text, bytes)] = 0;
		}
	}
}
