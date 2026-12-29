using System;
using System.IO;
using System.Runtime.InteropServices;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// The live view's library (native/sr_view.c, which says what its functions do), as
	/// native/build.sh made it. It is loaded by hand, not by DllImport, as Unity keeps a DllImport's
	/// library until it quits: a rebuilt one takes the place of this once this is disposed of.
	/// What returns a string returns null, or what went wrong.
	/// </summary>
	internal sealed class NativeView : IDisposable
	{
		private const string LibSystem = "/usr/lib/libSystem.B.dylib";
		private const int Now = 2, Local = 4;
		[DllImport(LibSystem)] private static extern IntPtr dlopen(string path, int mode);
		[DllImport(LibSystem)] private static extern IntPtr dlsym(IntPtr library, string name);
		[DllImport(LibSystem)] private static extern int dlclose(IntPtr library);
		[DllImport(LibSystem)] private static extern IntPtr dlerror();

		private delegate IntPtr CreateFunction();
		private delegate void DestroyFunction(IntPtr view);
		private delegate IntPtr LoadFunction(IntPtr view, byte[] pack, uint size);
		[return: MarshalAs(UnmanagedType.U1)] private delegate bool HasCameraFunction(IntPtr view);
		private delegate IntPtr RestartFunction(IntPtr view);
		private delegate IntPtr AdvanceFunction(IntPtr view, int seconds);
		private delegate IntPtr DrawFunction(IntPtr view, int width, int height, int[] camera, uint[] pixels);

		private IntPtr _library, _view;
		private readonly DestroyFunction _destroy;
		private readonly LoadFunction _load;
		private readonly HasCameraFunction _hasCamera;
		private readonly RestartFunction _restart;
		private readonly AdvanceFunction _advance;
		private readonly DrawFunction _draw;

		/// <summary>Loads the library at path, or throws an IOException that says why it can't.</summary>
		public NativeView(string path)
		{
			// Mono finds a function at its first call, which clears the error that dlerror() has: so find it first.
			dlerror();
			_library = dlopen(path, Now | Local);
			if (_library == IntPtr.Zero) { throw new IOException(Text(dlerror())); }
			try
			{
				_destroy = Function<DestroyFunction>("sr_view_destroy");
				_load = Function<LoadFunction>("sr_view_load");
				_hasCamera = Function<HasCameraFunction>("sr_view_has_camera");
				_restart = Function<RestartFunction>("sr_view_restart");
				_advance = Function<AdvanceFunction>("sr_view_advance");
				_draw = Function<DrawFunction>("sr_view_draw");
				_view = Function<CreateFunction>("sr_view_create")();
				if (_view == IntPtr.Zero) { throw new IOException("out of memory"); }
			}
			catch
			{
				Dispose();
				throw;
			}
		}

		public void Dispose()
		{
			if (_view != IntPtr.Zero) { _destroy(_view); }
			if (_library != IntPtr.Zero) { dlclose(_library); }
			_view = _library = IntPtr.Zero;
		}

		public bool HasCamera => _hasCamera(_view);
		public string Load(byte[] pack) => Text(_load(_view, pack, (uint)pack.Length));
		public string Restart() => Text(_restart(_view));
		public string Advance(int seconds) => Text(_advance(_view, seconds));

		/// <summary>
		/// Draws into width * height pixels, as a BGRA32 texture holds them. camera is an
		/// sr_view_camera_t's 17 numbers, or null for the scene's own.
		/// </summary>
		public string Draw(int width, int height, int[] camera, uint[] pixels) => Text(_draw(_view, width, height, camera, pixels));

		private T Function<T>(string name) where T : Delegate
		{
			var address = dlsym(_library, name);
			if (address == IntPtr.Zero) { throw new IOException($"it has no {name}: build it again"); }
			return Marshal.GetDelegateForFunctionPointer<T>(address);
		}

		private static string Text(IntPtr text) => Marshal.PtrToStringAnsi(text);
	}
}
