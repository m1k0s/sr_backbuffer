// Fades a GameObject and everything under it, for Assets > Export Asset Pack..., which exports it as
// its node's fade (sr_3d_node_t::fade), and a clip that animates it as a fade channel. The
// Flattened export and mesh headers leave it out.
//
// Unity shows the fade too, by lowering the alpha of the renderers' material colours (_Color) as
// they are drawn. The materials themselves don't change. Only a material that blends looks faded in
// Unity, such as one whose Rendering Mode is Fade; the library fades every material.
//
// Scenes and prefabs find it by the GUID in its .meta file, which must stay.

using System.Collections.Generic;
using UnityEngine;

namespace SR
{
	[AddComponentMenu("SR/Fade"), ExecuteAlways, DisallowMultipleComponent]
	public sealed class Fade : MonoBehaviour
	{
		private static readonly int ColorId = Shader.PropertyToID("_Color");

		[Range(0.0f, 1.0f), Tooltip("0 is opaque and 1 invisible. What is under it fades too.")]
		public float fade;

		// The renderers whose colour this has changed.
		private readonly HashSet<Renderer> _faded = new ();

		// How much t's own SR.Fade leaves of it, from 0 to 1: all without one, or with one disabled.
		public static float AlphaOf(UnityEngine.Transform t)
		{
			return t.TryGetComponent<Fade>(out var own) && own.enabled ? 1.0f - Mathf.Clamp01(own.fade) : 1.0f;
		}

		private void LateUpdate() => Show(null);
		private void OnDisable() => Show(this);
		// Unity calls this when a clip has changed a field, in the Animation window as well.
		private void OnDidApplyAnimationProperties() => Show(null);

		// Shows every renderer under this one as faded as the SR.Fades above it leave it, but for one
		// that is being disabled.
		private void Show(Fade disabled)
		{
			foreach (var shown in GetComponentsInChildren<Renderer>(true))
			{
				float alpha = 1.0f;
				for (var t = shown.transform; t != null; t = t.parent)
				{
					if (disabled == null || t != disabled.transform) { alpha *= AlphaOf(t); }
				}
				// One never faded keeps the properties that others give it.
				if (alpha < 1.0f) { _faded.Add(shown); }
				else if (!_faded.Remove(shown)) { continue; }
				var materials = shown.sharedMaterials;
				for (int i = 0; i < materials.Length; ++i)
				{
					if (materials[i] == null || !materials[i].HasProperty(ColorId)) { continue; }
					var block = new MaterialPropertyBlock();
					shown.GetPropertyBlock(block, i);
					var color = materials[i].GetColor(ColorId);
					color.a *= alpha;
					block.SetColor(ColorId, color);
					shown.SetPropertyBlock(block, i);
				}
			}
		}
	}
}
