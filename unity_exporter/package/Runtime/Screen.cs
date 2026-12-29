using System;
using UnityEngine;

namespace SR
{
	/// <summary>
	/// A screen that a game draws with the library, shown on this GameObject's Renderer, such as a Quad's, or its
	/// RawImage. Each frame in Play Mode, after every other script's LateUpdate(), it raises draw and shows what
	/// that drew:
	/// <code>
	/// void OnEnable() => screen.draw += Draw;
	/// void OnDisable() => screen.draw -= Draw;
	/// void Draw(SR.Screen screen) => world.Draw(screen.backbuffer, screen.zBuffer);
	/// </code>
	/// </summary>
	[AddComponentMenu("SR/Screen"), DisallowMultipleComponent, DefaultExecutionOrder(32000)]
	public sealed class Screen : MonoBehaviour
	{
		private static readonly int MainTexture = Shader.PropertyToID("_MainTex"), BaseMap = Shader.PropertyToID("_BaseMap");

		[SerializeField, Range(1, 4096), Tooltip("In pixels.")] private int width = 240;
		[SerializeField, Range(1, 4096), Tooltip("In pixels.")] private int height = 240;
		[SerializeField, Tooltip("Needed to draw 3D.")] private bool withZBuffer = true;
		[SerializeField, Tooltip("Point shows square pixels.")] private FilterMode filterMode = FilterMode.Point;

		private Texture _texture;

		/// <summary>Raised when it is time to draw a frame. The last one's pixels are still there.</summary>
		public event Action<Screen> draw;

		/// <summary>What to draw into. It is made when first asked for, and again if the size was changed.</summary>
		public Backbuffer backbuffer => Current().backbuffer;

		/// <summary>The z-buffer to draw 3D with, of the backbuffer's size.</summary>
		public ZBuffer zBuffer => Current().zBuffer;

		/// <summary>What shows it, for another material or a UI of your own.</summary>
		public Texture2D texture => Current().texture;

		/// <summary>Changes the size, from the next use of backbuffer, zBuffer or texture on.</summary>
		public void Resize(int newWidth, int newHeight)
		{
			width = newWidth;
			height = newHeight;
		}

		/// <summary>The pixel at a texture coordinate, such as RaycastHit.textureCoord, to give World.Pick().</summary>
		public Point PixelAt(UnityEngine.Vector2 uv)
		{
			return new Point(Mathf.Clamp((int)(uv.x * width), 0, width - 1), Mathf.Clamp((int)((1.0f - uv.y) * height), 0, height - 1));
		}

		private Texture Current()
		{
			if (_texture == null || _texture.backbuffer.width != width || _texture.backbuffer.height != height || _texture.zBuffer.exists != withZBuffer)
			{
				_texture?.Dispose();
				_texture = new Texture(width, height, withZBuffer);
				Show(_texture.texture);
			}
			_texture.texture.filterMode = filterMode;
			return _texture;
		}

		private void LateUpdate()
		{
			if (draw == null) { return; }
			var current = Current();
			draw(this);
			// Unless it was resized or disabled by what drew.
			if (current == _texture) { current.Present(); }
		}

		private void OnDisable()
		{
			if (_texture == null) { return; }
			Show(null);
			_texture.Dispose();
			_texture = null;
		}

		private void Show(Texture2D shown)
		{
#if SR_UGUI
			if (TryGetComponent<UnityEngine.UI.RawImage>(out var image)) { image.texture = shown; }
#endif
			if (!TryGetComponent<Renderer>(out var renderer)) { return; }
			// The material stays as it is, as others may share it.
			var block = new MaterialPropertyBlock();
			if (shown != null)
			{
				renderer.GetPropertyBlock(block);
				block.SetTexture(MainTexture, shown);
				block.SetTexture(BaseMap, shown);
			}
			renderer.SetPropertyBlock(block);
		}
	}
}
