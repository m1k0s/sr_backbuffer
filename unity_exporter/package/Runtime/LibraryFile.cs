#if UNITY_EDITOR
using System;
using System.IO;
using System.Runtime.InteropServices;

namespace SR
{
	/// <summary>
	/// A library that the editor loads by hand from its file, not by DllImport, as Unity keeps a DllImport's
	/// until it quits: once this is disposed of, a rebuilt one can be loaded in its place.
	/// </summary>
	internal sealed class LibraryFile : IDisposable
	{
		private IntPtr _library;

		/// <summary>The file that is loaded: on Windows, a copy of the one that was asked for.</summary>
		public string loaded { get; }

		/// <summary>The name of a library's file, such as libsr_view.dylib for "sr_view".</summary>
		public static string Name(string library)
		{
#if UNITY_EDITOR_WIN
			return library + ".dll";
#elif UNITY_EDITOR_OSX
			return $"lib{library}.dylib";
#else
			return $"lib{library}.so";
#endif
		}

		/// <summary>Loads the library at path, or throws an IOException that says why it can't.</summary>
		public LibraryFile(string path)
		{
#if UNITY_EDITOR_WIN
			// Windows won't replace a file that is loaded, so a build would fail. The project's Temp folder,
			// in the folder that the editor runs in, goes when Unity quits.
			loaded = Path.GetFullPath(Path.Combine("Temp", $"{Path.GetFileNameWithoutExtension(path)}-{Guid.NewGuid():N}.dll"));
			Directory.CreateDirectory(Path.GetDirectoryName(loaded));
			File.Copy(path, loaded);
			_library = LoadLibraryW(loaded);
			if (_library != IntPtr.Zero) { return; }
			var why = new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error()).Message;
			File.Delete(loaded);
			throw new IOException($"{path}: {why}");
#else
			loaded = path;
			// Mono finds a function at its first call, which clears the error that dlerror() has: so find it first.
			dlerror();
			_library = dlopen(path, Now | Local);
			if (_library == IntPtr.Zero) { throw new IOException(Marshal.PtrToStringAnsi(dlerror())); }
#endif
		}

		/// <summary>The address of a function, or zero if the library has none of that name.</summary>
		public IntPtr Find(string function)
		{
#if UNITY_EDITOR_WIN
			return GetProcAddress(_library, function);
#else
			return dlsym(_library, function);
#endif
		}

		/// <summary>Closes the library, whose functions are gone after it.</summary>
		public void Dispose()
		{
			if (_library == IntPtr.Zero) { return; }
#if UNITY_EDITOR_WIN
			FreeLibrary(_library);
			// A virus scanner may have it open. Then it goes with the folder.
			try { File.Delete(loaded); }
			catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
#else
			dlclose(_library);
#endif
			_library = IntPtr.Zero;
		}

#if UNITY_EDITOR_WIN
		[DllImport("kernel32", CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)] private static extern IntPtr LoadLibraryW(string path);
		[DllImport("kernel32", CharSet = CharSet.Ansi, ExactSpelling = true)] private static extern IntPtr GetProcAddress(IntPtr library, string name);
		[DllImport("kernel32", ExactSpelling = true)] private static extern int FreeLibrary(IntPtr library);
#else
#if UNITY_EDITOR_OSX
		private const string LibSystem = "/usr/lib/libSystem.B.dylib";
		private const int Now = 2, Local = 4;
#else
		// Newer versions of glibc have these in libc.so.6, which this one brings with it.
		private const string LibSystem = "libdl.so.2";
		private const int Now = 2, Local = 0;
#endif
		[DllImport(LibSystem)] private static extern IntPtr dlopen(string path, int mode);
		[DllImport(LibSystem)] private static extern IntPtr dlsym(IntPtr library, string name);
		[DllImport(LibSystem)] private static extern int dlclose(IntPtr library);
		[DllImport(LibSystem)] private static extern IntPtr dlerror();
#endif
	}
}
#endif
