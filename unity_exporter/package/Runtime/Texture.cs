using System;
using UnityEngine;

namespace SR
{
	/// <summary>
	/// A pixmap to draw into, its z-buffer and the Texture2D that shows it in Unity. Draw into backbuffer, then
	/// call Present(). SR.Screen is one that is drawn each frame.
	/// </summary>
	public sealed class Texture : IDisposable
	{
		/// <summary>What to draw into.</summary>
		public readonly Backbuffer backbuffer;

		/// <summary>The z-buffer to draw 3D with, or one that doesn't exist.</summary>
		public readonly ZBuffer zBuffer;

		/// <summary>What Present() copies the backbuffer into. This destroys it.</summary>
		public readonly Texture2D texture;

		/// <param name="withZBuffer">Whether to make a z-buffer, which 3D needs.</param>
		public Texture(int width, int height, bool withZBuffer = true)
		{
			backbuffer = new Backbuffer(width, height);
			if (withZBuffer) { zBuffer = new ZBuffer(width, height); }
			texture = new Texture2D(width, height, TextureFormat.BGRA32, false)
			{
				name = "SR.Texture", filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp, hideFlags = HideFlags.HideAndDontSave,
			};
		}

		/// <summary>Copies what was drawn into the texture.</summary>
		public unsafe void Present()
		{
			fixed (uint* pixels = texture.GetRawTextureData<uint>().AsSpan()) { Native.sr_unity_copy_pixels(backbuffer.live, pixels); }
			texture.Apply(false);
		}

		public void Dispose()
		{
			// Through copies, as these fields must stay as they are: a second call throws.
			var (pixmap, depths) = (backbuffer, zBuffer);
			pixmap.Dispose();
			depths.Dispose();
			// Destroy() waits for the end of the frame, which doesn't come as Play Mode ends.
			UnityEngine.Object.DestroyImmediate(texture);
		}
	}
}
