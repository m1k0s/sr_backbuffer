using System;
using UnityEngine;

namespace SR
{
	/// <summary>
	/// A pixmap to draw into, its z-buffer and the Texture2D that shows it in Unity. Draw into backbuffer, then
	/// call Present(). SR.Screen has one, which it presents each frame.
	/// </summary>
	/// <remarks>
	/// It is an sr_display_t in C, so 3D drawn into it is queued, then drawn together on Threads.count threads: at the
	/// next 2D call, or in Present(). Until then, leave the meshes, materials and textures that it uses as they are,
	/// and the fog that a world's fog refers to. A material or fog passed by value is copied, and Dispose() draws
	/// what is queued before it destroys anything.
	/// An assert that fails in that drawing is thrown by the call that draws, and the rest of the queue is dropped.
	/// </remarks>
	public sealed unsafe class Display : IDisposable
	{
		private Native.sr_display_t* _display;

		/// <summary>What to draw into. It is this display's to dispose of.</summary>
		public readonly Backbuffer backbuffer;

		/// <summary>The z-buffer to draw 3D with, or one that doesn't exist.</summary>
		public readonly ZBuffer zBuffer;

		/// <summary>What Present() copies the backbuffer into: BGRA32 in every pixel format. This destroys it.</summary>
		public readonly Texture2D texture;

		/// <param name="withZBuffer">Whether to make a z-buffer, which 3D needs.</param>
		public Display(int width, int height, bool withZBuffer = true)
		{
			_display = Library.Created(Native.sr_unity_display_create(Library.Ushort(width, nameof(width)), Library.Ushort(height, nameof(height))), "Display");
			backbuffer = _display->backbuffer;
			if (withZBuffer) { zBuffer = new ZBuffer(width, height); }
			texture = new Texture2D(width, height, TextureFormat.BGRA32, false)
			{
				name = "SR.Display", filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp, hideFlags = HideFlags.HideAndDontSave,
			};
		}

		/// <summary>Draws what is queued, and copies what was drawn into the texture.</summary>
		public void Present()
		{
			fixed (uint* pixels = texture.GetRawTextureData<uint>().AsSpan()) { Native.sr_unity_display_present(Library.Live(_display, "Display"), pixels); }
			texture.Apply(false);
		}

		public void Dispose()
		{
			var disposed = _display;
			_display = null;
			if (!Library.Disposing(disposed, "Display")) { return; }
			// Through a copy, as the field must stay as it is.
			var depths = zBuffer;
			// Another display's queue may draw with this one's pixels.
			try { Native.sr_unity_draw_queued(); }
			finally
			{
				Native.sr_display_destroy(disposed);
				depths.Dispose();
				// Destroy() waits for the end of the frame, which doesn't come as Play Mode ends.
				UnityEngine.Object.DestroyImmediate(texture);
			}
		}
	}
}
