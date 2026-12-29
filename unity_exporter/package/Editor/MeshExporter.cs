using System.Collections.Generic;
using System.Linq;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.U2D;
using UnityEditor.U2D;

namespace SrBackbuffer.Editor
{
	public static class MeshExporter
	{
		// Animated meshes export a skin (sr_3d_skin_t): each vertex on its two heaviest bones,
		// and key frames of the bones' transforms. The selection's clips are sampled at this
		// many frames a second (the library's blend fills between them), and those that blending
		// their neighbours' bones reproduces are dropped. The clips are those of an Animation
		// component or Animator on the selection, in its order, so an app's export can hold only
		// the clips it plays, or else every clip of the model the selection was instantiated
		// from.
		internal const float SampleRate = 15.0f;

		// A key frame is dropped when blending the bones of the frames kept either side of it
		// puts every skinned position within this fraction of the mesh's size of where the
		// frame's own bones put it, and every normal within NormalTolerance (normals run from -1
		// to 1).
		internal const float PositionTolerance = 1.0f / 256.0f;
		private const float NormalTolerance = 0.02f;

		private static readonly Dictionary<Material, SimpleMaterial> MaterialPool = new ();
		private static readonly Dictionary<(Texture2D, TextureAlpha), SimpleTexture> TexturePool = new ();
		// The materials WarnOfVertexColors has warned of in this export.
		private static readonly HashSet<Object> VertexColorsWarned = new ();

		// A material whose name contains this tag has its diffuse map baked into vertex colours
		// on export, for palette textures that only stand in for vertex colours (as on the PS1).
		// The tag is dropped from the exported material's name.
		private const string BakeVertexColorsTag = "(Bake Vertex Colors)";

		// A material whose name contains this tag is exported SR_3D_PERSPECTIVE_AFFINE: its colour
		// and texture coordinate are interpolated linearly on the screen, the cheapest, which suits
		// meshes of small triangles. Without it a material is SR_3D_PERSPECTIVE_CORRECT, as its
		// textures bend on big triangles near the camera otherwise. Unity has no setting for it.
		// The tag is dropped from the exported material's name.
		private const string AffineTexturesTag = "(Affine Textures)";

		// A material whose name contains this tag draws its triangles white rather than in the
		// mesh's vertex colours, as Unity's own shaders do: for models whose vertex colours are
		// unused, and Unity's importer can't drop them. The tag is dropped from the exported
		// material's name.
		private const string IgnoreVertexColorsTag = "(Ignore Vertex Colors)";

		// What a texture's alpha does where it is drawn, which the shader decides, not the texture:
		// many hold a gloss or a mask there. Opaque ignores it; Keyed cuts out what isn't opaque;
		// Blended blends by it; and Added scales what is added by it, which is multiplied into the
		// colours, leaving none.
		public enum TextureAlpha { Keyed, Opaque, Blended, Added }

		public class SimpleTexture
		{
			// The texture it was made from: an asset pack stores a texture once however many
			// meshes use it. An export reads each texture once (ForgetTextures).
			public Object Source;
			// What its pixels' alpha is for. A texture drawn in two ways is exported twice, but
			// only where its alpha makes them differ.
			public TextureAlpha Alpha;
			public string Name;
			public int Width;
			public int Height;
			// Top row first, as every image in the library: GetPixels32's rows reversed.
			public Color32[] Pixels;
			// Its mipmaps' levels after Pixels, each half the size of the one before and top row first
			// too, or none.
			public List<Color32[]> Mipmaps = new ();
		}

		public class SimpleMaterial
		{
			// The material it was made from, as SimpleTexture.Source.
			public Object Source;
			public string Name;
			public Vector3 Diffuse = new (1.0f, 1.0f, 1.0f);
			public Vector3 Emissive = new (0.0f, 0.0f, 0.0f);
			public Vector3 Specular = new (0.0f, 0.0f, 0.0f);
			public float Shininess;
			public float Alpha = 1.0f;
			public SimpleTexture DiffuseMap;
			// Set instead of DiffuseMap when the material is tagged BakeVertexColorsTag.
			public SimpleTexture VertexColorSource;
			// Whether the material is tagged AffineTexturesTag.
			public bool AffineTextures;
			// Whether the material is tagged IgnoreVertexColorsTag.
			public bool IgnoreVertexColors;
			// sr_3d_material_t::layer: its render queue less the nearest of Unity's queues' bases
			// (Geometry+1 is 1), from -63 to 63.
			public int Layer;
			// Whether its render queue is after all of Unity's opaque ones (RenderQueue.GeometryLast).
			public bool AfterOpaque;
			// sr_3d_material_t::compositing and culling (SetCompositing).
			public byte Compositing, Culling;
			// Whether its alpha fades it: whether it blends, or adds, by its source's alpha.
			public bool AlphaFades;
			// The texture's tiling and offset, as Unity has them.
			public Vector2 Tiling = Vector2.one;
			public Vector2 Offset = Vector2.zero;
			// The texture's wrap modes along u and v.
			public readonly TextureWrapMode[] Wrap = new TextureWrapMode[2];
			// Whether the texture repeats along u and v, its texture_wrap flags: where the tiling
			// and offset (SetTiling) or a mesh's own coordinates (FitTexCoords) pass its edges.
			public readonly bool[] Repeats = new bool[2];
			// sr_3d_material_t::texcoord_scale and texcoord_offset, in fixed point. 0 for a map
			// that isn't tiled or offset, or is baked.
			public readonly int[] TexCoordScale = new int[2];
			public readonly int[] TexCoordOffset = new int[2];
			// The shader's properties that its diffuse colour and alpha, and its texture, come from,
			// or null for none.
			public string DiffuseColorProperty, TextureProperty;
		}

		// Unity's render queues' bases: Background, Geometry, AlphaTest, Transparent and Overlay.
		private static readonly int[] RenderQueueBases = { 1000, 2000, 2450, 3000, 4000 };

		// A render queue as a layer: less the nearest base, so Geometry+1 is 1 and Transparent-2
		// is -2. A queue further than 63 from every base is clamped, with a warning.
		internal static int RenderQueueLayer(Material material)
		{
			var queue = material.renderQueue;
			var layer = queue - RenderQueueBases[0];
			foreach (var b in RenderQueueBases)
			{
				if (Mathf.Abs(queue - b) < Mathf.Abs(layer)) { layer = queue - b; }
			}
			if (layer < -63 || layer > 63)
			{
				Debug.LogWarning($"Material '{material.name}': its render queue {queue} is {layer} from the nearest base, beyond the layers' -63 to 63: it is clamped.");
				layer = Mathf.Clamp(layer, -63, 63);
			}
			return layer;
		}

		// sr_3d_material_t's compositing and culling flags.
		internal const byte DepthWriteOff = 2, BlendAdd = 8;
		private const byte CullFront = 1, CullNone = 2;

		// The passes that draw no colour a camera sees, by their LightMode.
		private static readonly HashSet<string> OtherPasses = new (System.StringComparer.OrdinalIgnoreCase)
		{
			"ShadowCaster", "ShadowCollector", "Meta", "MotionVectors", "SceneSelectionPass", "Picking", "ScenePickingPass", "DepthOnly", "DepthNormals", "DepthNormalsOnly"
		};

		// The render state of the first pass of the material's shader that draws colour, or null if
		// it has none to read. Unity has no API for it: it is read from the shader as it is serialized.
		private static SerializedProperty DrawnPassState(Material material)
		{
			var passes = new SerializedObject(material.shader).FindProperty("m_ParsedForm.m_SubShaders.Array.data[0].m_Passes");
			for (int i = 0; passes != null && i < passes.arraySize; ++i)
			{
				var pass = passes.GetArrayElementAtIndex(i);
				if (pass.FindPropertyRelative("m_Type")?.intValue != 0) continue; // A UsePass or GrabPass.
				var state = pass.FindPropertyRelative("m_State");
				if (state == null) continue;
				var tags = state.FindPropertyRelative("m_Tags.tags");
				bool other = false;
				for (int t = 0; tags != null && t < tags.arraySize; ++t)
				{
					var tag = tags.GetArrayElementAtIndex(t);
					other |= string.Equals(tag.FindPropertyRelative("first")?.stringValue, "LightMode", System.StringComparison.OrdinalIgnoreCase)
						&& OtherPasses.Contains(tag.FindPropertyRelative("second")?.stringValue ?? "");
				}
				if (!other) return state;
			}
			return null;
		}

		// A value of a pass's state: the shader's own, or that of the material's property it names
		// ("Blend [_SrcBlend] [_DstBlend]").
		private static int StateValue(SerializedProperty state, string name, Material material)
		{
			var property = state.FindPropertyRelative(name + ".name")?.stringValue;
			if (!string.IsNullOrEmpty(property) && material.HasProperty(property)) return Mathf.RoundToInt(material.GetFloat(property));
			return Mathf.RoundToInt(state.FindPropertyRelative(name + ".val").floatValue);
		}

		// Takes how the material's shader blends, writes depth and culls into simpleMaterial, and
		// returns what its texture's alpha does. One, OneMinusSrcAlpha is taken as SrcAlpha,
		// OneMinusSrcAlpha: Unity's own shaders with it (Standard, Sprites) premultiply for themselves.
		internal static TextureAlpha SetCompositing(SimpleMaterial simpleMaterial, Material material)
		{
			var state = DrawnPassState(material);
			if (state == null)
			{
				Debug.LogWarning($"Material '{material.name}': the state of its shader '{material.shader.name}' can't be read: it is exported opaque, and its texture keyed.", material);
				return TextureAlpha.Keyed;
			}
			if (StateValue(state, "zWrite", material) == 0) { simpleMaterial.Compositing |= DepthWriteOff; }
			var cull = (UnityEngine.Rendering.CullMode)StateValue(state, "culling", material);
			simpleMaterial.Culling = cull == UnityEngine.Rendering.CullMode.Off ? CullNone : cull == UnityEngine.Rendering.CullMode.Front ? CullFront : (byte)0;

			var source = (UnityEngine.Rendering.BlendMode)StateValue(state, "rtBlend0.srcBlend", material);
			var destination = (UnityEngine.Rendering.BlendMode)StateValue(state, "rtBlend0.destBlend", material);
			var bySourceAlpha = source == UnityEngine.Rendering.BlendMode.SrcAlpha;
			switch (destination)
			{
			case UnityEngine.Rendering.BlendMode.OneMinusSrcAlpha when bySourceAlpha || source == UnityEngine.Rendering.BlendMode.One:
				simpleMaterial.AlphaFades = true;
				return TextureAlpha.Blended;
			case UnityEngine.Rendering.BlendMode.One when bySourceAlpha || source == UnityEngine.Rendering.BlendMode.One:
				simpleMaterial.Compositing |= BlendAdd;
				simpleMaterial.AlphaFades = bySourceAlpha;
				return bySourceAlpha ? TextureAlpha.Added : TextureAlpha.Opaque;
			case UnityEngine.Rendering.BlendMode.Zero when source == UnityEngine.Rendering.BlendMode.One || bySourceAlpha:
				break;
			case UnityEngine.Rendering.BlendMode.One:
			case UnityEngine.Rendering.BlendMode.OneMinusSrcColor:
				// Soft additive and screen: near enough to adding.
				Debug.LogWarning($"Material '{material.name}': its shader '{material.shader.name}' blends {source}, {destination}, which sr_3d can't: it is added instead.", material);
				simpleMaterial.Compositing |= BlendAdd;
				return TextureAlpha.Opaque;
			default:
				Debug.LogWarning($"Material '{material.name}': its shader '{material.shader.name}' blends {source}, {destination}, which sr_3d can't: it is drawn opaque.", material);
				break;
			}
			var cutout = material.IsKeywordEnabled("_ALPHATEST_ON") || material.GetTag("RenderType", false) == "TransparentCutout"
				|| (material.renderQueue >= 2450 && material.renderQueue <= (int)UnityEngine.Rendering.RenderQueue.GeometryLast);
			return cutout ? TextureAlpha.Keyed : TextureAlpha.Opaque;
		}

		// sr_3d_material_t::transparency of an alpha of the material's colour. Unity's particle shaders,
		// whose colour is _TintColor, double it.
		internal static float TransparencyOf(SimpleMaterial material, float alpha)
		{
			if (!material.AlphaFades) return 0.0f;
			return 1.0f - Mathf.Clamp01(material.DiffuseColorProperty == "_TintColor" ? alpha * 2.0f : alpha);
		}

		// A position or normal in every key frame: one frame for a mesh that isn't animated. Equal
		// only when equal in every frame, so that the pools merge vertices that stay together and
		// a seam never tears as the mesh moves.
		public readonly struct Track : System.IEquatable<Track>
		{
			public readonly Vector3[] Frames;
			private readonly int hash;

			public Track(Vector3[] frames)
			{
				Frames = frames;
				int h = 17;
				foreach (var f in frames) { h = h * 31 + f.GetHashCode(); }
				hash = h;
			}

			public bool Equals(Track other)
			{
				if (Frames.Length != other.Frames.Length) return false;
				for (int i = 0; i < Frames.Length; ++i)
				{
					if (!Frames[i].Equals(other.Frames[i])) return false;
				}
				return true;
			}

			public override bool Equals(object obj) => obj is Track other && Equals(other);
			public override int GetHashCode() => hash;
		}

		// An animation clip as sr_3d_animation_clip_t holds it: a run of the mesh's key frames.
		public class SimpleClip
		{
			public string Name;
			public int FirstFrame;
			// Each kept key frame's time in seconds, from 0.
			public readonly List<float> FrameTimes = new ();
			// The time a looping clip takes to come round to its first frame again.
			public float Duration;
			public bool Loops;
			// Whether every sampled frame was kept, so the frames are evenly spaced at
			// FramesPerSecond and need no times.
			public bool EvenlySpaced;
			public float FramesPerSecond;
			public int SampledCount;
		}

		public class SimpleMesh
		{
			public string Name;
			public int FramesCount = 1;
			public readonly List<SimpleClip> Clips = new ();

			// An animated mesh's skin. Its position pool's tracks are then each a position at
			// rest and its skin (SkinOf), and its normal pool's a normal at rest.
			public bool Skinned;
			public readonly List<string> BoneNames = new ();
			// Each bone's Transform, and its transform from the mesh at rest to the Transform's
			// space (Bone.FromRest), for nodes that hang from a bone.
			public readonly List<Transform> BoneTransforms = new ();
			public readonly List<Matrix4x4> BoneFromRest = new ();
			// Each key frame's bones from the mesh at rest to the pose, right-handed.
			public readonly List<Quaternion[]> BoneRotations = new ();
			public readonly List<Vector3[]> BoneTranslations = new ();
			public readonly List<float[]> BoneScales = new ();

			internal readonly Dictionary<Track, int> VertexPool = new ();
			internal readonly Dictionary<Track, int> NormalPool = new ();
			internal readonly Dictionary<Vector2, int> TexCoordPool = new ();
			internal readonly Dictionary<Color32, int> ColorPool = new ();

			// Each pool's values by index.
			public static T[] ByIndex<T>(Dictionary<T, int> pool)
			{
				var values = new T[pool.Count];
				foreach (var pair in pool) values[pair.Value] = pair.Key;
				return values;
			}
			public Track[] PositionTracks => ByIndex(VertexPool);
			public Track[] NormalTracks => ByIndex(NormalPool);
			public Vector2[] TexCoords => ByIndex(TexCoordPool);
			public Color32[] Colors => ByIndex(ColorPool);

			// Lockstep vertices (BuildStrips), which the strips index: each a position, a
			// normal, a texture coordinate and, if HasVertexColors, a colour, as indices into
			// the pools. A colour of -1 is none.
			public readonly List<Submesh.Vertex> LockstepVertices = new ();
			// Whether the texture coordinates are exported: only if they differ.
			public bool HasTexCoords;
			// What they are stored as fractions of (sr_3d_mesh_t::texcoords0_scale): 1, or the
			// power of two that holds those past 1 (FitTexCoords).
			public int TexCoordsScale = 1;
			// Whether a submesh takes its colours from its vertices (sr_3d_mesh_t::vertex_colors).
			public bool HasVertexColors;
			// The colour of the whole mesh if it has one (sr_3d_mesh_t::color), or -1.
			public int MeshColor = -1;
		
			public class Submesh
			{
				public struct Vertex : System.IEquatable<Vertex>
				{
					public int vertex;
					public int normal;
					public int texCoord;
					public int color;

					public bool Equals(Vertex other) => vertex == other.vertex && normal == other.normal && texCoord == other.texCoord && color == other.color;
					public override bool Equals(object obj) => obj is Vertex other && Equals(other);
					public override int GetHashCode() => ((vertex * 31 + normal) * 31 + texCoord) * 31 + color;
				}

				// Front faces counter-clockwise; turned into Strips once the whole mesh is in.
				internal readonly List<(Vertex, Vertex, Vertex)> Triangles = new ();
				// Indices into LockstepVertices.
				public readonly List<int> Strips = new ();
				public readonly List<int> StripLengths = new ();
				// A colour pool index for each triangle the strips make, or null.
				public List<int> TriangleColors;
				public SimpleMaterial Material;
				// The whole turns taken off its texture coordinates along u and v (FitTexCoords).
				public Vector2Int TexCoordTurns;
			}
	
			public readonly List<Submesh> Submeshes = new ();
		}
 
		private static void Reset()
		{
			MaterialPool.Clear();
		}

		// Forgets the textures read so far, and the materials warned of. Each export reads a
		// texture once and warns of a material's vertex colours once, however many of its meshes
		// use them, and starts and ends with this, so that the next does both again.
		internal static void ForgetTextures()
		{
			TexturePool.Clear();
			VertexColorsWarned.Clear();
		}

		// The texture that a sprite was cut from, which its rect is in. Its texture is instead the atlas's
		// page that holds it, if one does and Sprite Packer Mode packs in the editor.
		internal static Texture2D SpriteSource(Sprite sprite)
		{
			return UnityEditor.Sprites.SpriteUtility.GetSpriteTexture(sprite, false);
		}

		// The textures that sprites, some of which may be null, were cut from, each once.
		internal static List<Texture2D> SpriteSources(List<Sprite> sprites) => sprites.Where(s => s != null).Select(SpriteSource).Distinct().ToList();

		// The sprites that renderer shows, each once: those that the clips of the Animator or Animation
		// nearest above it give it, in the clips' order and their keys', then its own as it is now. null,
		// which draws nothing, may be one of them.
		internal static List<Sprite> SpritesShown(SpriteRenderer renderer)
		{
			var sprites = new List<Sprite>();
			void Add(Sprite sprite) { if (!sprites.Exists(s => s == sprite)) { sprites.Add(sprite); } }
			for (var t = renderer.transform; t != null; t = t.parent)
			{
				var clips = AnimatorClips(t);
				if (clips == null) continue;
				foreach (var clip in clips) { foreach (var key in SpriteKeys(t.gameObject, clip, renderer)) { Add(key.value as Sprite); } }
				break;
			}
			Add(renderer.sprite);
			return sprites;
		}

		// The keys of the sprites that clip, played on root, gives renderer: none if it doesn't change them.
		internal static ObjectReferenceKeyframe[] SpriteKeys(GameObject root, AnimationClip clip, SpriteRenderer renderer)
		{
			foreach (var binding in AnimationUtility.GetObjectReferenceCurveBindings(clip))
			{
				if (IsSprite(binding) && AnimationUtility.GetAnimatedObject(root, binding) == renderer) return AnimationUtility.GetObjectReferenceCurve(clip, binding);
			}
			return new ObjectReferenceKeyframe[0];
		}

		// Whether a clip's curve of object references is of a SpriteRenderer's sprite.
		internal static bool IsSprite(EditorCurveBinding binding) => binding.type == typeof(SpriteRenderer) && binding.propertyName == "m_Sprite";

		// Adds the textures an export of renderer reads: its sprites', or its materials' diffuse
		// maps.
		internal static void AddTextures(Renderer renderer, HashSet<Texture2D> into)
		{
			if (renderer is SpriteRenderer spriteRenderer)
			{
				// Sprites of several textures are read from an atlas's page (ExportMesh.CellsOf).
				var sources = SpriteSources(SpritesShown(spriteRenderer));
				if (sources.Count == 1) { into.Add(sources[0]); }
				return;
			}
			if (renderer is ParticleSystemRenderer) return; // Read whether or not they are readable (DrawnPixels).
			foreach (var material in renderer.sharedMaterials) { AddTextures(material, into); }
		}

		internal static void AddTextures(Material material, HashSet<Texture2D> into)
		{
			if (material != null && DiffuseTexture(material) is Texture2D map) { into.Add(map); }
		}

		// Which of textures an export can't read: the importers of those whose import settings can turn
		// on Read/Write, and a description of each of the others.
		internal static (List<TextureImporter> importers, List<string> others) UnreadableTextures(HashSet<Texture2D> textures)
		{
			var importers = new List<TextureImporter>();
			var others = new List<string>();
			foreach (var texture in textures)
			{
				if (texture == null || texture.isReadable) continue;
				var path = AssetDatabase.GetAssetPath(texture);
				if (AssetImporter.GetAtPath(path) is TextureImporter importer) { importers.Add(importer); }
				else { others.Add($"'{texture.name}' ({(path.Length > 0 ? path : "not an asset")})"); }
			}
			return (importers, others);
		}

		internal static void TurnOnReadWrite(List<TextureImporter> importers)
		{
			AssetDatabase.StartAssetEditing();
			try
			{
				foreach (var importer in importers)
				{
					importer.isReadable = true;
					importer.SaveAndReimport();
				}
			}
			finally
			{
				AssetDatabase.StopAssetEditing();
			}
		}

		// Checks before an export starts that it can read textures, which it would otherwise
		// refuse one at a time as it reached them, and offers to turn on Read/Write in the import
		// settings of those it can't. Returns whether to export.
		internal static bool ReadableTextures(string title, HashSet<Texture2D> textures)
		{
			var (importers, byHand) = UnreadableTextures(textures);
			var paths = importers.ConvertAll(importer => importer.assetPath);
			string List(List<string> lines)
			{
				lines.Sort(System.StringComparer.Ordinal);
				var list = string.Join("\n", lines.GetRange(0, Mathf.Min(lines.Count, 20)));
				return lines.Count > 20 ? list + $"\n... and {lines.Count - 20} more" : list;
			}
			if (byHand.Count > 0)
			{
				Debug.LogError($"{title}: these textures aren't readable, and have no import settings to make them so: {string.Join(", ", byHand)}");
				EditorUtility.DisplayDialog(title, $"{byHand.Count} textures aren't readable, and have no import settings to make them so:\n\n{List(byHand)}", "OK");
				return false;
			}
			if (importers.Count == 0) return true;

			// A scene that isn't open is checked by what it references (AddSceneTextures), which
			// can be more than it draws: it may export without some of them.
			int choice = EditorUtility.DisplayDialogComplex(title,
				$"{importers.Count} textures the export reads aren't readable. Turn on Read/Write in their import settings?\n\n{List(new List<string>(paths))}",
				"Turn On Read/Write", "Cancel", "Export As They Are");
			if (choice == 1) return false;
			if (choice == 2) return true;
			TurnOnReadWrite(importers);
			Debug.Log($"{title}: turned on Read/Write for {string.Join(", ", paths)}.");
			return true;
		}

		// The property holding the material's diffuse map: URP's _BaseMap, else the built-in
		// pipeline's _MainTex. Null if it has neither.
		private static string DiffuseProperty(Material material)
		{
			foreach (var prop in new[] { "_BaseMap", "_MainTex" })
			{
				if (material.HasTexture(prop) && material.GetTexture(prop) != null) return prop;
			}
			return null;
		}

		// The material's diffuse map, or null if it has none.
		internal static Texture DiffuseTexture(Material material)
		{
			var prop = DiffuseProperty(material);
			return prop != null ? material.GetTexture(prop) : null;
		}

		// Unity's tiling and offset along an axis as sr_3d_material_t::texcoord_scale and
		// texcoord_offset take them, in fixed point, and whether they take texture coordinates from
		// 0 to 1 outside that range, where the wrap mode shows. Along v the exported coordinates run
		// down the texture (TopDownTexCoord), where Unity's v * tiling + offset is
		// v * tiling + 1 - tiling - offset. A scale of 0 stands for 1 there, so a tiling of 0 takes
		// the smallest step.
		internal static (int scale, int offset, bool outside) TexCoordMove(float tiling, float offset, bool topDown)
		{
			int scale = (int)System.Math.Round(tiling * 4096.0);
			if (scale == 0) { scale = 1; }
			int move = (int)System.Math.Round(offset * 4096.0);
			if (topDown) { move = 4096 - scale - move; }
			// Within a step of the range is rounding.
			return (scale, move, Mathf.Min(move, move + scale) < -1 || Mathf.Max(move, move + scale) > 4097);
		}

		// Texture coordinates this far outside 0 to 1, a step of fixed point, are rounding.
		private const float TexCoordRounding = 1.0f / 4096.0f;

		// sr_3d takes texture coordinates of under this many texels.
		internal const float MaxTexels = 1 << 19;

		// Whether a wrap mode repeats a texture, mirrored or not.
		private static bool WrapsAround(TextureWrapMode wrap) => wrap == TextureWrapMode.Repeat || wrap == TextureWrapMode.Mirror;

		// Whether a texture that user takes past its edges along an axis (0 for u, 1 for v) is
		// exported repeating, by its wrap mode. Warns where sr_3d can't draw it as Unity does.
		// size is the texture's along the axis, or 0 if it is baked, which repeats at any size.
		internal static bool RepeatsPastEdges(string user, TextureWrapMode wrap, int size, Object context)
		{
			var repeats = WrapsAround(wrap);
			if (wrap == TextureWrapMode.Mirror || wrap == TextureWrapMode.MirrorOnce)
			{
				Debug.LogWarning($"{user}, where Unity mirrors it ({wrap}). sr_3d can't: it is {(repeats ? "repeated" : "clamped")} instead.", context);
			}
			if (repeats && (size & (size - 1)) != 0)
			{
				Debug.LogWarning($"{user}, but sr_3d repeats only sizes that are powers of two, not {size}: it is clamped instead. Resize the texture to repeat it.", context);
				repeats = false;
			}
			return repeats;
		}

		// Takes the tiling and offset of the material's diffuse map into simpleMaterial. The map
		// repeats only along an axis where they need it to, for coordinates from 0 to 1: untiled, it
		// stays clamped unless a mesh's own coordinates go past its edges (FitTexCoords). baked is
		// whether the map becomes vertex colours, which needs no texcoord_scale and texcoord_offset.
		private static void SetTiling(SimpleMaterial simpleMaterial, Material material, bool baked)
		{
			var prop = DiffuseProperty(material);
			if (prop == null) return;

			var map = material.GetTexture(prop);
			simpleMaterial.TextureProperty = prop;
			simpleMaterial.Tiling = material.GetTextureScale(prop);
			simpleMaterial.Offset = material.GetTextureOffset(prop);
			for (int i = 0; i < 2; ++i)
			{
				simpleMaterial.Wrap[i] = i == 0 ? map.wrapModeU : map.wrapModeV;
				if (simpleMaterial.Tiling[i] == 1.0f && simpleMaterial.Offset[i] == 0.0f) continue;

				var (scale, offset, outside) = TexCoordMove(simpleMaterial.Tiling[i], simpleMaterial.Offset[i], i == 1);
				var user = $"Material '{material.name}': its tiling or offset along {"uv"[i]} takes texture '{map.name}' past its edges";
				var repeats = outside && RepeatsPastEdges(user, simpleMaterial.Wrap[i], baked ? 0 : i == 0 ? map.width : map.height, material);
				simpleMaterial.Repeats[i] = repeats;
				if (baked) continue;

				simpleMaterial.TexCoordScale[i] = scale == 4096 ? 0 : scale;
				// Whole turns of a map that repeats do nothing.
				simpleMaterial.TexCoordOffset[i] = repeats ? offset & 4095 : offset;
			}
		}

		// Pixels in Unity's order, bottom row first, in the library's: top row first.
		internal static Color32[] TopRowFirst(Color32[] pixels, int width, int height)
		{
			var rows = new Color32[pixels.Length];
			for (int y = 0; y < height; ++y) { System.Array.Copy(pixels, y * width, rows, (height - 1 - y) * width, width); }
			return rows;
		}

		// The texture's pixels, or null for no texture. Throws if a texture can't be exported, as
		// what uses it (user: "Material 'name'") would otherwise draw without it and nothing in its
		// export would say why. alpha is what its alpha does: nothing if its import settings' Alpha
		// Source is None, whatever its format, as Unity leaves the file's alpha in one that a
		// platform's override gives an alpha channel.
		internal static SimpleTexture CreateSimpleTexture(Texture texture, string user, TextureAlpha alpha = TextureAlpha.Keyed)
		{
			if (!texture) return null;

			var map = texture as Texture2D;
			if (map == null)
			{
				throw new System.InvalidOperationException($"{user}: texture '{texture.name}' is not a Texture2D.");
			}
			if (!map.isReadable)
			{
				throw new System.InvalidOperationException($"{user}: texture '{texture.name}' is not readable: turn on Read/Write in its import settings.");
			}

			if (TexturePool.TryGetValue((map, alpha), out var simpleTexture)) return simpleTexture;

			var pixels = TopRowFirst(map.GetPixels32(), map.width, map.height);
			var noAlpha = AssetImporter.GetAtPath(AssetDatabase.GetAssetPath(map)) is TextureImporter { alphaSource: TextureImporterAlphaSource.None };
			var used = ApplyAlpha(pixels, noAlpha ? TextureAlpha.Opaque : alpha);
			if (!TexturePool.TryGetValue((map, used), out simpleTexture))
			{
				int others = new HashSet<SimpleTexture>(TexturePool.Values).Count(t => t.Source == map);
				simpleTexture = new SimpleTexture
				{
					Source = map,
					Alpha = used,
					Name = map.name.ToLower().Replace(" ", "_").Replace("-", "_") + (others > 0 ? $"_{others + 1}" : ""),
					Width = map.width,
					Height = map.height,
					Pixels = pixels
				};
				AddMipmaps(simpleTexture, map, user);
				TexturePool[(map, used)] = simpleTexture;
			}
			TexturePool[(map, alpha)] = simpleTexture;
			return simpleTexture;
		}

		// A texture's pixels, top row first, whether or not it is readable: Unity's own, such as
		// Default-Particle, never are, so it is drawn into one that is. As CreateSimpleTexture, it
		// leaves out the alpha of one whose Alpha Source is None.
		internal static Color32[] DrawnPixels(Texture texture)
		{
			Color32[] pixels;
			if (texture is Texture2D { isReadable: true } map) { pixels = map.GetPixels32(); }
			else
			{
				var target = RenderTexture.GetTemporary(texture.width, texture.height, 0, RenderTextureFormat.ARGB32, RenderTextureReadWrite.sRGB);
				var active = RenderTexture.active;
				var copy = new Texture2D(texture.width, texture.height, TextureFormat.RGBA32, false);
				try
				{
					Graphics.Blit(texture, target);
					RenderTexture.active = target;
					copy.ReadPixels(new Rect(0, 0, texture.width, texture.height), 0, 0);
					pixels = copy.GetPixels32();
				}
				finally
				{
					RenderTexture.active = active;
					RenderTexture.ReleaseTemporary(target);
					Object.DestroyImmediate(copy);
				}
			}
			if (AssetImporter.GetAtPath(AssetDatabase.GetAssetPath(texture)) is TextureImporter { alphaSource: TextureImporterAlphaSource.None })
			{
				for (int i = 0; i < pixels.Length; ++i) { pixels[i].a = 255; }
			}
			return TopRowFirst(pixels, texture.width, texture.height);
		}

		// Gives a texture the mipmaps that Unity has of map, if its import settings generate any
		// (Generate Mip Maps). sr_3d has them only of sizes that are powers of two.
		private static void AddMipmaps(SimpleTexture texture, Texture2D map, string user)
		{
			if (map.mipmapCount <= 1) return;
			if ((map.width & (map.width - 1)) != 0 || (map.height & (map.height - 1)) != 0)
			{
				Debug.LogWarning($"{user}: texture '{map.name}' has mipmaps, but sr_3d draws them only of sizes that are powers of two, not {map.width} by {map.height}: it is exported without them. Resize the texture, or turn off Generate Mip Maps.", map);
				return;
			}
			for (int level = 1; level < map.mipmapCount; ++level)
			{
				var pixels = TopRowFirst(map.GetPixels32(level), Mathf.Max(map.width >> level, 1), Mathf.Max(map.height >> level, 1));
				ApplyMipmapAlpha(pixels, texture.Alpha);
				texture.Mipmaps.Add(pixels);
			}
		}

		// Makes the pixels of a mipmaps' level what they are drawn from, where the whole texture's alpha
		// does this (ApplyAlpha's). Averaged, few of a keyed one's are opaque: it keeps those at least
		// half so, or what it draws would thin away with distance.
		internal static void ApplyMipmapAlpha(Color32[] pixels, TextureAlpha alpha)
		{
			if (alpha == TextureAlpha.Blended) return;
			for (int i = 0; i < pixels.Length; ++i)
			{
				if (alpha == TextureAlpha.Added) { pixels[i] = Premultiplied(pixels[i]); }
				pixels[i].a = (byte)(alpha == TextureAlpha.Keyed && pixels[i].a < 128 ? 0 : 255);
			}
		}

		// Makes pixels what a texture whose alpha does this is drawn from, and returns the simplest
		// use of alpha that draws them the same: a blended one that is only opaque or clear is
		// keyed, which takes half the memory, and one with no alpha is opaque.
		internal static TextureAlpha ApplyAlpha(Color32[] pixels, TextureAlpha alpha)
		{
			if (!System.Array.Exists(pixels, c => c.a != 255)) return TextureAlpha.Opaque;
			if (alpha == TextureAlpha.Blended) return System.Array.Exists(pixels, c => c.a != 255 && c.a != 0) ? alpha : TextureAlpha.Keyed;
			if (alpha == TextureAlpha.Keyed) return alpha;
			for (int i = 0; i < pixels.Length; ++i)
			{
				if (alpha == TextureAlpha.Added) { pixels[i] = Premultiplied(pixels[i]); }
				pixels[i].a = 255;
			}
			return alpha;
		}

		// A colour multiplied by its alpha, as sr_alpha_texel() rounds it.
		internal static Color32 Premultiplied(Color32 c)
		{
			byte Channel(byte v) => (byte)((v * c.a + 127) / 255);
			return new Color32(Channel(c.r), Channel(c.g), Channel(c.b), c.a);
		}
	
		public static SimpleMaterial CreateSimpleMaterial(Material material)
		{
			if (material != null)
			{
				if (!MaterialPool.TryGetValue(material, out var simpleMaterial))
				{
					var bakeVertexColors = material.name.Contains(BakeVertexColorsTag);
					var affineTextures = material.name.Contains(AffineTexturesTag);
					var ignoreVertexColors = material.name.Contains(IgnoreVertexColorsTag);
					var name = material.name.Replace(BakeVertexColorsTag, "").Replace(AffineTexturesTag, "").Replace(IgnoreVertexColorsTag, "").Trim();

					simpleMaterial = new SimpleMaterial()
					{
						Source = material,
						Name = name.ToLower().Replace(" ", "_").Replace("-", "_"),
						AffineTextures = affineTextures,
						IgnoreVertexColors = ignoreVertexColors,
						Layer = RenderQueueLayer(material),
						AfterOpaque = material.renderQueue > (int)UnityEngine.Rendering.RenderQueue.GeometryLast
					};
					MaterialPool.Add(material, simpleMaterial);
				
					foreach (var prop in material.GetPropertyNames(MaterialPropertyType.Vector))
					{
						if (prop == "_Color" || prop == "_TintColor")
						{
							var c =  material.GetColor(prop);
							simpleMaterial.DiffuseColorProperty = prop;
							simpleMaterial.Diffuse = new Vector3(c.r, c.g, c.b);
							simpleMaterial.Alpha = c.a;
						}
						else if (prop == "_SpecColor")
						{
							var c =  material.GetColor(prop);
							simpleMaterial.Specular = new Vector3(c.r, c.g, c.b);
						}
						// Unity's shaders leave out the colour of a material without the keyword.
						else if (prop == "_EmissionColor" && material.IsKeywordEnabled("_EMISSION"))
						{
							var c =  material.GetColor(prop);
							simpleMaterial.Emissive = new Vector3(c.r, c.g, c.b);
						}
					}
		
					foreach (var prop in material.GetPropertyNames(MaterialPropertyType.Float))
					{
						if (prop == "_Shininess")
						{
							simpleMaterial.Shininess = material.GetFloat(prop) * 128.0f;
						}
					}
				
					var textureAlpha = SetCompositing(simpleMaterial, material);
					simpleMaterial.DiffuseMap = CreateSimpleTexture(DiffuseTexture(material), $"Material '{material.name}'", bakeVertexColors ? TextureAlpha.Keyed : textureAlpha);
					SetTiling(simpleMaterial, material, bakeVertexColors);

					if (bakeVertexColors)
					{
						// The texture becomes vertex colours, so it is not exported as a map.
						simpleMaterial.VertexColorSource = simpleMaterial.DiffuseMap;
						simpleMaterial.DiffuseMap = null;
						if (simpleMaterial.VertexColorSource == null)
						{
							throw new System.InvalidOperationException($"Material '{material.name}' has no texture on _BaseMap or _MainTex to bake into vertex colours.");
						}
					}
				}
					
				return simpleMaterial;
			}

			return null;
		}
	
		// Unity's left-handed space to sr_3d's right-handed one: mirror z. This undoes
		// Unity's own conversion when it imports a right-handed model, so the export matches
		// the source model, facing the same way.
		internal static Vector3 ToRightHanded(Vector3 v)
		{
			return new Vector3(v.x, v.y, -v.z);
		}

		private static int Intern<T>(Dictionary<T, int> pool, T value)
		{
			if (!pool.TryGetValue(value, out var index))
			{
				index = pool.Count;
				pool.Add(value, index);
			}
			return index;
		}

		// Unity's uv tiled and offset as the material's texture is, for SampleTexel, and wrapped
		// around where it passes an edge of a texture that repeats.
		private static Vector2 TiledTexCoord(SimpleMaterial material, Vector2 uv)
		{
			for (int i = 0; i < 2; ++i)
			{
				uv[i] = uv[i] * material.Tiling[i] + material.Offset[i];
				var outside = uv[i] < -TexCoordRounding || uv[i] > 1.0f + TexCoordRounding;
				if (material.Repeats[i] || (outside && WrapsAround(material.Wrap[i]))) { uv[i] -= Mathf.Floor(uv[i]); }
			}
			return uv;
		}

		// Point-samples the texel under Unity's uv (v = 0 is the bottom row).
		private static Color32 SampleTexel(SimpleTexture texture, Vector2 uv)
		{
			int x = Mathf.Clamp(Mathf.FloorToInt(uv.x * texture.Width), 0, texture.Width - 1);
			int y = Mathf.Clamp(Mathf.FloorToInt(uv.y * texture.Height), 0, texture.Height - 1);
			return texture.Pixels[(texture.Height - 1 - y) * texture.Width + x];
		}

		// Unity's uv as sr_3d takes it: textures are stored top row first, so v = 0 is the top row.
		private static Vector2 TopDownTexCoord(Vector2 uv) => new (uv.x, 1.0f - uv.y);

		// A mesh in the selection, and where its vertices are in each sampled frame.
		private sealed class Source
		{
			public Transform Transform;
			public Renderer Renderer;
			public Mesh Mesh;
			public SkinnedMeshRenderer Skin;
			// For a skin: each vertex at rest in model space, right-handed, and its two heaviest
			// bones (indices into the skin's bones) with how much of the second, 0 to 1.
			public Vector3[] RestPositions;
			public Vector3[] RestNormals;
			public int[] Bones0;
			public int[] Bones1;
			public float[] Weights;
		}

		// A bone of an animated mesh's skin: one of a SkinnedMeshRenderer's bones, or an object
		// with a MeshFilter, which moves with the clips as a whole. Its transform from the mesh
		// at rest to a pose is Transform.localToWorldMatrix * FromRest.
		private sealed class Bone
		{
			public string Name;
			public Transform Transform;
			public Matrix4x4 FromRest;
		}

		// One sampled frame: each source's positions and normals in it, and for a skin each
		// bone's transform from the mesh at rest, right-handed.
		private sealed class Frame
		{
			public Vector3[][] Positions;
			public Vector3[][] Normals;
			public Quaternion[] BoneRotations;
			public Vector3[] BoneTranslations;
			public float[] BoneScales;
		}

		// Unity's z mirrored, as ToRightHanded mirrors a point: S m S, with S the mirror.
		private static Matrix4x4 ToRightHanded(Matrix4x4 m)
		{
			var mirror = Matrix4x4.Scale(new Vector3(1.0f, 1.0f, -1.0f));
			return mirror * m * mirror;
		}

		// The space meshes are sampled in while CreateSimpleMesh runs: null for world space, as a
		// flattened export takes them, else this transform's own space, its scale included, as a
		// prefab's node holds its mesh. Its own mesh is taken as it is stored.
		private static Transform SpaceRoot;

		// A point and a direction of t's in the sampling space. A direction is turned, not scaled,
		// as Transform.TransformDirection does.
		private static Vector3 PointInSpace(Transform t, Vector3 p)
		{
			if (SpaceRoot == null) return t.TransformPoint(p);
			return t == SpaceRoot ? p : SpaceRoot.InverseTransformPoint(t.TransformPoint(p));
		}

		private static Vector3 DirectionInSpace(Transform t, Vector3 n)
		{
			if (SpaceRoot == null) return t.TransformDirection(n);
			return t == SpaceRoot ? n : SpaceRoot.InverseTransformDirection(t.TransformDirection(n));
		}

		// A transform to world space as one to the sampling space.
		private static Matrix4x4 ToSpace(Matrix4x4 toWorld) => SpaceRoot == null ? toWorld : SpaceRoot.worldToLocalMatrix * toWorld;

		// A vertex at rest posed by a frame's bones as the library poses it: by its first bone,
		// blended with its second by weight. A bone scales, then turns, then moves.
		private static Vector3 Posed(Frame frame, Vector3 rest, int bone0, int bone1, float weight)
		{
			return Posed(frame.BoneRotations, frame.BoneTranslations, frame.BoneScales, rest, bone0, bone1, weight);
		}

		internal static Vector3 Posed(Quaternion[] rotations, Vector3[] translations, float[] scales, Vector3 rest, int bone0, int bone1, float weight)
		{
			var p = rotations[bone0] * (scales[bone0] * rest) + translations[bone0];
			if (weight <= 0.0f) return p;
			return Vector3.LerpUnclamped(p, rotations[bone1] * (scales[bone1] * rest) + translations[bone1], weight);
		}

		private static Vector3 PosedNormal(Frame frame, Vector3 rest, int bone0, int bone1, float weight)
		{
			var n = frame.BoneRotations[bone0] * rest;
			if (weight <= 0.0f) return n;
			return Vector3.LerpUnclamped(n, frame.BoneRotations[bone1] * rest, weight);
		}

		// Two frames' bones blended by weight as the library blends them: rotations the short
		// way round, brought back to unit length, and translations straight.
		private static Frame BlendBones(Frame a, Frame b, float weight)
		{
			int count = a.BoneRotations.Length;
			var frame = new Frame { BoneRotations = new Quaternion[count], BoneTranslations = new Vector3[count], BoneScales = new float[count] };
			for (int i = 0; i < count; ++i)
			{
				var qa = a.BoneRotations[i];
				var qb = b.BoneRotations[i];
				if (Quaternion.Dot(qa, qb) < 0.0f) { qb = new Quaternion(-qb.x, -qb.y, -qb.z, -qb.w); }
				var q = new Quaternion(
					Mathf.LerpUnclamped(qa.x, qb.x, weight), Mathf.LerpUnclamped(qa.y, qb.y, weight),
					Mathf.LerpUnclamped(qa.z, qb.z, weight), Mathf.LerpUnclamped(qa.w, qb.w, weight));
				frame.BoneRotations[i] = q.normalized;
				frame.BoneTranslations[i] = Vector3.LerpUnclamped(a.BoneTranslations[i], b.BoneTranslations[i], weight);
				frame.BoneScales[i] = Mathf.LerpUnclamped(a.BoneScales[i], b.BoneScales[i], weight);
			}
			return frame;
		}

		// Unity is left-handed (it mirrors z when it imports a right-handed model) and its front
		// faces are clockwise. sr_backbuffer's mesh_3d is right-handed and y-up, as in OpenGL,
		// with counter-clockwise front faces, so mirror z back (positions and normals) here and
		// reverse each triangle (see the triangle loop in AddSimpleMesh).
		private static Frame SampleFrame(List<Source> sources, Mesh baked, List<Bone> bones)
		{
			var frame = new Frame { Positions = new Vector3[sources.Count][], Normals = new Vector3[sources.Count][] };
			if (bones != null)
			{
				frame.BoneRotations = new Quaternion[bones.Count];
				frame.BoneTranslations = new Vector3[bones.Count];
				frame.BoneScales = new float[bones.Count];
				for (int b = 0; b < bones.Count; ++b)
				{
					// The scale is the axes' mean length: a skin's bones scale uniformly, so any
					// difference between them (or a shear from a parent's) is lost.
					var m = ToRightHanded(ToSpace(bones[b].Transform.localToWorldMatrix) * bones[b].FromRest);
					Vector3 x = m.GetColumn(0), y = m.GetColumn(1), z = m.GetColumn(2);
					var scale = (x.magnitude + y.magnitude + z.magnitude) / 3.0f;
					var spread = Mathf.Max(x.magnitude, y.magnitude, z.magnitude) - Mathf.Min(x.magnitude, y.magnitude, z.magnitude);
					if (spread > 0.001f * scale)
					{
						Debug.LogWarning($"Bone '{bones[b].Name}' is scaled by {x.magnitude:0.###}, {y.magnitude:0.###}, {z.magnitude:0.###}: a skin's bones scale uniformly, by {scale:0.###}.");
					}
					frame.BoneRotations[b] = Quaternion.LookRotation(z / scale, y / scale);
					frame.BoneTranslations[b] = m.GetColumn(3);
					frame.BoneScales[b] = scale;
				}
			}
			for (int s = 0; s < sources.Count; ++s)
			{
				var source = sources[s];
				var t = source.Transform;
				Vector3[] vertices, normals;
				System.Func<Vector3, Vector3> point, direction;
				if (source.Skin != null)
				{
					// Baked with the renderer's scale, in its space less that scale.
					source.Skin.BakeMesh(baked, true);
					vertices = baked.vertices;
					normals = baked.normals;
					var placement = ToSpace(Matrix4x4.TRS(t.position, t.rotation, Vector3.one));
					var rotation = SpaceRoot == null ? t.rotation : Quaternion.Inverse(SpaceRoot.rotation) * t.rotation;
					point = placement.MultiplyPoint3x4;
					direction = n => (rotation * n).normalized;
				}
				else
				{
					vertices = source.Mesh.vertices;
					normals = source.Mesh.normals;
					point = p => PointInSpace(t, p);
					direction = n => DirectionInSpace(t, n);
				}

				bool hasNormals = normals != null && normals.Length > 0;
				Debug.Assert(!hasNormals || normals.Length == vertices.Length);
				var positions = new Vector3[vertices.Length];
				var directions = new Vector3[vertices.Length];
				var forward = ToRightHanded(DirectionInSpace(t, Vector3.forward));
				for (int i = 0; i < vertices.Length; ++i)
				{
					positions[i] = ToRightHanded(point(vertices[i]));
					directions[i] = hasNormals ? ToRightHanded(direction(normals[i])) : forward;
				}
				frame.Positions[s] = positions;
				frame.Normals[s] = directions;
			}
			return frame;
		}

		// Whether blending a's and b's bones by weight, as the library's blend would, poses every
		// vertex within tolerance of where middle's bones pose it, and every normal within
		// NormalTolerance.
		private static bool Reproduces(Frame a, Frame b, float weight, Frame middle, float tolerance, List<Source> sources)
		{
			var blended = BlendBones(a, b, weight);
			foreach (var source in sources)
			{
				for (int i = 0; i < source.RestPositions.Length; ++i)
				{
					var rest = source.RestPositions[i];
					int b0 = source.Bones0[i], b1 = source.Bones1[i];
					var w = source.Weights[i];
					if ((Posed(blended, rest, b0, b1, w) - Posed(middle, rest, b0, b1, w)).magnitude > tolerance) return false;
					var n = source.RestNormals[i];
					if ((PosedNormal(blended, n, b0, b1, w) - PosedNormal(middle, n, b0, b1, w)).magnitude > NormalTolerance) return false;
				}
			}
			return true;
		}

		private static void AddSimpleMesh(Source source, List<Frame> frames, int sourceIndex, SimpleMesh mesh)
		{
			Mesh m = source.Mesh;
			var vertexCount = m.vertexCount;

			// Each vertex's and normal's index in the pools.
			var vertexLookup = new int[vertexCount];
			var normalLookup = new int[vertexCount];
			for (int index = 0; index < vertexCount; ++index)
			{
				if (mesh.Skinned)
				{
					// At rest with its skin, so that vertices on different bones stay apart.
					var skin = new Vector3(source.Bones0[index], source.Bones1[index], source.Weights[index]);
					vertexLookup[index] = Intern(mesh.VertexPool, new Track(new[] { source.RestPositions[index], skin }));
					normalLookup[index] = Intern(mesh.NormalPool, new Track(new[] { source.RestNormals[index] }));
					continue;
				}
				var positions = new Vector3[frames.Count];
				var normals = new Vector3[frames.Count];
				for (int f = 0; f < frames.Count; ++f)
				{
					positions[f] = frames[f].Positions[sourceIndex][index];
					normals[f] = frames[f].Normals[sourceIndex][index];
				}
				vertexLookup[index] = Intern(mesh.VertexPool, new Track(positions));
				normalLookup[index] = Intern(mesh.NormalPool, new Track(normals));
			}

			// Texcoords and colours are pooled as triangles use them (below), rather than for every
			// vertex up front, so any that a baked material replaces are left out of the export.
			var texCoords = m.uv;
			bool hasTexCoords = texCoords != null && texCoords.Length > 0;
			Debug.Assert(!hasTexCoords || texCoords.Length == vertexCount);
			var colors = m.colors32;
			bool hasColors = colors != null && colors.Length > 0;
			Debug.Assert(!hasColors || colors.Length == vertexCount);
			var white = new Color32(255, 255, 255, 255);
		
			Material[] materials = source.Renderer.sharedMaterials;
			Debug.Assert(materials.Length ==  m.subMeshCount);
			for (int index = 0; index < materials.Length; ++index)
			{
				var simpleMaterial = CreateSimpleMaterial(materials[index]);
				if (simpleMaterial == null) continue;
			
				SimpleMesh.Submesh s = null;
				foreach (var submesh in mesh.Submeshes)
				{
					if (submesh.Material == simpleMaterial)
					{
						s = submesh;
						break;
					}
				}

				if (s == null)
				{
					s = new ()
					{
						Material = simpleMaterial
					};

					mesh.Submeshes.Add(s);
				}

				var bakeSource = simpleMaterial.VertexColorSource;
				bool bake = bakeSource != null;
				if (bake && !hasTexCoords)
				{
					throw new System.InvalidOperationException($"Mesh '{m.name}' has no UVs to bake material '{materials[index].name}' into vertex colours.");
				}
				// Baked triangles have no map to sample, so they all share one placeholder texcoord.
				int bakedTexCoord = bake ? Intern(mesh.TexCoordPool, Vector2.zero) : 0;
				bool vertexColors = hasColors && !simpleMaterial.IgnoreVertexColors;

				int[] triangles = m.GetTriangles(index);
				if (vertexColors) { WarnOfVertexColors(simpleMaterial, m.name, triangles, colors); }
				// With z mirrored back, Unity's triangles are clockwise in the right-handed space;
				// take each one as vertices 0, 2, 1 so its front face is counter-clockwise.
				int[] order = { 0, 2, 1 };
				var corners = new SimpleMesh.Submesh.Vertex[3];
				for (int i = 0; i < triangles.Length; i += 3)
				{
					// A palette maps each triangle into one flat-coloured cell, but its corner UVs
					// often sit exactly on the cell's edges, so sample at the UV centroid instead.
					int bakedColor = 0;
					if (bake)
					{
						var centroid = (texCoords[triangles[i]] + texCoords[triangles[i + 1]] + texCoords[triangles[i + 2]]) / 3.0f;
						bakedColor = Intern(mesh.ColorPool, SampleTexel(bakeSource, TiledTexCoord(simpleMaterial, centroid)));
					}

					for (int k = 0; k < 3; ++k)
					{
						int local = triangles[i + order[k]];
						corners[k] = new SimpleMesh.Submesh.Vertex
						{
							vertex = vertexLookup[local],
							normal = normalLookup[local],
							texCoord = bake ? bakedTexCoord : Intern(mesh.TexCoordPool, hasTexCoords ? TopDownTexCoord(texCoords[local]) : Vector2.zero),
							color = bake ? bakedColor : Intern(mesh.ColorPool, vertexColors ? colors[local] : white)
						};
					}
					s.Triangles.Add((corners[0], corners[1], corners[2]));
				}
			}
		}

		// Warns, once a material in an export, if it is textured and its triangles' vertex colours aren't all
		// white: they multiply the texture, which Unity's own shaders don't do, so a model whose
		// vertex colours are unused is exported darker than Unity shows it, or black. Only the user
		// knows whether they are meant, so they are exported either way.
		private static void WarnOfVertexColors(SimpleMaterial material, string meshName, int[] triangles, Color32[] colors)
		{
			if (material.DiffuseMap == null || VertexColorsWarned.Contains(material.Source)) return;

			int tinted = 0;
			for (int i = 0; i < triangles.Length; i += 3)
			{
				for (int k = 0; k < 3; ++k)
				{
					var c = colors[triangles[i + k]];
					if (c.r != 255 || c.g != 255 || c.b != 255) { ++tinted; break; }
				}
			}
			if (tinted == 0) return;

			VertexColorsWarned.Add(material.Source);
			Debug.LogWarning($"Material '{material.Source.name}': {tinted} of its {triangles.Length / 3} triangles in mesh '{meshName}' have vertex colours that aren't white, which tint its texture. Unity's own shaders ignore them, so it may look darker than in Unity: if they are unused, add {IgnoreVertexColorsTag} to the material's name.", material.Source);
		}

		// A wound triangle rotated so that its smallest index is first.
		private static (int, int, int) Canonical((int a, int b, int c) t)
		{
			if (t.a <= t.b && t.a <= t.c) return t;
			if (t.b <= t.a && t.b <= t.c) return (t.b, t.c, t.a);
			return (t.c, t.a, t.b);
		}

		// The whole turns to take off coordinates that start at low, so that they start from 0 up,
		// on a texture that repeats every size texels: with a tiling of scale (fixed point), only
		// turns that it takes to whole turns too leave the picture where it was. So the most turns
		// that move it by half a texel or less, or if none of the first few do, those that move it
		// least. moved is by how many texels.
		internal static (int turns, float moved) WholeTurns(float low, int scale, int size)
		{
			int first = Mathf.FloorToInt(low + TexCoordRounding);
			var best = (turns: first, moved: float.MaxValue);
			for (int turns = first; turns > first - 16; --turns)
			{
				var part = (int)(((long)turns * scale) & 4095);
				var moved = Mathf.Min(part, 4096 - part) * size / 4096.0f;
				if (moved < best.moved) { best = (turns, moved); }
				if (moved <= 0.5f) break;
			}
			return best;
		}

		// Makes a mesh's texture coordinates fit sr_3d_mesh_t::texcoords0, which holds 0 to
		// TexCoordsScale. Those of each textured submesh that leave 0 to 1 are moved by whole turns
		// to start from 0 up, if its texture repeats, and its material repeats the texture if they
		// still pass its edges. Those that all lie from 0 to 1 are left as they are.
		private static void FitTexCoords(SimpleMesh mesh)
		{
			var texCoords = mesh.TexCoords;
			mesh.TexCoordsScale = 1;
			if (System.Array.TrueForAll(texCoords, t => t.x >= 0.0f && t.x <= 1.0f && t.y >= 0.0f && t.y <= 1.0f)) return;

			var turns = new Vector2Int[mesh.Submeshes.Count];
			var furthest = 1.0f;
			for (int index = 0; index < turns.Length; ++index)
			{
				var submesh = mesh.Submeshes[index];
				var material = submesh.Material;
				// Without a texture, nothing samples them: they are only clamped, below.
				if (material.DiffuseMap == null || submesh.Triangles.Count == 0) continue;

				for (int i = 0; i < 2; ++i)
				{
					float low = float.MaxValue, high = float.MinValue;
					foreach (var (a, b, c) in submesh.Triangles)
					{
						float ta = texCoords[a.texCoord][i], tb = texCoords[b.texCoord][i], tc = texCoords[c.texCoord][i];
						low = Mathf.Min(low, Mathf.Min(ta, Mathf.Min(tb, tc)));
						high = Mathf.Max(high, Mathf.Max(ta, Mathf.Max(tb, tc)));
					}
					if (low >= -TexCoordRounding && high <= 1.0f + TexCoordRounding) continue;

					var user = $"Mesh '{mesh.Name}', material '{material.Name}': its texture coordinates along {"uv"[i]}";
					var size = i == 0 ? material.DiffuseMap.Width : material.DiffuseMap.Height;
					if (!(low * size > -MaxTexels && high * size < MaxTexels))
					{
						throw new System.InvalidOperationException($"{user} run from {low} to {high}, further than the {MaxTexels} texels sr_3d reaches.");
					}
					var scale = material.TexCoordScale[i] != 0 ? material.TexCoordScale[i] : 4096;
					if (WrapsAround(material.Wrap[i]))
					{
						var (whole, moved) = WholeTurns(low, scale, size);
						if (moved > 0.5f)
						{
							Debug.LogWarning($"{user} start at {low}, and moving them to start from 0 up moves the texture by {moved:0.#} texels, as its tiling isn't whole.", material.Source);
						}
						turns[index][i] = whole;
						low -= whole;
						high -= whole;
					}
					else if (-low * size * Mathf.Abs(scale / 4096.0f) > 0.5f)
					{
						Debug.LogWarning($"{user} start at {low}, but on a texture that doesn't repeat sr_3d's start at 0: those below are moved to 0, which stretches the texture there.", material.Source);
						low = 0.0f;
					}

					float from = low * scale / 4096.0f + material.TexCoordOffset[i] / 4096.0f;
					float to = high * scale / 4096.0f + material.TexCoordOffset[i] / 4096.0f;
					if (!material.Repeats[i] && (Mathf.Min(from, to) < -TexCoordRounding || Mathf.Max(from, to) > 1.0f + TexCoordRounding))
					{
						material.Repeats[i] = RepeatsPastEdges($"{user} take texture '{material.DiffuseMap.Name}' past its edges", material.Wrap[i], size, material.Source);
					}
					furthest = Mathf.Max(furthest, high);
				}
			}

			// A power of two, so that whole turns and texels' edges are stored exactly.
			while (mesh.TexCoordsScale + TexCoordRounding < furthest) { mesh.TexCoordsScale *= 2; }
			if (mesh.TexCoordsScale > 1)
			{
				foreach (var submesh in mesh.Submeshes)
				{
					var material = submesh.Material;
					if (material.DiffuseMap == null) continue;

					var texels = 0.0f;
					for (int i = 0; i < 2; ++i)
					{
						var tiling = material.TexCoordScale[i] != 0 ? Mathf.Abs(material.TexCoordScale[i] / 4096.0f) : 1.0f;
						texels = Mathf.Max(texels, mesh.TexCoordsScale * tiling * (i == 0 ? material.DiffuseMap.Width : material.DiffuseMap.Height));
					}
					var user = $"Mesh '{mesh.Name}', material '{material.Name}': texture coordinates up to {furthest}";
					if (texels >= MaxTexels)
					{
						throw new System.InvalidOperationException($"{user} reach further than the {MaxTexels} texels of texture '{material.DiffuseMap.Name}' that sr_3d does.");
					}
					if (texels > 65536.0f)
					{
						Debug.LogWarning($"{user} are stored in steps of {texels / 65536.0f:0.#} texels of texture '{material.DiffuseMap.Name}', which may show: split the mesh, or use its material's tiling.", material.Source);
					}
				}
			}

			mesh.TexCoordPool.Clear();
			for (int index = 0; index < turns.Length; ++index)
			{
				var triangles = mesh.Submeshes[index].Triangles;
				mesh.Submeshes[index].TexCoordTurns = turns[index];
				SimpleMesh.Submesh.Vertex Fitted(SimpleMesh.Submesh.Vertex v)
				{
					var t = texCoords[v.texCoord] - turns[index];
					for (int i = 0; i < 2; ++i) { t[i] = Mathf.Clamp(t[i], 0.0f, mesh.TexCoordsScale); }
					v.texCoord = Intern(mesh.TexCoordPool, t);
					return v;
				}
				for (int i = 0; i < triangles.Count; ++i)
				{
					var (a, b, c) = triangles[i];
					triangles[i] = (Fitted(a), Fitted(b), Fitted(c));
				}
			}
		}

		// Welds the submeshes' corners into lockstep vertices and strips them. A colour per
		// triangle where every triangle of a submesh has one, as palette-coloured meshes do, so
		// that colour seams don't split vertices or strips; else a colour per vertex; one colour
		// across the whole mesh is the mesh's.
		private static void BuildStrips(SimpleMesh mesh)
		{
			var used = new HashSet<int>();
			foreach (var s in mesh.Submeshes)
			{
				foreach (var t in s.Triangles) { used.Add(t.Item1.color); used.Add(t.Item2.color); used.Add(t.Item3.color); }
			}
			mesh.MeshColor = -1;
			if (used.Count == 1) { foreach (var c in used) mesh.MeshColor = c; }
			if (mesh.MeshColor < 0 && mesh.ColorPool.Count > 256)
			{
				throw new System.InvalidOperationException($"Mesh '{mesh.Name}' has {mesh.ColorPool.Count} colours, more than sr_3d_mesh_t's 8-bit colour indices reach: tag its materials {IgnoreVertexColorsTag} if its vertex colours are unused.");
			}
			FitTexCoords(mesh);
			mesh.HasTexCoords = mesh.TexCoordPool.Count > 1;
			mesh.HasVertexColors = false;
			mesh.LockstepVertices.Clear();
			var lockstep = new Dictionary<SimpleMesh.Submesh.Vertex, int>();

			foreach (var s in mesh.Submeshes)
			{
				bool perTriangle = mesh.MeshColor < 0;
				foreach (var t in s.Triangles)
				{
					if (t.Item1.color != t.Item2.color || t.Item1.color != t.Item3.color) { perTriangle = false; break; }
				}
				bool perVertex = mesh.MeshColor < 0 && !perTriangle;
				mesh.HasVertexColors |= perVertex;

				int Id(SimpleMesh.Submesh.Vertex v)
				{
					var key = new SimpleMesh.Submesh.Vertex
					{
						vertex = v.vertex,
						normal = v.normal,
						texCoord = mesh.HasTexCoords ? v.texCoord : 0,
						color = perVertex ? v.color : -1
					};
					int id = Intern(lockstep, key);
					if (id == mesh.LockstepVertices.Count) mesh.LockstepVertices.Add(key);
					return id;
				}

				var triangles = new List<(int a, int b, int c)>(s.Triangles.Count);
				var colorOf = new Dictionary<(int, int, int), int>();
				foreach (var t in s.Triangles)
				{
					var triangle = (Id(t.Item1), Id(t.Item2), Id(t.Item3));
					triangles.Add(triangle);
					if (perTriangle) colorOf[Canonical(triangle)] = t.Item1.color;
				}

				var strips = StripsOf(triangles, perTriangle ? 1 : 0, s.Material.Name);

				s.Strips.Clear();
				s.StripLengths.Clear();
				s.TriangleColors = perTriangle ? new List<int>() : null;
				foreach (var strip in strips)
				{
					s.Strips.AddRange(strip);
					s.StripLengths.Add(strip.Count);
					if (!perTriangle) continue;
					// Triangle k is s[k] s[k+1] s[k+2], the first two swapped for odd k. A
					// degenerate one, which is never drawn, takes the colour of the next one
					// drawn (or the last), so that a run of one colour stays one.
					int pending = 0;
					int last = 0;
					for (int k = 0; k + 2 < strip.Count; ++k)
					{
						var t = (k & 1) == 0 ? (strip[k], strip[k + 1], strip[k + 2]) : (strip[k + 1], strip[k], strip[k + 2]);
						if (t.Item1 == t.Item2 || t.Item2 == t.Item3 || t.Item1 == t.Item3) { ++pending; continue; }
						last = colorOf[Canonical(t)];
						for (; pending > 0; --pending) s.TriangleColors.Add(last);
						s.TriangleColors.Add(last);
					}
					for (; pending > 0; --pending) s.TriangleColors.Add(last);
				}

				Debug.Log($"Submesh '{s.Material.Name}': {s.Triangles.Count} triangles in {strips.Count} strips of {s.Strips.Count} vertices (was {s.Triangles.Count * 3}), colour per {(perTriangle ? "triangle" : perVertex ? "vertex" : "mesh")}.");
			}
			Debug.Log($"'{mesh.Name}': {mesh.LockstepVertices.Count} vertices from {mesh.VertexPool.Count} positions.");
		}

		// The strips of the submeshes exported since Unity last loaded its scripts, by a hash of what
		// they were made of. Making them is nearly all of an export's time, and few meshes change
		// from one export to the next.
		private static readonly Dictionary<string, List<List<int>>> KnownStrips = new ();

		// How long making them has taken. The next export of the same meshes is that much shorter.
		internal static double StrippingSeconds { get; private set; }

		// A submesh's strips (TriangleStripper.Strip), or each triangle as one if that goes wrong.
		// The caller must not change them.
		private static List<List<int>> StripsOf(List<(int a, int b, int c)> triangles, int triangleBytes, string submesh)
		{
			var made = new int[1 + triangles.Count * 3];
			made[0] = triangleBytes;
			for (int i = 0; i < triangles.Count; ++i) { (made[i * 3 + 1], made[i * 3 + 2], made[i * 3 + 3]) = triangles[i]; }
			var bytes = new byte[made.Length * sizeof(int)];
			System.Buffer.BlockCopy(made, 0, bytes, 0, bytes.Length);
			using var sha = System.Security.Cryptography.SHA256.Create();
			var key = System.Convert.ToBase64String(sha.ComputeHash(bytes));
			if (KnownStrips.TryGetValue(key, out var strips)) return strips;

			var clock = System.Diagnostics.Stopwatch.StartNew();
			strips = TriangleStripper.Strip(triangles, null, triangleBytes);
			var error = TriangleStripper.Verify(triangles, strips);
			StrippingSeconds += clock.Elapsed.TotalSeconds;
			if (error != null)
			{
				Debug.LogError($"Stripping submesh '{submesh}' went wrong ({error}); exporting its triangles unstripped.");
				return triangles.ConvertAll(t => new List<int> { t.a, t.b, t.c });
			}
			KnownStrips.Add(key, strips);
			return strips;
		}

		// Every mesh under t, t's own first: each MeshFilter and SkinnedMeshRenderer.
		private static void FindSources(Transform t, List<Source> sources, bool children = true)
		{
			var mf = t.GetComponent<MeshFilter>();
			if (mf != null && mf.sharedMesh != null)
			{
				sources.Add(new Source { Transform = t, Renderer = mf.GetComponent<Renderer>(), Mesh = mf.sharedMesh });
			}
			var smr = t.GetComponent<SkinnedMeshRenderer>();
			if (smr != null && smr.sharedMesh != null)
			{
				sources.Add(new Source { Transform = t, Renderer = smr, Mesh = smr.sharedMesh, Skin = smr });
			}

			for(int i = 0; children && i < t.childCount; i++)
			{
				FindSources(t.GetChild(i), sources);
			}
		}

		// The clips of the Animation component or Animator on root, in its order, or else, for a
		// skinned mesh, every clip of the model root was instantiated from, by name. A model's
		// clips don't animate a mesh that isn't skinned unless a component lists them, so that a
		// static model keeps exporting as it is.
		internal static List<AnimationClip> FindClips(GameObject root, bool skinned)
		{
			var clips = new List<AnimationClip>();
			foreach (var clip in AnimationUtility.GetAnimationClips(root))
			{
				if (clip != null && !clips.Contains(clip)) { clips.Add(clip); }
			}
			if (clips.Count > 0 || !skinned) return clips;

			var model = PrefabUtility.GetCorrespondingObjectFromOriginalSource(root);
			var path = AssetDatabase.GetAssetPath(model != null ? model : root);
			if (string.IsNullOrEmpty(path)) return clips;
			foreach (var asset in AssetDatabase.LoadAllAssetsAtPath(path))
			{
				if (asset is AnimationClip clip && !clip.name.StartsWith("__preview__")) { clips.Add(clip); }
			}
			clips.Sort((a, b) => string.CompareOrdinal(a.name, b.name));
			return clips;
		}

		// The clips of t's Animator or Animation (FindClips), or null if it has none or no clips. A
		// model's Animator with no controller, which Unity adds to every model it imports, has its
		// model's clips if a skin is under it, and else none.
		internal static List<AnimationClip> AnimatorClips(Transform t)
		{
			if (t.GetComponent<Animator>() == null && t.GetComponent<Animation>() == null) return null;
			bool skinned = System.Array.Exists(t.GetComponentsInChildren<SkinnedMeshRenderer>(true), s => s.sharedMesh != null);
			var clips = FindClips(t.gameObject, skinned);
			return clips.Count > 0 ? clips : null;
		}

		// Samples clip at SampleRate and keeps the frames that blending can't reproduce: always the
		// first, and the last unless the clip loops, when the library blends its last kept frame
		// into its first instead. A clip loops when it is set to, or unless loopsAsSet, when it
		// ends where it starts.
		private static SimpleClip BakeClip(GameObject root, AnimationClip clip, List<Source> sources, List<Bone> bones, Mesh baked, float tolerance, List<Frame> frames, bool loopsAsSet)
		{
			var length = clip.length;
			int intervals = length > 0.0f ? Mathf.Max(1, Mathf.RoundToInt(length * SampleRate)) : 0;
			var samples = new List<Frame>();
			var times = new List<float>();
			for (int i = 0; i <= intervals; ++i)
			{
				var time = intervals > 0 ? length * i / intervals : 0.0f;
				AnimationMode.BeginSampling();
				AnimationMode.SampleAnimationClip(root, clip, time);
				AnimationMode.EndSampling();
				samples.Add(SampleFrame(sources, baked, bones));
				times.Add(time);
			}

			int last = intervals;
			bool loops = intervals > 0 && (clip.isLooping || (!loopsAsSet && Reproduces(samples[0], samples[0], 0.0f, samples[last], tolerance, sources)));
			if (loops) { samples[last] = samples[0]; }

			// From each kept frame, reach as far as blending to it reproduces every frame between.
			var kept = new List<int> { 0 };
			for (int from = 0; from < last;)
			{
				int to = from + 1;
				while (to < last)
				{
					bool spans = true;
					for (int j = from + 1; j <= to && spans; ++j)
					{
						var weight = (times[j] - times[from]) / (times[to + 1] - times[from]);
						spans = Reproduces(samples[from], samples[to + 1], weight, samples[j], tolerance, sources);
					}
					if (!spans) break;
					++to;
				}
				kept.Add(to);
				from = to;
			}
			if (loops) { kept.RemoveAt(kept.Count - 1); }

			var simpleClip = new SimpleClip
			{
				Name = clip.name,
				FirstFrame = frames.Count,
				Duration = length,
				Loops = loops,
				EvenlySpaced = kept.Count == (loops ? intervals : intervals + 1),
				FramesPerSecond = intervals > 0 ? intervals / length : SampleRate,
				SampledCount = loops ? intervals : intervals + 1
			};
			foreach (var k in kept)
			{
				frames.Add(samples[k]);
				simpleClip.FrameTimes.Add(times[k]);
			}
			Debug.Log($"Clip '{clip.name}': {length:0.###} s, {kept.Count} of {simpleClip.SampledCount} frames kept{(loops ? ", looping" : "")}.");
			return simpleClip;
		}

		// Whether two matrices are the same to within rounding.
		private static bool SameMatrix(Matrix4x4 a, Matrix4x4 b)
		{
			for (int i = 0; i < 16; ++i)
			{
				if (Mathf.Abs(a[i] - b[i]) > 1e-5f) return false;
			}
			return true;
		}

		// The skin's bones, and each source's vertices at rest on them, as the sources are posed
		// now: a SkinnedMeshRenderer's in its bind pose, on its two heaviest bones of Unity's up
		// to four, renormalised; a MeshFilter's on a bone of its own, as it is placed now.
		private static List<Bone> CreateSkin(List<Source> sources)
		{
			var bones = new List<Bone>();
			foreach (var source in sources)
			{
				var m = source.Mesh;
				var vertices = m.vertices;
				var normals = m.normals;
				bool hasNormals = normals != null && normals.Length == vertices.Length;
				int count = vertices.Length;
				source.RestPositions = new Vector3[count];
				source.RestNormals = new Vector3[count];
				source.Bones0 = new int[count];
				source.Bones1 = new int[count];
				source.Weights = new float[count];
				var placement = ToSpace(source.Transform.localToWorldMatrix);
				int first = bones.Count;
				if (source.Skin != null)
				{
					// Renderers that share a skeleton share its bones: one bone for each transform
					// and bind pose.
					var bindposes = m.bindposes;
					var skinBones = source.Skin.bones;
					var fromRest = placement.inverse;
					var boneIndices = new int[skinBones.Length];
					for (int i = 0; i < skinBones.Length; ++i)
					{
						var bone = new Bone { Name = skinBones[i].name, Transform = skinBones[i], FromRest = bindposes[i] * fromRest };
						boneIndices[i] = bones.FindIndex(b => b.Transform == bone.Transform && SameMatrix(b.FromRest, bone.FromRest));
						if (boneIndices[i] < 0)
						{
							boneIndices[i] = bones.Count;
							bones.Add(bone);
						}
					}
					// A vertex on no bone stays with the renderer, as M3G's SkinnedMesh keeps it in
					// the mesh's own space: on a bone of the renderer's own, made if one needs it.
					var weights = m.boneWeights;
					int rendererBone = -1;
					int unweighted = 0;
					for (int i = 0; i < count; ++i)
					{
						var w = weights[i];
						if (w.weight0 <= 0.0f)
						{
							if (rendererBone < 0)
							{
								rendererBone = bones.Count;
								bones.Add(new Bone { Name = source.Transform.name, Transform = source.Transform, FromRest = SpaceRoot == null ? source.Transform.worldToLocalMatrix : placement.inverse });
							}
							source.Bones0[i] = source.Bones1[i] = rendererBone;
							source.Weights[i] = 0.0f;
							++unweighted;
							continue;
						}
						var total = w.weight0 + w.weight1;
						source.Bones0[i] = boneIndices[w.boneIndex0];
						source.Bones1[i] = boneIndices[w.weight1 > 0.0f ? w.boneIndex1 : w.boneIndex0];
						source.Weights[i] = total > 0.0f ? w.weight1 / total : 0.0f;
					}
					if (unweighted > 0)
					{
						Debug.LogWarning($"'{source.Transform.name}': {unweighted} vertices on no bone stay with the renderer, on a bone of its own.");
					}
				}
				else
				{
					bones.Add(new Bone { Name = source.Transform.name, Transform = source.Transform, FromRest = SpaceRoot == null ? source.Transform.worldToLocalMatrix : placement.inverse });
					for (int i = 0; i < count; ++i) { source.Bones0[i] = source.Bones1[i] = first; }
				}
				var forward = ToRightHanded(placement.MultiplyVector(Vector3.forward).normalized);
				for (int i = 0; i < count; ++i)
				{
					source.RestPositions[i] = ToRightHanded(placement.MultiplyPoint3x4(vertices[i]));
					source.RestNormals[i] = hasNormals ? ToRightHanded(placement.MultiplyVector(normals[i]).normalized) : forward;
				}
			}
			return bones;
		}

		// The mesh under t, every MeshFilter and SkinnedMeshRenderer in it, in model space. With
		// clips (FindClips) and a SkinnedMeshRenderer or a mesh that moves with them, a skin with
		// key frames baked from every clip; otherwise one frame, as the meshes are posed.
		public static SimpleMesh CreateSimpleMesh(Transform t)
		{
			SpaceRoot = null;
			return CreateSimpleMeshInSpace(t, true, t.gameObject, null, false);
		}

		// t's own MeshFilter's or SkinnedMeshRenderer's mesh, in t's own space (SpaceRoot). With
		// clips, sampled on clipRoot, a skin with key frames baked from each, looping as the clip
		// is set to; with none, as it is posed.
		public static SimpleMesh CreateSimpleMesh(Transform t, GameObject clipRoot, List<AnimationClip> clips)
		{
			SpaceRoot = t;
			try
			{
				return CreateSimpleMeshInSpace(t, false, clipRoot, clips, true);
			}
			finally
			{
				SpaceRoot = null;
			}
		}

		// clips null for FindClips' on clipRoot.
		private static SimpleMesh CreateSimpleMeshInSpace(Transform t, bool children, GameObject clipRoot, List<AnimationClip> withClips, bool loopsAsSet)
		{
			SimpleMesh mesh = new SimpleMesh
			{
				Name = t.name.ToLower().Replace(" ", "_").Replace("-", "_")
			};

			var sources = new List<Source>();
			FindSources(t, sources, children);
			var baked = new Mesh();
			var frames = new List<Frame> { SampleFrame(sources, baked, null) };

			bool skinned = sources.Exists(s => s.Skin != null);
			var clips = withClips ?? FindClips(clipRoot, skinned);
			if (clips.Count > 0)
			{
				var bones = CreateSkin(sources);
				if (bones.Count > 255)
				{
					Debug.LogError($"'{t.name}' has {bones.Count} bones: sr_3d_skin_t's bone indices reach 255.");
				}
				mesh.Skinned = true;
				foreach (var bone in bones)
				{
					mesh.BoneNames.Add(bone.Name);
					mesh.BoneTransforms.Add(bone.Transform);
					mesh.BoneFromRest.Add(bone.FromRest);
				}

				// The tolerance is a fraction of the mesh's size as it's posed.
				var bounds = new Bounds();
				bool first = true;
				foreach (var positions in frames[0].Positions)
				{
					foreach (var p in positions)
					{
						if (first) { bounds = new Bounds(p, Vector3.zero); first = false; }
						else { bounds.Encapsulate(p); }
					}
				}
				var tolerance = PositionTolerance * Mathf.Max(bounds.size.x, bounds.size.y, bounds.size.z);

				frames.Clear();
				bool wasSampling = AnimationMode.InAnimationMode();
				if (!wasSampling) { AnimationMode.StartAnimationMode(); }
				try
				{
					foreach (var clip in clips)
					{
						int firstFrame = frames.Count;
						mesh.Clips.Add(BakeClip(clipRoot, clip, sources, bones, baked, tolerance, frames, loopsAsSet));
						// How far the library's two bones a vertex put it from Unity's own skinning
						// (up to four), in the clip's key frames: large at a joint that twists.
						float worst = 0.0f;
						for (int f = firstFrame; f < frames.Count; ++f)
						{
							for (int s = 0; s < sources.Count; ++s)
							{
								var source = sources[s];
								for (int i = 0; i < source.RestPositions.Length; ++i)
								{
									var posed = Posed(frames[f], source.RestPositions[i], source.Bones0[i], source.Bones1[i], source.Weights[i]);
									worst = Mathf.Max(worst, (posed - frames[f].Positions[s][i]).magnitude);
								}
							}
						}
						Debug.Log($"Clip '{clip.name}': two bones a vertex are at most {worst:0.####} from Unity's skinning ({worst / tolerance:0.#} times the key frame tolerance).");
					}
				}
				finally
				{
					if (!wasSampling) { AnimationMode.StopAnimationMode(); }
				}
				mesh.FramesCount = frames.Count;
				foreach (var frame in frames)
				{
					mesh.BoneRotations.Add(frame.BoneRotations);
					mesh.BoneTranslations.Add(frame.BoneTranslations);
					mesh.BoneScales.Add(frame.BoneScales);
				}
			}
			else if (skinned)
			{
				Debug.LogWarning($"'{t.name}' has a SkinnedMeshRenderer but no clips: exporting it as it is posed.");
			}
			Object.DestroyImmediate(baked);

			Reset();
			for (int s = 0; s < sources.Count; ++s)
			{
				AddSimpleMesh(sources[s], frames, s, mesh);
			}
			Reset();
			BuildStrips(mesh);

			if (mesh.Skinned)
			{
				var bytes = mesh.LockstepVertices.Count * 12 + mesh.FramesCount * mesh.BoneNames.Count * 16;
				Debug.Log($"'{t.name}': {mesh.LockstepVertices.Count} vertices on {mesh.BoneNames.Count} bones, {mesh.FramesCount} key frames, {bytes / 1024} KB of them.");
			}

			return mesh;
		}
	}
 
	public class ExportMesh : ScriptableObject
	{
		// name as a C identifier: lower case, with anything but letters, digits and underscores
		// made an underscore, and an underscore in front of a leading digit.
		private static string CIdentifier(string name)
		{
			var sb = new StringBuilder();
			foreach (var c in name.ToLower())
			{
				sb.Append(char.IsLetterOrDigit(c) && c < 128 || c == '_' ? c : '_');
			}
			if (sb.Length == 0 || char.IsDigit(sb[0])) { sb.Insert(0, '_'); }
			return sb.ToString();
		}

		// A fixed-point number k / 4096 (1 << SR_FIXED_SHIFT) written so that SR_FLOAT_TO_FIXED
		// gives k back exactly.
		private static string FixedText(long k)
		{
			return "SR_FLOAT_TO_FIXED(" + (k / 4096.0).ToString("R", System.Globalization.CultureInfo.InvariantCulture) + ")";
		}

		// The positions as sr_3d_mesh_t stores them: 16 bits a coordinate, 32768 standing for
		// 2^RangeLog2, less Center (fixed point). The range is the smallest power of two that
		// holds every position less the centre, and the centre lies on the range's steps and on
		// fixed point's, so that meshes whose positions share the steps meet exactly.
		private sealed class StoredPositions
		{
			public int RangeLog2;
			public readonly long[] Center = new long[3];
			public readonly List<short> Values = new ();
		}

		// reach: the farthest a skin's bone translations reach along an axis, which are in the
		// same steps without the centre: the range grows until they fit.
		private static StoredPositions StorePositions(IReadOnlyCollection<Vector3> vertices, double reach = 0.0)
		{
			var min = new double[3];
			var max = new double[3];
			var first = true;
			foreach (var v in vertices)
			{
				double[] p = { v.x, v.y, v.z };
				for (int axis = 0; axis < 3; ++axis)
				{
					if (first || p[axis] < min[axis]) { min[axis] = p[axis]; }
					if (first || p[axis] > max[axis]) { max[axis] = p[axis]; }
				}
				first = false;
			}
			for (int n = -16; n <= 15; ++n)
			{
				var step = System.Math.Pow(2.0, n - 15);
				var grid = System.Math.Max(step, 1.0 / 4096.0);
				var center = new double[3];
				var fits = true;
				for (int axis = 0; axis < 3; ++axis)
				{
					center[axis] = System.Math.Round((min[axis] + max[axis]) / 2.0 / grid) * grid;
					fits &= max[axis] - center[axis] <= 32767 * step && center[axis] - min[axis] <= 32768 * step;
				}
				fits &= reach <= 32767 * step;
				if (!fits) { continue; }
				var stored = new StoredPositions { RangeLog2 = n };
				for (int axis = 0; axis < 3; ++axis) { stored.Center[axis] = (long)System.Math.Round(center[axis] * 4096.0); }
				foreach (var v in vertices)
				{
					double[] p = { v.x, v.y, v.z };
					for (int axis = 0; axis < 3; ++axis)
					{
						stored.Values.Add((short)System.Math.Floor((p[axis] - center[axis]) / step + 0.5));
					}
				}
				return stored;
			}
			throw new System.InvalidOperationException("The mesh reaches too far for 16-bit positions.");
		}

		// A normal component as sr_3d_mesh_t stores it: -127 to 127 for -1 to 1.
		private static int StoredNormal(float value)
		{
			return Mathf.Clamp(Mathf.FloorToInt(value * 127.0f + 0.5f), -127, 127);
		}

		// The mesh's bounding box's half-sizes (sr_3d_mesh_t::positions_extents) about its centre,
		// as sr_3d_mesh_compute_extents() works them out from the stored positions: each axis's
		// farther end from the centre, in fixed point, rounded outwards.
		private static long[] Extents(StoredPositions stored)
		{
			var step = System.Math.Pow(2.0, stored.RangeLog2 - 15) * 4096.0;
			var extents = new long[3];
			for (int i = 0; i < stored.Values.Count; ++i)
			{
				int axis = i % 3;
				var reach = (long)System.Math.Ceiling(System.Math.Abs(stored.Values[i] * step));
				if (reach > extents[axis]) { extents[axis] = reach; }
			}
			return extents;
		}

		private static string ExtentsText(long[] extents)
		{
			return $"    .positions_extents = {{ {FixedText(extents[0])}, {FixedText(extents[1])}, {FixedText(extents[2])} }},\n";
		}

		// A skin's bounding box: as ExtentsText, over every vertex posed in every key frame as
		// the library poses it (the weights as stored), and a step and four units of fixed point
		// more for the library's rounding.
		private static long[] SkinExtents(MeshExporter.SimpleMesh mesh, StoredPositions stored, List<MeshExporter.SimpleMesh.Submesh.Vertex> vertices, MeshExporter.Track[] positionTracks)
		{
			var step = System.Math.Pow(2.0, stored.RangeLog2 - 15);
			var extents = new long[3];
			for (int f = 0; f < mesh.FramesCount; ++f)
			{
				foreach (var v in vertices)
				{
					var track = positionTracks[v.vertex].Frames;
					var weight = Mathf.RoundToInt(track[1].z * 255.0f) / 255.0f;
					var p = MeshExporter.Posed(mesh.BoneRotations[f], mesh.BoneTranslations[f], mesh.BoneScales[f], track[0], (int)track[1].x, (int)track[1].y, weight);
					double[] posed = { p.x, p.y, p.z };
					for (int axis = 0; axis < 3; ++axis)
					{
						var reach = (long)System.Math.Ceiling((System.Math.Abs(posed[axis] - stored.Center[axis] / 4096.0) + step) * 4096.0) + 4;
						if (reach > extents[axis]) { extents[axis] = reach; }
					}
				}
			}
			return extents;
		}

		// A skin vertex as sr_3d_skin_vertex_t holds it: its bones and the second's weight.
		private static (int, int, int) SkinVertex(MeshExporter.SimpleMesh mesh, MeshExporter.SimpleMesh.Submesh.Vertex vertex, int weight)
		{
			var skin = mesh.PositionTracks[vertex.vertex].Frames[1];
			int b0 = (int)skin.x;
			int b1 = weight != 0 ? (int)skin.y : b0;
			return (b0, b1, weight);
		}

		// A key frame's bone as sr_3d_skin_t::frames holds it: SR_3D_SKIN_BONE_SIZE values.
		private static int[] SkinBone(MeshExporter.SimpleMesh mesh, StoredPositions stored, int f, int b)
		{
			var step = System.Math.Pow(2.0, stored.RangeLog2 - 15);
			var q = mesh.BoneRotations[f][b];
			var t = mesh.BoneTranslations[f][b];
			var scale = Mathf.RoundToInt(mesh.BoneScales[f][b] * 4096.0f);
			if (scale < 1 || scale > 32767)
			{
				Debug.LogError($"Bone '{mesh.BoneNames[b]}' is scaled by {mesh.BoneScales[f][b]} in key frame {f}: a skin's scales are more than 0 and under 8.");
				scale = Mathf.Clamp(scale, 1, 32767);
			}
			int Rotation(float value) => Mathf.Clamp(Mathf.RoundToInt(value * 16384.0f), -16384, 16384);
			int Translation(float value) => (int)System.Math.Max(-32768.0, System.Math.Min(32767.0, System.Math.Floor(value / step + 0.5)));
			return new[] { Rotation(q.x), Rotation(q.y), Rotation(q.z), Rotation(q.w), Translation(t.x), Translation(t.y), Translation(t.z), scale };
		}

		// A skin's arrays and its sr_3d_skin_t: each vertex's bones and weight, then each key
		// frame's bones, a rotation in 14 bits, a translation in the positions' steps and a scale
		// in 12 bits.
		private static string SkinText(string baseName, MeshExporter.SimpleMesh mesh, StoredPositions stored, List<MeshExporter.SimpleMesh.Submesh.Vertex> vertices, List<int> weights, int rigidCount)
		{
			var sb = new StringBuilder();
			sb.Append($"static const sr_3d_skin_vertex_t {baseName}_skin_vertices[] PROGMEM = {{\n");
			for (int i = 0; i < vertices.Count; ++i)
			{
				var (b0, b1, weight) = SkinVertex(mesh, vertices[i], weights[i]);
				sb.Append($"    {{ {{ {b0}, {b1} }}, {weight} }},\n");
			}
			sb.Append("};\n");
			sb.Append($"static const int16_t {baseName}_skin_frames[] PROGMEM = {{\n");
			for (int f = 0; f < mesh.FramesCount; ++f)
			{
				sb.Append($"    // key frame {f}\n");
				for (int b = 0; b < mesh.BoneNames.Count; ++b)
				{
					var k = SkinBone(mesh, stored, f, b);
					sb.Append($"    {k[0],6}, {k[1],6}, {k[2],6}, {k[3],6}, {k[4],6}, {k[5],6}, {k[6],6}, {k[7],5},\n");
				}
			}
			sb.Append("};\n");
			sb.Append($"static const sr_3d_skin_t {baseName}_skin PROGMEM = {{\n");
			sb.Append($"    .vertices = {baseName}_skin_vertices, .rigid_count = {rigidCount},\n");
			sb.Append($"    .frames = {baseName}_skin_frames, .frames_count = {mesh.FramesCount}, .bones_count = {mesh.BoneNames.Count},\n");
			sb.Append("};\n");
			return sb.ToString();
		}

		// The vertices in the order they are written, and their positions as stored: a position,
		// normal and texture coordinate for each lockstep vertex, an animated mesh's at rest,
		// with its skin. A skin's vertices on one bone go first, so the strips' indices are
		// remapped (Remap, from a lockstep vertex to where it is written).
		private sealed class VertexOrder
		{
			public readonly List<MeshExporter.SimpleMesh.Submesh.Vertex> Vertices = new ();
			public int[] Remap;
			public readonly List<int> SkinWeights = new ();
			public int RigidCount;
			public StoredPositions Stored;
		}

		private static VertexOrder OrderVertices(MeshExporter.SimpleMesh mesh)
		{
			var positionTracks = mesh.PositionTracks;
			var order = new VertexOrder { Remap = new int[mesh.LockstepVertices.Count] };
			for (int pass = 0; pass < (mesh.Skinned ? 2 : 1); ++pass)
			{
				for (int i = 0; i < mesh.LockstepVertices.Count; ++i)
				{
					var v = mesh.LockstepVertices[i];
					int weight = mesh.Skinned ? Mathf.RoundToInt(positionTracks[v.vertex].Frames[1].z * 255.0f) : 0;
					if (mesh.Skinned && (weight == 0) != (pass == 0)) continue;
					order.Remap[i] = order.Vertices.Count;
					order.Vertices.Add(v);
					order.SkinWeights.Add(weight);
				}
			}
			order.RigidCount = order.SkinWeights.FindAll(w => w == 0).Count;
			var restPositions = new List<Vector3>();
			foreach (var v in order.Vertices) { restPositions.Add(positionTracks[v.vertex].Frames[0]); }
			double reach = 0.0;
			foreach (var translations in mesh.BoneTranslations)
			{
				foreach (var tr in translations) { reach = System.Math.Max(reach, System.Math.Max(System.Math.Abs(tr.x), System.Math.Max(System.Math.Abs(tr.y), System.Math.Abs(tr.z)))); }
			}
			order.Stored = StorePositions(restPositions, reach);
			if (order.Vertices.Count > ushort.MaxValue)
			{
				Debug.LogError($"'{mesh.Name}' has more vertices than sr_3d_mesh_t's 16-bit indices reach.");
			}
			int submeshes = mesh.Submeshes.FindAll(s => s.Material != null).Count;
			if (submeshes > 32)
			{
				Debug.LogError($"'{mesh.Name}' has {submeshes} submeshes: an sr_3d_mesh_t has at most 32 (SR_3D_MESH_MAX_SUBMESHES).");
			}
			return order;
		}

		// A value in fixed point, rounded.
		private static long FixedFromFloat(float seconds)
		{
			return (long)System.Math.Round(seconds * 4096.0);
		}

		// Each clip's name as a C identifier, unique among them.
		private static List<string> ClipNames(MeshExporter.SimpleMesh mesh)
		{
			return UniqueIdentifiers(mesh.Clips.ConvertAll(clip => clip.Name));
		}

		// Names as C identifiers, unique among them.
		private static List<string> UniqueIdentifiers(List<string> sourceNames)
		{
			var names = new List<string>();
			foreach (var sourceName in sourceNames)
			{
				var name = CIdentifier(sourceName);
				var unique = name;
				for (int n = 2; names.Contains(unique); ++n) { unique = $"{name}_{n}"; }
				names.Add(unique);
			}
			return names;
		}

		// The header's declarations, in the fonts' single-header pattern (apps/content/fonts): for an
		// animated mesh, an enum of its clips' indices in sr_3d_mesh_t::clips and their names; and
		// the mesh, which <NAME>_IMPLEMENTATION defines.
		private static string DeclarationsText(string baseName, MeshExporter.SimpleMesh mesh, List<string> clipNames, List<string> boneNames)
		{
			var prefix = baseName.ToUpper();
			var sb = new StringBuilder();
			sb.Append($"#ifndef {prefix}_H_\n");
			sb.Append($"#define {prefix}_H_\n");
			sb.Append("\n");
			sb.Append("#include \"sr_3d.h\"\n");
			sb.Append("\n");
			sb.Append("#ifdef  __cplusplus\n");
			sb.Append("extern \"C\" {\n");
			sb.Append("#endif\n");
			sb.Append("\n");
			if (mesh.Clips.Count > 0)
			{
				sb.Append($"// The clips of {baseName}_mesh, as exported by unity_exporter/MeshExporter.cs:\n");
				sb.Append("// indices into its sr_3d_mesh_t::clips.\n");
				sb.Append("typedef enum\n");
				sb.Append("{\n");
				for (int c = 0; c < clipNames.Count; ++c)
				{
					sb.Append($"    {prefix}_CLIP_{clipNames[c].ToUpper()},\n");
				}
				sb.Append($"    {prefix}_CLIP_COUNT\n");
				sb.Append($"}} {baseName}_clip_t;\n");
				sb.Append("\n");
				sb.Append("// The clips' names, in the same order, for an array of strings:\n");
				sb.Append($"// static const char* const names[] = {{ {prefix}_CLIP_NAMES }};\n");
				sb.Append($"#define {prefix}_CLIP_NAMES \\\n");
				for (int c = 0; c < mesh.Clips.Count; ++c)
				{
					var name = mesh.Clips[c].Name.Replace("\\", "\\\\").Replace("\"", "\\\"");
					sb.Append(c + 1 < mesh.Clips.Count ? $"    \"{name}\", \\\n" : $"    \"{name}\"\n");
				}
				sb.Append("\n");
			}
			if (mesh.Skinned)
			{
				sb.Append($"// The bones of {baseName}_mesh's skin, as exported by unity_exporter/MeshExporter.cs:\n");
				sb.Append("// for sr_3d_skin_bone_transform().\n");
				sb.Append("typedef enum\n");
				sb.Append("{\n");
				foreach (var name in boneNames) { sb.Append($"    {prefix}_BONE_{name.ToUpper()},\n"); }
				sb.Append($"    {prefix}_BONE_COUNT\n");
				sb.Append($"}} {baseName}_bone_t;\n");
				sb.Append("\n");
			}
			sb.Append("// The mesh, as exported by unity_exporter/MeshExporter.cs.\n");
			sb.Append($"extern const sr_3d_mesh_t {baseName}_mesh;\n");
			sb.Append("\n");
			sb.Append("#ifdef  __cplusplus\n");
			sb.Append("}\n");
			sb.Append("#endif\n");
			sb.Append("\n");
			sb.Append($"#endif // {prefix}_H_\n");
			sb.Append("\n");
			sb.Append($"// Compiled once in the file that defines {prefix}_IMPLEMENTATION,\n");
			sb.Append("// however many of its includes reach this header.\n");
			sb.Append($"#if defined({prefix}_IMPLEMENTATION) && !defined({prefix}_IMPLEMENTED_)\n");
			sb.Append($"#define {prefix}_IMPLEMENTED_\n");
			sb.Append("\n");
			return sb.ToString();
		}

		// A file name for an object's export: its name in lower case, spaces and dashes made
		// underscores.
		private static string MeshFileName(string objectName)
		{
			return objectName.ToLower().Replace(" ", "_").Replace("-", "_");
		}

		// The checkout of sr_backbuffer that holds this package, or null if none does.
		internal static string Checkout()
		{
			var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(ExportMesh).Assembly);
			if (package == null) return null;
			var checkout = Path.GetFullPath(Path.Combine(package.resolvedPath, "..", ".."));
			return Directory.Exists(Path.Combine(checkout, "apps")) ? checkout : null;
		}

		// The mesh folders of the checkout, so that a worktree's exporter exports into the same
		// worktree: apps/content/meshes first, for meshes two or more apps share, then each app's
		// meshes/, for its own. Empty if there's no checkout.
		private static List<string> MeshFolders()
		{
			var folders = new List<string>();
			var checkout = Checkout();
			if (checkout == null) return folders;
			var apps = Path.Combine(checkout, "apps");
			var shared = Path.Combine(apps, "content", "meshes");
			if (Directory.Exists(shared)) { folders.Add(shared); }
			var owned = new List<string>();
			foreach (var app in Directory.GetDirectories(apps))
			{
				var folder = Path.Combine(app, "meshes");
				if (folder != shared && Directory.Exists(folder)) { owned.Add(folder); }
			}
			owned.Sort(System.StringComparer.Ordinal);
			folders.AddRange(owned);
			return folders;
		}

		// Where a mesh's export goes in the checkout: the folder that holds its header, so
		// that a re-export replaces it where its owner keeps it, else apps/content/meshes. "" if
		// there's no checkout.
		private static string MeshFolder(string meshName)
		{
			var folders = MeshFolders();
			foreach (var folder in folders)
			{
				if (File.Exists(Path.Combine(folder, meshName + ".h"))) return folder;
			}
			return folders.Count > 0 ? folders[0] : "";
		}

		[MenuItem ("File/Export/Export Mesh")]
		static void Export()
		{
			if (Selection.gameObjects.Length == 0)
			{
				Debug.LogWarning("Nothing selected.");
				return;
			}

			var meshName = MeshFileName(Selection.gameObjects[0].name);
			var fileName = EditorUtility.SaveFilePanel("Export .h file", MeshFolder(meshName), meshName, "h");
			if (string.IsNullOrEmpty(fileName)) return;
			var textures = new HashSet<Texture2D>();
			foreach (var renderer in Selection.gameObjects[0].GetComponentsInChildren<Renderer>(true)) { MeshExporter.AddTextures(renderer, textures); }
			if (!MeshExporter.ReadableTextures("Export Mesh", textures)) return;
			MeshExporter.ForgetTextures();
			try
			{
				WriteMesh(Selection.gameObjects[0].transform, fileName);
			}
			catch (System.Exception e)
			{
				Debug.LogError($"'{Selection.gameObjects[0].name}' wasn't exported: {e}");
				EditorUtility.DisplayDialog("Export Mesh", $"'{Selection.gameObjects[0].name}' wasn't exported:\n\n{e.Message}", "OK");
			}
			finally
			{
				MeshExporter.ForgetTextures();
			}
		}

		// Where Export Meshes last exported to.
		private const string BatchFolderPref = "MeshExporter.BatchFolder";

		// Sorts assets by path, then name: a pack is then the same whatever order they were selected in.
		private static List<T> InOrder<T>(List<T> assets) where T : Object
		{
			assets.Sort((a, b) =>
			{
				int paths = string.CompareOrdinal(AssetDatabase.GetAssetPath(a), AssetDatabase.GetAssetPath(b));
				return paths != 0 ? paths : string.CompareOrdinal(a.name, b.name);
			});
			return assets;
		}

		// The prefabs and models selected in the Project window.
		private static List<GameObject> SelectedMeshAssets()
		{
			var assets = new List<GameObject>();
			foreach (var go in Selection.GetFiltered<GameObject>(SelectionMode.Assets))
			{
				if (EditorUtility.IsPersistent(go)) { assets.Add(go); }
			}
			return assets;
		}

		[MenuItem ("Assets/Export Meshes...", true)]
		static bool ExportSelectedAssetsValidate() => SelectedMeshAssets().Count > 0;

		// Exports every prefab and model selected in the Project window into one folder, each to
		// <its name>.h (MeshFileName), but one the checkout has to its own folder. Each is exported as Export Mesh exports it placed in a
		// scene: an instance at the origin, keeping the root's rotation and scale, made in a
		// preview scene so that the open scenes don't change.
		[MenuItem ("Assets/Export Meshes...", false, 30)]
		static void ExportSelectedAssets()
		{
			var assets = SelectedMeshAssets();
			if (assets.Count == 0) return;

			var meshFolders = MeshFolders();
			var start = EditorPrefs.GetString(BatchFolderPref, "");
			if (!Directory.Exists(start)) { start = meshFolders.Count > 0 ? meshFolders[0] : ""; }
			var folder = EditorUtility.OpenFolderPanel($"Export {assets.Count} meshes into", start, "");
			if (string.IsNullOrEmpty(folder)) return;
			EditorPrefs.SetString(BatchFolderPref, folder);

			// Into one of the checkout's mesh folders, a mesh the checkout already has replaces its
			// header in the folder that holds it, its owner's; only new meshes go into the folder
			// chosen.
			var intoCheckout = meshFolders.Exists(f => Path.GetFullPath(f) == Path.GetFullPath(folder));
			var fileNames = new List<string>();
			var existing = new List<string>();
			var seen = new HashSet<string>();
			foreach (var asset in assets)
			{
				var meshName = MeshFileName(asset.name);
				var fileName = Path.Combine(intoCheckout ? MeshFolder(meshName) : folder, meshName + ".h");
				if (intoCheckout && !File.Exists(fileName)) { fileName = Path.Combine(folder, meshName + ".h"); }
				if (!seen.Add(fileName))
				{
					EditorUtility.DisplayDialog("Export Meshes", $"Two selected assets export to {Path.GetFileName(fileName)}: rename one.", "OK");
					return;
				}
				fileNames.Add(fileName);
				if (File.Exists(fileName))
				{
					var where = Path.GetDirectoryName(fileName) == folder ? "" : $"  ({Path.GetDirectoryName(fileName)})";
					existing.Add(Path.GetFileName(fileName) + where);
				}
			}
			if (existing.Count > 0)
			{
				var list = string.Join("\n", existing.GetRange(0, Mathf.Min(existing.Count, 20)));
				if (existing.Count > 20) { list += $"\n... and {existing.Count - 20} more"; }
				if (!EditorUtility.DisplayDialog("Export Meshes", $"Replace {existing.Count} files in {folder}, or the folder named? Hand edits in them are lost.\n\n{list}", "Replace", "Cancel")) return;
			}
			var textures = new HashSet<Texture2D>();
			foreach (var asset in assets) { AddTexturesUnder(asset, textures); }
			if (!MeshExporter.ReadableTextures("Export Meshes", textures)) return;

			MeshExporter.ForgetTextures();
			var scene = EditorSceneManager.NewPreviewScene();
			int exported = 0;
			var failures = new List<string>();
			try
			{
				for (int i = 0; i < assets.Count; ++i)
				{
					var asset = assets[i];
					if (EditorUtility.DisplayCancelableProgressBar("Export Meshes", $"{asset.name} ({i + 1} of {assets.Count})", (float)i / assets.Count))
					{
						Debug.LogWarning($"Export Meshes cancelled after {exported} of {assets.Count}.");
						break;
					}
					var instance = (GameObject)PrefabUtility.InstantiatePrefab(asset, scene);
					try
					{
						instance.transform.localPosition = Vector3.zero;
						WriteMesh(instance.transform, fileNames[i]);
						++exported;
					}
					catch (System.Exception e)
					{
						// One asset that fails doesn't stop the rest.
						Debug.LogError($"'{asset.name}' wasn't exported: {e}");
						failures.Add($"{asset.name}: {e.Message}");
					}
					finally
					{
						Object.DestroyImmediate(instance);
					}
				}
			}
			finally
			{
				EditorUtility.ClearProgressBar();
				EditorSceneManager.ClosePreviewScene(scene);
				MeshExporter.ForgetTextures();
			}
			Debug.Log($"Export Meshes: {exported} of {assets.Count} exported into {folder}.");
			if (failures.Count > 0)
			{
				// Listed in a dialog as well as the console, where a warning in a batch goes unseen.
				var list = string.Join("\n\n", failures.GetRange(0, Mathf.Min(failures.Count, 10)));
				if (failures.Count > 10) { list += $"\n\n... and {failures.Count - 10} more in the console"; }
				EditorUtility.DisplayDialog("Export Meshes", $"{failures.Count} of {assets.Count} weren't exported, and their files are unchanged:\n\n{list}", "OK");
			}
		}

		// ---------------------------------------------------------------------------------------
		// Asset packs (lib/sr_assets/sr_assets.h, the sr_assets_file_*_t structs): the selected
		// meshes, their clips, materials and textures in one file, each material and texture once
		// however many meshes use it, with a header of their ids. The values are the ones the
		// mesh's header would give the C compiler, and the layout is sr_assets_write()'s.

		// A float as the C compiler reads the header's text of it, a double.
		private static double CValue(float value)
		{
			var culture = System.Globalization.CultureInfo.InvariantCulture;
			return double.Parse(value.ToString(culture), culture);
		}

		// SR_FLOAT_TO_FIXED of the header's text: truncated towards 0.
		private static int FixedOfText(float value) => (int)(CValue(value) * 4096.0);

		// SR_3D_FLOAT_TO_TEXCOORD of the header's text: in float, truncated.
		private static ushort TexCoordOfText(float value) => (ushort)(float)((float)CValue(value) * 65535.0f);

		// A texture coordinate as sr_3d_mesh_t::texcoords0 holds it, of a mesh whose TexCoordsScale
		// is over 1: 65536 stands for the scale.
		private static ushort ScaledTexCoord(float value, int scale) => (ushort)System.Math.Min(System.Math.Round(value * 65536.0 / scale), 65535.0);

		// A colour as a 565 value, red in the top 5 bits, as sr_pack_pixel() makes it.
		private static ushort Color565(Color32 c) => (ushort)(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));

		// A texel as a 565 value: sr_pixel() of an opaque one, and SR_PIXEL_MAGENTA, the chroma key,
		// for any other.
		private static ushort Pixel565(Color32 c) => c.a == 255 ? Color565(c) : (ushort)0xf81f;

		// Whether a texture is an alpha pixmap (sr_backbuffer_type_alpha), whose texels hold a
		// premultiplied colour and an alpha.
		private static bool Blended(MeshExporter.SimpleTexture texture) => texture.Alpha == MeshExporter.TextureAlpha.Blended;

		// Whether a texture is keyed (sr_backbuffer_type_keyed): whether it has a pixel that isn't
		// opaque, which Pixel565 and the header make the key.
		private static bool Keyed(MeshExporter.SimpleTexture texture)
		{
			return !Blended(texture) && System.Array.Exists(texture.Pixels, c => c.a != 255);
		}

		// A texture's pixels, then each level of its mipmaps, as sr_pixmap_create_with_args() lays them out.
		private static IEnumerable<Color32[]> Levels(MeshExporter.SimpleTexture texture)
		{
			yield return texture.Pixels;
			foreach (var level in texture.Mipmaps) { yield return level; }
		}

		// sr_assets_hash(): 32-bit FNV-1a of the name's UTF-8 bytes.
		private static uint AssetHash(string name)
		{
			uint hash = 0x811c9dc5u;
			foreach (var b in Encoding.UTF8.GetBytes(name)) { unchecked { hash = (hash ^ b) * 0x01000193u; } }
			return hash;
		}

		// An asset's #define in the ids header: its name in upper case, anything but letters and
		// digits made an underscore.
		private static string AssetMacro(string prefix, string kind, string name)
		{
			var sb = new StringBuilder($"{prefix}_{kind}_");
			foreach (var c in name.ToUpperInvariant()) { sb.Append(c < 128 && char.IsLetterOrDigit(c) ? c : '_'); }
			return sb.ToString();
		}

		private static byte[] Bytes(System.Action<BinaryWriter> write)
		{
			using var stream = new MemoryStream();
			using (var writer = new BinaryWriter(stream)) { write(writer); }
			return stream.ToArray();
		}

		// A pack as it is written: arrays and records each start on a 16-byte boundary.
		private sealed class PackBuffer
		{
			private readonly List<byte> data = new ();
			public int Size => data.Count;

			public uint Reserve(int bytes)
			{
				while (data.Count % 16 != 0) { data.Add(0); }
				var offset = (uint)data.Count;
				data.AddRange(new byte[bytes]);
				return offset;
			}

			// An array's offset, or 0 for none.
			public uint Array(byte[] bytes)
			{
				if (bytes == null || bytes.Length == 0) return 0;
				var offset = Reserve(bytes.Length);
				Put(offset, bytes);
				return offset;
			}

			public void Put(uint offset, byte[] bytes)
			{
				for (int i = 0; i < bytes.Length; ++i) { data[(int)offset + i] = bytes[i]; }
			}

			public byte[] ToArray() => data.ToArray();
		}

		// A mesh going into a pack, under its name.
		private sealed class PackMesh
		{
			public string Name;
			public MeshExporter.SimpleMesh Mesh;
			public VertexOrder Order;
			public uint FirstClip;
			// Each bone of a skin's index in its SkinnedMeshRenderer's bones, or -1 for the renderer's
			// own Transform: another instance's bones are found by them (PrefabBuilder.BonesOf).
			public int[] BoneSources;
		}

		// Where a frame's pixels are in its sheet's texture, y from the top, and in the whole frame
		// (sr_sprite_frame_t).
		private struct PackFrame
		{
			public int X, Y, W, H, OffsetX, OffsetY;
		}

		// A sprite going into a pack: an sr_3d_sprite_t and its sheet, both under its name. Its
		// sheet is in the texture's pixels top row first: y from the top.
		private sealed class PackSprite
		{
			public string Name;
			public MeshExporter.SimpleTexture Texture;
			// The whole frame is W by H. The frames are in a grid, unless Frames says where each is.
			public int X, Y, W, H, StrideX, StrideY, Columns, Count;
			public List<PackFrame> Frames;
			// Whether its texture is filtered in Unity, so it may be drawn with SR_DRAW_BILINEAR.
			public bool Smooth;
			// Its size in world units, and SR_3D_SPRITE_CENTER (0) or SR_3D_SPRITE_BOTTOM (1).
			public float Width, Height;
			public byte Anchor;
			// Particles' alone: sr_3d_sprite_t::compositing, and their material's layer, with whether
			// it is raised with those after the opaque ones (BuildPack's LayerOf).
			public byte Compositing;
			public int Layer;
			public bool AfterOpaque;
		}

		// A Unity sprite, on its way into a sheet's frames (SheetOf).
		private sealed class SpriteCell
		{
			public string Name;
			public MeshExporter.SimpleTexture Texture;
			// Its pixels, in the texture and in its rect, as an atlas can leave its empty edges out.
			public PackFrame Pixels;
			// Its rect's size, and its pivot from the rect's top left corner in half pixels, as the
			// middle of an odd size is.
			public int W, H, PivotX, PivotY;
			public float PixelsPerUnit;
			public bool Smooth;
		}

		// The sprites, sprite textures and sprite atlases selected in the Project window.
		private static List<Object> SelectedSpriteAssets()
		{
			var assets = new List<Object>();
			foreach (var o in Selection.GetFiltered<Object>(SelectionMode.Assets))
			{
				if (o is SpriteAtlas || o is Sprite) { assets.Add(o); }
				else if (o is Texture2D && AssetImporter.GetAtPath(AssetDatabase.GetAssetPath(o)) is TextureImporter { textureType: TextureImporterType.Sprite }) { assets.Add(o); }
			}
			return assets;
		}

		// A rect in a texture's pixels, which an exported sprite's must be.
		private static int WholePixels(float value, string user)
		{
			int pixels = Mathf.RoundToInt(value);
			if (Mathf.Abs(value - pixels) > 0.001f) { throw new System.InvalidOperationException($"{user}: its rect isn't in whole pixels."); }
			return pixels;
		}

		// A Unity sprite's cell: rect is where its pixels are in texture and offset where they are in its
		// own rect, both with y from the bottom.
		private static SpriteCell CellOf(string name, MeshExporter.SimpleTexture texture, Sprite sprite, Rect rect, Vector2 offset, string user)
		{
			int w = WholePixels(rect.width, user), h = WholePixels(rect.height, user), wholeH = WholePixels(sprite.rect.height, user);
			return new SpriteCell
			{
				Name = name, Texture = texture,
				Pixels = new PackFrame
				{
					X = WholePixels(rect.x, user), Y = texture.Height - WholePixels(rect.y, user) - h, W = w, H = h,
					OffsetX = WholePixels(offset.x, user), OffsetY = wholeH - WholePixels(offset.y, user) - h
				},
				W = WholePixels(sprite.rect.width, user), H = wholeH,
				PivotX = Mathf.RoundToInt(sprite.pivot.x * 2.0f), PivotY = Mathf.RoundToInt((sprite.rect.height - sprite.pivot.y) * 2.0f),
				PixelsPerUnit = sprite.pixelsPerUnit, Smooth = sprite.texture.filterMode != FilterMode.Point
			};
		}

		// A sheet with a frame for each cell. An sr_3d sprite is placed by its whole frame's centre or
		// the middle of its bottom edge, so the frame is as large as it takes for every cell's pivot to be
		// there: at the bottom if no cell goes below its pivot, else at the centre. The empty edges
		// that adds cost nothing to draw. A pivot is to the nearest half pixel, or, among cells
		// some of whose pivots are whole and some half ones, a half pixel off. A null cell is a frame that
		// draws nothing.
		private static PackSprite SheetOf(string name, List<SpriteCell> cells)
		{
			var drawn = cells.FindAll(c => c != null);
			bool halfX = drawn.TrueForAll(c => (c.PivotX & 1) != 0), halfY = drawn.TrueForAll(c => (c.PivotY & 1) != 0);
			int PivotX(SpriteCell c) => halfX ? c.PivotX : c.PivotX & ~1;
			int PivotY(SpriteCell c) => halfY ? c.PivotY : c.PivotY & ~1;
			bool bottom = !halfY && drawn.TrueForAll(c => PivotY(c) >= c.H * 2);
			int w = 1, h = 1;
			foreach (var c in drawn)
			{
				w = Mathf.Max(w, Mathf.Max(PivotX(c), c.W * 2 - PivotX(c)));
				h = Mathf.Max(h, bottom ? PivotY(c) / 2 : Mathf.Max(PivotY(c), c.H * 2 - PivotY(c)));
			}
			if (w > short.MaxValue || h > short.MaxValue) { throw new System.InvalidOperationException($"Sprite '{name}': its pivot is too far from it."); }
			var first = drawn[0];
			var sprite = new PackSprite
			{
				Name = name, Texture = first.Texture, X = first.Pixels.X, Y = first.Pixels.Y, W = w, H = h, StrideX = w, StrideY = h, Columns = 1, Count = cells.Count,
				Frames = new List<PackFrame>(), Smooth = first.Smooth, Width = w / first.PixelsPerUnit, Height = h / first.PixelsPerUnit, Anchor = (byte)(bottom ? 1 : 0)
			};
			foreach (var c in cells)
			{
				if (c == null) { sprite.Frames.Add(new PackFrame()); continue; }
				var frame = c.Pixels;
				frame.OffsetX += (w - PivotX(c)) / 2;
				frame.OffsetY += bottom ? h - PivotY(c) / 2 : (h - PivotY(c)) / 2;
				sprite.Frames.Add(frame);
			}
			// One stored whole needs no table.
			if (cells.Count == 1 && first.Pixels.W == w && first.Pixels.H == h) { sprite.Frames = null; }
			return sprite;
		}

		// A texture's selected sprites (GridSheet).
		private static void AddTextureSprites(Texture2D map, List<Sprite> sprites, List<PackSprite> into)
		{
			var texture = MeshExporter.CreateSimpleTexture(map, $"Sprite '{sprites[0].name}'");
			GridSheet(map.name, sprites.ConvertAll(sprite => CellOf(sprite.name, texture, sprite, sprite.rect, Vector2.zero, $"Sprite '{sprite.name}'")), into);
		}

		// Sprites of one texture: one sheet of frames under name, in rows from the top left, if they
		// are as big as each other, scaled alike and laid out in a grid (as Sprite Editor's Grid
		// slicing makes them), wherever their pivots are; else a sheet each, in that order.
		private static void GridSheet(string name, List<SpriteCell> cells, List<PackSprite> into)
		{
			var sorted = new List<SpriteCell>(cells);
			sorted.Sort((a, b) => a.Pixels.Y != b.Pixels.Y ? a.Pixels.Y.CompareTo(b.Pixels.Y) : a.Pixels.X.CompareTo(b.Pixels.X));
			var first = sorted[0];
			if (sorted.Count > 1 && sorted.Count <= ushort.MaxValue && sorted.TrueForAll(c => c.W == first.W && c.H == first.H && c.PixelsPerUnit == first.PixelsPerUnit))
			{
				int columns = sorted.FindAll(c => c.Pixels.Y == first.Pixels.Y).Count;
				int strideX = columns > 1 ? sorted[1].Pixels.X - first.Pixels.X : first.W;
				int strideY = sorted.Count > columns ? sorted[columns].Pixels.Y - first.Pixels.Y : first.H;
				bool grid = strideX >= first.W && strideY >= first.H;
				for (int i = 0; grid && i < sorted.Count; ++i)
				{
					grid = sorted[i].Pixels.X == first.Pixels.X + i % columns * strideX && sorted[i].Pixels.Y == first.Pixels.Y + i / columns * strideY;
				}
				if (grid)
				{
					var sheet = SheetOf(name, sorted);
					if (sheet.W == first.W && sheet.H == first.H && sheet.Frames.TrueForAll(f => f.OffsetX == 0 && f.OffsetY == 0))
					{
						// Stored whole, so the grid says where they are.
						sheet.Frames = null;
						sheet.StrideX = strideX; sheet.StrideY = strideY; sheet.Columns = columns;
					}
					into.Add(sheet);
					return;
				}
			}
			foreach (var c in sorted) { into.Add(SheetOf(c.Name, new List<SpriteCell> { c })); }
		}

		// Where a sheet's frames are, with the empty columns and rows round each one's pixels left out, so
		// that drawing skips them; or null if there are none and the grid will do. Empty is what draws
		// nothing: the key, an alpha of 0, and black that is added by a sprite that writes no depth. A
		// smooth sprite keeps one empty column or row where it has it, for SR_DRAW_BILINEAR to fade its
		// edge into.
		private static List<PackFrame> TableOf(PackSprite sprite)
		{
			var texture = sprite.Texture;
			bool blended = Blended(texture), added = (sprite.Compositing & 10) == 10; // SR_3D_DEPTH_WRITE_OFF and SR_3D_BLEND_ADD.
			bool Empty(int x, int y)
			{
				var c = texture.Pixels[y * texture.Width + x];
				return blended ? c.a == 0 : c.a != 255 || (added && Color565(c) == 0);
			}
			var table = new List<PackFrame>();
			bool needed = sprite.Frames != null;
			for (int i = 0; i < sprite.Count; ++i)
			{
				var whole = sprite.Frames != null ? sprite.Frames[i] : new PackFrame { X = sprite.X + i % sprite.Columns * sprite.StrideX, Y = sprite.Y + i / sprite.Columns * sprite.StrideY, W = sprite.W, H = sprite.H };
				int left = whole.W, top = whole.H, right = -1, bottom = -1;
				for (int y = 0; y < whole.H; ++y)
				{
					for (int x = 0; x < whole.W; ++x)
					{
						if (Empty(whole.X + x, whole.Y + y)) continue;
						left = Mathf.Min(left, x); right = Mathf.Max(right, x);
						top = Mathf.Min(top, y); bottom = y;
					}
				}
				if (right < 0)
				{
					table.Add(new PackFrame());
					needed = true;
					continue;
				}
				if (sprite.Smooth)
				{
					left = Mathf.Max(left - 1, 0); right = Mathf.Min(right + 1, whole.W - 1);
					top = Mathf.Max(top - 1, 0); bottom = Mathf.Min(bottom + 1, whole.H - 1);
				}
				var frame = new PackFrame { X = whole.X + left, Y = whole.Y + top, W = right - left + 1, H = bottom - top + 1, OffsetX = whole.OffsetX + left, OffsetY = whole.OffsetY + top };
				table.Add(frame);
				needed |= frame.W != whole.W || frame.H != whole.H;
			}
			return needed ? table : null;
		}

		// What an atlas needs for its sprites to be on its pages in the editor. Measured in Unity 2022.3 in
		// batch mode: in Sprite Atlas V1 - Always Enabled they never are.
		private const string PackerMode = "Set Sprite Packer Mode (Project Settings > Editor) to Sprite Atlas V2 - Enabled.";

		// The sprite assets that an atlas packs, by name: they know the page that they are on, which in the
		// editor the copies SpriteAtlas.GetSprites() makes don't.
		private static List<Sprite> SpritesOf(SpriteAtlas atlas)
		{
			// The files it packs, and those in the folders it packs.
			var paths = new HashSet<string>(AssetDatabase.GetDependencies(AssetDatabase.GetAssetPath(atlas), true));
			foreach (var packable in atlas.GetPackables()) { paths.Add(AssetDatabase.GetAssetPath(packable)); }
			var folders = new List<string>(paths).FindAll(AssetDatabase.IsValidFolder);
			paths.ExceptWith(folders);
			if (folders.Count > 0)
			{
				foreach (var guid in AssetDatabase.FindAssets("t:Sprite", folders.ToArray())) { paths.Add(AssetDatabase.GUIDToAssetPath(guid)); }
			}
			var sprites = new List<Sprite>();
			foreach (var path in paths)
			{
				foreach (var asset in AssetDatabase.LoadAllAssetsAtPath(path)) { if (asset is Sprite sprite && atlas.CanBindTo(sprite)) { sprites.Add(sprite); } }
			}
			// Without a packer mode it has none.
			if (sprites.Count == 0 || sprites.Count != atlas.spriteCount) { throw new System.InvalidOperationException($"Sprite atlas '{atlas.name}': found {sprites.Count} of its {atlas.spriteCount} sprites. {PackerMode}"); }
			sprites.Sort((a, b) => string.CompareOrdinal(a.name, b.name));
			return sprites;
		}

		private static void Pack(SpriteAtlas atlas) => SpriteAtlasUtility.PackAtlases(new[] { atlas }, EditorUserBuildSettings.activeBuildTarget, false);

		// The cell of a sprite of a packed atlas, on the page Unity packed it on, which becomes a
		// texture named after the atlas (and _2, _3 for the pages after its first) and is kept in pages.
		// The packing must keep the sprite an upright rect, which it may trim, and the page readable.
		private static SpriteCell AtlasCellOf(SpriteAtlas atlas, Sprite sprite, Dictionary<Texture2D, MeshExporter.SimpleTexture> pages)
		{
			var user = $"Sprite atlas '{atlas.name}', sprite '{sprite.name}'";
			if (!sprite.packed) { throw new System.InvalidOperationException($"{user}: it isn't packed. {PackerMode}"); }
			if (sprite.packingMode != SpritePackingMode.Rectangle) { throw new System.InvalidOperationException($"{user}: it is tightly packed: turn off the atlas's Tight Packing."); }
			if (sprite.packingRotation != SpritePackingRotation.None) { throw new System.InvalidOperationException($"{user}: it is packed rotated: turn off the atlas's Allow Rotation."); }
			var page = sprite.texture;
			if (!page.isReadable) { throw new System.InvalidOperationException($"{user}: the atlas isn't readable: turn on its Read/Write."); }
			if (!pages.TryGetValue(page, out var texture))
			{
				texture = new MeshExporter.SimpleTexture
				{
					Source = page,
					Name = (pages.Count == 0 ? atlas.name : $"{atlas.name}_{pages.Count + 1}").ToLower().Replace(" ", "_").Replace("-", "_"),
					Width = page.width,
					Height = page.height,
					Pixels = MeshExporter.TopRowFirst(page.GetPixels32(), page.width, page.height)
				};
				pages.Add(page, texture);
			}
			return CellOf(sprite.name, texture, sprite, sprite.textureRect, sprite.textureRectOffset, user);
		}

		// An atlas's sprites, each a sheet of one frame.
		private static void AddAtlasSprites(SpriteAtlas atlas, List<PackSprite> into)
		{
			// Its sprites are on its master's pages.
			if (atlas.isVariant) { throw new System.InvalidOperationException($"Sprite atlas '{atlas.name}' is a variant: select its master."); }
			Pack(atlas);
			var pages = new Dictionary<Texture2D, MeshExporter.SimpleTexture>();
			foreach (var sprite in SpritesOf(atlas)) { into.Add(SheetOf(sprite.name, new List<SpriteCell> { AtlasCellOf(atlas, sprite, pages) })); }
		}

		// The first of the project's atlases, by path, that packs all of sprites, packed; or null.
		private static SpriteAtlas AtlasOf(List<Sprite> sprites)
		{
			var paths = AssetDatabase.FindAssets("t:SpriteAtlas").Select(AssetDatabase.GUIDToAssetPath).ToList();
			paths.Sort(System.StringComparer.Ordinal);
			foreach (var path in paths)
			{
				var atlas = AssetDatabase.LoadAssetAtPath<SpriteAtlas>(path);
				if (atlas == null || atlas.isVariant) continue;
				Pack(atlas);
				if (sprites.TrueForAll(atlas.CanBindTo)) return atlas;
			}
			return null;
		}

		// The cells of the sprites that a renderer named user shows, null for null, all in one texture, as
		// a sheet has one image: the one that they were cut from, or if there are several, the page of
		// an atlas that they are all on.
		private static List<SpriteCell> CellsOf(List<Sprite> sprites, string user)
		{
			var drawn = sprites.FindAll(s => s != null);
			var first = drawn[0];
			var other = drawn.Find(s => s.pixelsPerUnit != first.pixelsPerUnit);
			if (other != null)
			{
				throw new System.InvalidOperationException($"'{user}': its clips show '{first.name}', of {first.pixelsPerUnit} pixels per unit, and '{other.name}', of {other.pixelsPerUnit}, and a sheet has one scale: give them the same.");
			}
			if (MeshExporter.SpriteSources(sprites).Count == 1)
			{
				string UserOf(Sprite s) => $"Sprite '{s.name}' of '{user}'";
				var texture = MeshExporter.CreateSimpleTexture(MeshExporter.SpriteSource(first), UserOf(first));
				return sprites.ConvertAll(s => s == null ? null : CellOf(s.name, texture, s, s.rect, Vector2.zero, UserOf(s)));
			}
			// Each place's name, with the sprites there.
			static string Places(IEnumerable<IGrouping<string, Sprite>> places)
			{
				var lines = places.Select(p => $"{p.Key} ({string.Join(", ", p.Select(s => $"'{s.name}'"))})").ToList();
				return string.Join(", ", lines.Take(8)) + (lines.Count > 8 ? $" and {lines.Count - 8} more" : "");
			}
			var atlas = AtlasOf(drawn);
			if (atlas == null)
			{
				throw new System.InvalidOperationException($"'{user}': its clips show sprites of several textures, and a sheet has one image: {Places(drawn.GroupBy(s => $"'{MeshExporter.SpriteSource(s).name}'"))}. Put them in one texture, or all in one sprite atlas.");
			}
			var pages = new Dictionary<Texture2D, MeshExporter.SimpleTexture>();
			var cells = sprites.ConvertAll(s => s == null ? null : AtlasCellOf(atlas, s, pages));
			if (pages.Count > 1)
			{
				throw new System.InvalidOperationException($"'{user}': its clips show sprites on {pages.Count} pages of sprite atlas '{atlas.name}', and a sheet has one image: {Places(drawn.GroupBy(s => $"'{pages[s.texture].Name}'"))}. Raise the atlas's Max Texture Size, or give them an atlas of their own.");
			}
			return cells;
		}

		// The sprites of assets as the pack holds them, in assets' order: an atlas's by name, a
		// texture's from its top left.
		private static List<PackSprite> CollectSprites(List<Object> assets)
		{
			var sprites = new List<PackSprite>();
			var seen = new HashSet<Sprite>();
			foreach (var asset in assets)
			{
				if (asset is SpriteAtlas atlas) { AddAtlasSprites(atlas, sprites); continue; }
				var texturePath = AssetDatabase.GetAssetPath(asset);
				var map = AssetDatabase.LoadAssetAtPath<Texture2D>(texturePath);
				var ofTexture = new List<Sprite>();
				if (asset is Sprite one) { if (seen.Add(one)) { ofTexture.Add(one); } }
				else
				{
					foreach (var o in AssetDatabase.LoadAllAssetsAtPath(texturePath)) { if (o is Sprite s && seen.Add(s)) { ofTexture.Add(s); } }
				}
				if (ofTexture.Count > 0) { AddTextureSprites(map, ofTexture, sprites); }
			}
			return sprites;
		}

		// A placement in Unity's space: a scale, then a rotation, then a translation, as a
		// Transform's local values and sr_3d_placement_t are.
		private readonly struct Placement
		{
			public readonly Vector3 Position;
			public readonly Quaternion Rotation;
			public readonly Vector3 Scale;

			public Placement(Vector3 position, Quaternion rotation, Vector3 scale)
			{
				Position = position;
				Rotation = rotation;
				Scale = scale;
			}

			public static readonly Placement Identity = new (Vector3.zero, Quaternion.identity, Vector3.one);

			public static Placement Local(Transform t) => new (t.localPosition, t.localRotation, t.localScale);

			// This one, then inner in its space: a placement only while this one scales uniformly
			// or inner doesn't turn, as otherwise the product shears (PrefabBuilder.CanFold).
			public Placement Then(Placement inner) => new (Position + Rotation * Vector3.Scale(Scale, inner.Position), Rotation * inner.Rotation, Vector3.Scale(Scale, inner.Scale));

			public bool ScalesUniformly => Mathf.Abs(Scale.x - Scale.y) <= 1e-5f * Mathf.Abs(Scale.x) && Mathf.Abs(Scale.x - Scale.z) <= 1e-5f * Mathf.Abs(Scale.x);
		}

		// sr_3d_node_t::kind and ::flags.
		private const byte NodeKindMesh = 1, NodeKindSprite = 2, NodeKindCamera = 3, NodeKindLight = 4, NodeKindParticles = 5;
		private const byte NodeHidden = 1, NodeOnBone = 4, NodeSkinPosedByAnimation = 8;

		// A prefab's node: sr_3d_node_t, in Unity's space until it is written. User names it in
		// messages.
		private sealed class PackNode
		{
			public string User;
			public Placement Placement;
			public uint Id, Scope;
			public int Object, Parent, Frame, Animation;
			public byte Kind, Flags, Bone, Fade;
		}

		// sr_3d_node_channel_t::property.
		private const byte ChannelTranslation = 0, ChannelRotation = 1, ChannelScale = 2, ChannelVisible = 3, ChannelFade = 4, ChannelFrame = 5;
		// The first of a material's channels, SR_3D_NODE_CHANNEL_EMISSIVE.
		private const byte ChannelMaterial = 7;
		// A light's and a camera's, which come after a material's: SR_3D_NODE_CHANNEL_LIGHT_COLOR,
		// _CAMERA_FOVY and _CAMERA_PLANES.
		private const byte ChannelLightColor = 14, ChannelCameraFovy = 15, ChannelCameraPlanes = 16;
		// SR_3D_NODE_CHANNEL_PARTICLES_RATE.
		private const byte ChannelParticlesRate = 17;
		// SR_3D_NODE_CHANNEL_STEPPED, which a PackAnimation's channel has with its property.
		private const byte ChannelStepped = 0x80;
		// How far a fade blended between key frames may be from the clip's, of 255.
		private const float FadeTolerance = 2.0f;

		// A prefab's animation: sr_3d_prefab_animation_t, its key frames' values as the nodes hold
		// them. With no channels it has no clips either, and plays its skins' meshes'. ClipNames
		// are its clips' names for the ids header, its skins' when it has no clips of its own.
		private sealed class PackAnimation
		{
			public int Node;
			// A material's channel is of a submesh; a node's own, a light's and a camera's have 0.
			public readonly List<(int node, byte property, byte submesh)> Channels = new ();
			public readonly List<int[]> Frames = new ();
			public readonly List<MeshExporter.SimpleClip> Clips = new ();
			public List<string> ClipNames = new ();
			public uint FirstClip;
		}

		// sr_3d_node_camera_t, and sr_3d_node_light_t, as Unity's values.
		private sealed class PackCamera
		{
			public float Fovy, Near, Far;
			public uint Scope;
			public byte Type;
		}

		private sealed class PackLight
		{
			public Vector3 Color, Attenuation;
			public float SpotAngle;
			public uint Scope;
			public byte Type;
		}

		// sr_3d_node_particles_t, as Unity's values: vectors are in Unity's space.
		private sealed class PackParticles
		{
			public PackSprite Sprite;
			public float Rate, Lifetime = 1.0f, LifetimeVariation, ScaleBirth = 1.0f, ScaleDeath = 1.0f, ScaleVariation;
			public Vector3 PositionVariation, Velocity, VelocityVariation, Acceleration;
			public byte FadeBirth, FadeDeath;
			public bool Flips;
			public int Burst, MaxParticles = 1000;
			// The most that a clip raises Rate to, or 0.
			public float MostRate;

			// sr_3d_node_particles_t::capacity: 0, for what its rate and burst need, unless that is
			// over Max Particles, or a clip raises the rate. One that emits nothing by itself, which
			// is for the game to do, has room for 64 rather than Max Particles, which is 1000 unless
			// changed.
			public int Capacity
			{
				get
				{
					int most = Mathf.Clamp(MaxParticles, 1, ushort.MaxValue);
					var rate = Mathf.Max(Rate, MostRate);
					if (rate <= 0.0f && Burst == 0) return Mathf.Min(most, 64);
					var needed = System.Math.Ceiling((double)rate * (Lifetime + LifetimeVariation)) + Burst;
					return needed > most ? most : MostRate > Rate ? (int)needed : 0;
				}
			}
		}

		// The most of sr_3d_particles_emitter_t::rate, and of its lifetime and variation together.
		private const float MostParticlesRate = 4095.0f, MostParticlesLifetime = 255.0f;

		// A prefab going into a pack: its nodes, the first left all 0 for the instance's group,
		// the meshes, sprites, cameras, lights and particles they hold, and its animations. A scene's
		// environment has no name, so no id.
		private sealed class PackPrefab
		{
			public string Name;
			public readonly List<PackNode> Nodes = new () { null };
			public readonly List<PackMesh> Meshes = new ();
			public readonly List<PackSprite> Sprites = new ();
			public readonly List<PackCamera> Cameras = new ();
			public readonly List<PackLight> Lights = new ();
			public readonly List<PackParticles> Particles = new ();
			public readonly List<PackAnimation> Animations = new ();
			// The camera nodes, with their cameras, for a scene to choose its own from.
			public readonly List<(int node, Camera camera)> CameraNodes = new ();
			// The light nodes, with their lights, for clips that animate them.
			public readonly List<(int node, Light light)> LightNodes = new ();
			// The particle nodes, with their systems, likewise.
			public readonly List<(int node, ParticleSystem system)> ParticleNodes = new ();
			public int Folded;
		}

		// A scene going into a pack: sr_assets_file_scene_t, as Unity's values.
		private sealed class PackScene
		{
			public string Name;
			public PackPrefab Environment;
			public int Camera;
			public string CameraName;	// null without one.
			public byte Clear = SceneClearColor;
			public Color32 Background = new (0, 0, 0, 255);
			public bool Fog;
			public Color32 FogColor;
			public float FogNear, FogFar;
		}

		// sr_3d_scene_t::clear.
		private const byte SceneClearNone = 0, SceneClearZBuffer = 1, SceneClearColor = 2;

		// Turns prefabs and scenes into nodes, adding the meshes and sprites they hold to the pack's,
		// each once: a mesh is shared by the nodes whose MeshFilters share its Mesh and materials,
		// and a sprite by those whose SpriteRenderers show the same Sprites (SpriteObject).
		//
		// A GameObject is a node holding its MeshFilter's or SkinnedMeshRenderer's mesh, in its own
		// space, else its SpriteRenderer's sprite, else its Camera, else its Light, else its
		// ParticleSystem; any more of those
		// it has are nodes under it. A disabled renderer or light, which Unity doesn't draw or light
		// with, is left out; a disabled camera is kept, for the game to switch to. A GameObject with
		// none of these is a group. Its node's id is the hash of its name if it is tagged, else 0, and
		// its scope the bit of its layer, so a pick whose scope leaves out bit 2 misses what is on
		// Unity's Ignore Raycast layer. An inactive one is hidden, and an SR.Fade is its node's fade; one
		// tagged EditorOnly is left out with its subtree, as a build leaves it out.
		//
		// An Animator or Animation with clips makes an animation on its node, of every clip, sampled
		// on what it moves (SampleAnimation): each node under it, down to the next Animator, gets
		// channels of what its clips change, its materials' (AnimatedMaterials) and its sprite's too. Its skins' meshes have key frames of the same clips,
		// and their nodes SR_3D_NODE_SKIN_POSED_BY_ANIMATION. Their bones aren't nodes: a
		// GameObject under one is a node on that bone of the first skin with it (AddOnBone).
		//
		// A group that a game can't find, being untagged, and that changes nothing, being active and
		// without an SR.Fade, is folded away, its placement multiplied into its children's, as each node costs each draw its
		// placing: unless it scales unevenly above a child that turns, which no placement holds. With
		// names (NamesAll), every GameObject is kept as a node with an id.
		private sealed class PrefabBuilder
		{
			public readonly List<PackMesh> Meshes;
			public readonly List<PackSprite> Sprites;
			// The tagged nodes' names, and their ids.
			public readonly SortedDictionary<string, uint> NodeNames = new (System.StringComparer.Ordinal);
			private readonly Dictionary<string, PackMesh> meshesByKey = new ();
			private readonly Dictionary<string, PackSprite> spritesByKey = new ();
			// Called with a mesh's name before it is made, for progress; may throw to stop.
			public System.Action<string> MeshStarted;
			// Whether the pack shows its hierarchy as Unity does, for pack_viewer: every GameObject has
			// its name's id, tagged or not, and no group is folded away.
			public bool NamesAll;
			// The untagged nodes' names and ids, with NamesAll. The ids header leaves them out.
			public readonly SortedDictionary<string, uint> UntaggedNames = new (System.StringComparer.Ordinal);

			// Adds to the pack's meshes and sprites, those already there kept.
			public PrefabBuilder(List<PackMesh> meshes, List<PackSprite> sprites)
			{
				Meshes = meshes;
				Sprites = sprites;
			}

			// A prefab of root's instance. The game places the instance, so the root's position is
			// left out, as Export Asset Pack (Flattened) leaves it: its rotation and scale stay.
			public PackPrefab Prefab(string name, Transform root)
			{
				var prefab = new PackPrefab { Name = name };
				Add(prefab, root, 0, Placement.Identity, () => Placement.Identity, true, null);
				return prefab;
			}

			// A scene of an open scene's root GameObjects, with the camera tagged MainCamera as
			// Camera.main finds it, else the first, and the scene's linear fog and ambient light,
			// which is a node of its own, the last. A prefab has none. Its RenderSettings
			// are the active scene's, so the scene must be active.
			public PackScene Scene(string name, GameObject[] roots)
			{
				var environment = new PackPrefab();
				foreach (var root in roots) { Add(environment, root.transform, 0, Placement.Identity, () => Placement.Identity, false, null); }
				var sky = RenderSettings.ambientSkyColor;
				if (sky.r > 0.0f || sky.g > 0.0f || sky.b > 0.0f)
				{
					int node = AddNode(environment, "Ambient light", 0, Placement.Identity, 0xffffffffu, null, 0);
					environment.Nodes[node].Kind = NodeKindLight;
					environment.Nodes[node].Object = environment.Lights.Count;
					environment.Lights.Add(new PackLight { Color = new Vector3(sky.r, sky.g, sky.b), Scope = 0xffffffffu, Type = 0 });
				}
				var packScene = new PackScene { Name = name, Environment = environment };
				var chosen = environment.CameraNodes.Find(c => c.camera.CompareTag("MainCamera"));
				if (chosen.camera == null && environment.CameraNodes.Count > 0) { chosen = environment.CameraNodes[0]; }
				if (chosen.camera != null)
				{
					var camera = chosen.camera;
					packScene.Camera = chosen.node;
					packScene.CameraName = camera.name;
					packScene.Background = camera.backgroundColor;
					packScene.Background.a = 255;
					switch (camera.clearFlags)
					{
					case CameraClearFlags.Skybox:
						Debug.LogWarning($"Scene '{name}': camera '{camera.name}' clears to a skybox, which is cleared to its background colour.");
						break;
					case CameraClearFlags.Depth: packScene.Clear = SceneClearZBuffer; break;
					case CameraClearFlags.Nothing: packScene.Clear = SceneClearNone; break;
					}
				}
				else
				{
					Debug.LogWarning($"Scene '{name}' has no camera: it is cleared to black and drawn through the game's.");
				}
				if (RenderSettings.fog)
				{
					if (RenderSettings.fogMode != FogMode.Linear)
					{
						Debug.LogWarning($"Scene '{name}': its fog is {RenderSettings.fogMode}, and only linear fog is exported: it has none.");
					}
					else if (RenderSettings.fogStartDistance < 0.0f || RenderSettings.fogEndDistance <= RenderSettings.fogStartDistance)
					{
						Debug.LogWarning($"Scene '{name}': its fog ends at {RenderSettings.fogEndDistance}, not beyond its start at {RenderSettings.fogStartDistance} and 0: it has none.");
					}
					else
					{
						packScene.Fog = true;
						packScene.FogColor = RenderSettings.fogColor;
						packScene.FogNear = RenderSettings.fogStartDistance;
						packScene.FogFar = RenderSettings.fogEndDistance;
					}
				}
				return packScene;
			}

			// An Animator's or Animation's subtree while it is added: its clips, what they can move,
			// and its skins' skeleton.
			private sealed class AnimatedRoot
			{
				public Transform Root;
				public List<AnimationClip> Clips;
				public int Node;
				// The nodes its clips can move: each one's GameObject, placement, whether it shows and
				// its fade, as the GameObjects are posed now.
				public readonly List<(int node, Transform t, System.Func<Placement> place, System.Func<bool> shows, System.Func<byte> fade, string user)> Moved = new ();
				// Each bone's Transform, with the node of the first skin that has it, the skin's
				// Transform and mesh, and the bone's index in it.
				public readonly Dictionary<Transform, (int node, Transform skin, MeshExporter.SimpleMesh mesh, int bone)> Bones = new ();
				// The skins' bones, and the Transforms between them and Root that hold nothing and
				// aren't tagged. None is a node: the skins' key frames move them.
				public readonly HashSet<Transform> Skeleton = new ();
				// The groups under Root folded away, whose clips' turning them off hides the nodes
				// under them.
				public readonly HashSet<Transform> Folded = new ();
				// Its skins, whether or not they are exported.
				public readonly List<SkinnedMeshRenderer> SkinRenderers = new ();
				// Skeleton Transforms reached while nodes are made, whose subtrees are added once the
				// rest are.
				public readonly List<Transform> Deferred = new ();
				// What the skeleton holds, found and not yet added (AddSkeletons).
				public readonly List<(Transform t, Objects objects)> Held = new ();
				// The nodes whose skins its clips pose.
				public readonly List<int> Skins = new ();
				// The sprite nodes, with their renderers and the sprites that each one's sheet has as its
				// frames, some of which may be null.
				public readonly Dictionary<int, (SpriteRenderer renderer, List<Sprite> sprites)> Sprites = new ();
			}

			// Adds t and its subtree under parent. outer is what folded groups above it leave to be
			// multiplied in, and outerNow gives it as the GameObjects are posed now. dropPosition
			// leaves out t's position at rest, from its clips' positions too. animated is the
			// subtree of the Animator above t, or null.
			private void Add(PackPrefab prefab, Transform t, int parent, Placement outer, System.Func<Placement> outerNow, bool dropPosition, AnimatedRoot animated)
			{
				if (t.CompareTag("EditorOnly")) return;
				if (animated != null && animated.Skeleton.Contains(t))
				{
					animated.Deferred.Add(t);
					return;
				}
				var rest = dropPosition ? t.localPosition : Vector3.zero;
				Placement LocalNow() => new (t.localPosition - rest, t.localRotation, t.localScale);
				var placement = outer.Then(LocalNow());
				System.Func<Placement> placementNow = () => outerNow().Then(LocalNow());
				var objects = new Objects(t, true);
				var clips = MeshExporter.AnimatorClips(t);

				if (!NamesAll && clips == null && !objects.Any && t.CompareTag("Untagged") && t.gameObject.activeSelf && t.GetComponent<SR.Fade>() == null && CanFold(t, placement))
				{
					++prefab.Folded;
					animated?.Folded.Add(t);
					for (int i = 0; i < t.childCount; ++i) { Add(prefab, t.GetChild(i), parent, placement, placementNow, false, animated); }
					return;
				}

				if (clips != null) { animated = NewAnimatedRoot(t, clips); }
				int index = AddObjects(prefab, t, parent, placement, t.gameObject.activeSelf ? (byte)0 : NodeHidden, objects, animated);
				byte FadeNow() => FadeOf(SR.Fade.AlphaOf(t));
				prefab.Nodes[index].Fade = FadeNow();
				if (animated != null)
				{
					// Shown while it and the groups folded away between it and its parent's node are.
					var folded = animated.Folded;
					bool ShowsNow()
					{
						if (!t.gameObject.activeSelf) return false;
						for (var a = t.parent; a != null && folded.Contains(a); a = a.parent)
						{
							if (!a.gameObject.activeSelf) return false;
						}
						return true;
					}
					animated.Moved.Add((index, t, placementNow, ShowsNow, FadeNow, t.name));
				}
				if (clips != null) { animated.Node = index; }
				for (int i = 0; i < t.childCount; ++i) { Add(prefab, t.GetChild(i), index, Placement.Identity, () => Placement.Identity, false, animated); }
				if (clips != null) { Finish(prefab, animated); }
			}

			// The Animator's subtree of root, whose skins' bones and the Transforms that only place
			// them are its skeleton: those of the skins under no nearer Animator, up to one.
			private static AnimatedRoot NewAnimatedRoot(Transform root, List<AnimationClip> clips)
			{
				var animated = new AnimatedRoot { Root = root, Clips = clips };
				static bool HasAnimator(Transform t) => t.GetComponent<Animator>() != null || t.GetComponent<Animation>() != null;
				foreach (var skin in root.GetComponentsInChildren<SkinnedMeshRenderer>(true))
				{
					if (skin.sharedMesh == null) continue;
					var nearest = skin.transform;
					while (nearest != root && !HasAnimator(nearest)) { nearest = nearest.parent; }
					if (nearest != root) continue;
					animated.SkinRenderers.Add(skin);
					foreach (var bone in skin.bones)
					{
						if (bone == null || bone == root || !bone.IsChildOf(root) || HasAnimator(bone)) continue;
						animated.Skeleton.Add(bone);
						for (var a = bone.parent; a != root && !HasAnimator(a); a = a.parent)
						{
							if (!new Objects(a, false).Any && a.CompareTag("Untagged")) { animated.Skeleton.Add(a); }
						}
					}
				}
				return animated;
			}

			// Adds what the deferred parts of an animated subtree's skeleton hold, each on its bone
			// (AddOnBone). A bone is known once a skin with it has its node, so what is under no bone,
			// which needs none, is added first, then what holds a skin, then the rest: wherever the
			// skins are in the hierarchy.
			private void AddSkeletons(PackPrefab prefab, AnimatedRoot animated)
			{
				var bones = new HashSet<Transform>();
				foreach (var skin in animated.SkinRenderers) { bones.UnionWith(System.Array.FindAll(skin.bones, b => b != null && b != animated.Root)); }
				int Order(Transform t)
				{
					bool onBone = false;
					for (var a = t; a != animated.Root && !onBone; a = a.parent) { onBone = bones.Contains(a); }
					if (!onBone) return 0;
					return animated.SkinRenderers.Exists(s => s.transform.IsChildOf(t)) ? 1 : 2;
				}

				var held = animated.Held;
				while (animated.Deferred.Count > 0 || held.Count > 0)
				{
					// Adding a node may defer more of the skeleton, under it.
					foreach (var s in animated.Deferred) { FindHeld(prefab, animated, s); }
					animated.Deferred.Clear();
					if (held.Count == 0) break;
					int next = 0;
					for (int i = 1; i < held.Count; ++i) { if (Order(held[i].t) < Order(held[next].t)) { next = i; } }
					var (t, objects) = held[next];
					held.RemoveAt(next);
					AddOnBone(prefab, animated, t, objects);
				}
			}

			// Adds to animated.Held t, in its skeleton or under it, if it is to be a node, and else
			// what is under it. A group that changes nothing is folded away, its children each on
			// their own bone; one of the skeleton is never a node unless it holds anything or is tagged.
			private void FindHeld(PackPrefab prefab, AnimatedRoot animated, Transform t)
			{
				if (t.CompareTag("EditorOnly")) return;
				bool inSkeleton = animated.Skeleton.Contains(t);
				var objects = new Objects(t, true);
				if (objects.Any || !t.CompareTag("Untagged") || (!inSkeleton && (NamesAll || !t.gameObject.activeSelf)))
				{
					animated.Held.Add((t, objects));
					return;
				}
				if (!inSkeleton) { ++prefab.Folded; }
				for (int i = 0; i < t.childCount; ++i) { FindHeld(prefab, animated, t.GetChild(i)); }
			}

			// Adds d, under an animated subtree's skeleton, as a node under the node of the first skin
			// with the nearest bone at or above it, on that bone (SR_3D_NODE_ON_BONE), placed in the
			// skin's mesh's space against the mesh at rest, so that it moves with the bone as the
			// skin is posed; or under the subtree's root node if no skin has such a bone. Then its
			// subtree, as Add adds one. It is hidden if it or a GameObject above it, under the root, is
			// inactive, as Unity hides it, and faded by their SR.Fades, but for those above the skin
			// too, whose nodes fade the skin's and so d's.
			private void AddOnBone(PackPrefab prefab, AnimatedRoot animated, Transform d, Objects objects)
			{
				int parent = animated.Node, bone = -1;
				Transform skin = null;
				var root = animated.Root;
				System.Func<Matrix4x4> fromWorld = () => root.worldToLocalMatrix;
				for (var a = d; a != root && bone < 0; a = a.parent)
				{
					if (!animated.Bones.TryGetValue(a, out var found)) continue;
					parent = found.node;
					skin = found.skin;
					bone = found.bone;
					var boneTransform = a;
					var fromRest = found.mesh.BoneFromRest[bone].inverse;
					fromWorld = () => fromRest * boneTransform.worldToLocalMatrix;
				}
				if (bone > 255) { throw new System.InvalidOperationException($"'{d.name}' hangs from bone {bone} of '{prefab.Nodes[parent].User}': a node's bone is under 256."); }
				bool Shows()
				{
					for (var a = d; a != root; a = a.parent) { if (!a.gameObject.activeSelf) return false; }
					return true;
				}
				byte Fade()
				{
					float alpha = 1.0f;
					for (var a = d; a != root; a = a.parent) { if (skin == null || !skin.IsChildOf(a)) { alpha *= SR.Fade.AlphaOf(a); } }
					return FadeOf(alpha);
				}
				var placement = PlacementOf(fromWorld() * d.localToWorldMatrix, d.name);
				int node = AddObjects(prefab, d, parent, placement, Shows() ? (byte)0 : NodeHidden, objects, animated);
				prefab.Nodes[node].Fade = Fade();
				if (bone >= 0)
				{
					prefab.Nodes[node].Flags |= NodeOnBone;
					prefab.Nodes[node].Bone = (byte)bone;
				}
				animated.Moved.Add((node, d, () => PlacementOf(fromWorld() * d.localToWorldMatrix, null), Shows, Fade, d.name));
				for (int i = 0; i < d.childCount; ++i) { Add(prefab, d.GetChild(i), node, Placement.Identity, () => Placement.Identity, false, animated); }
			}

			// sr_3d_node_t::fade of what is left, from 0 to 1.
			private static byte FadeOf(float alpha) => (byte)(255 - Mathf.RoundToInt(alpha * 255.0f));

			// A transform's placement. user names it in a warning if it shears, which no placement
			// holds, or is null for none.
			private static Placement PlacementOf(Matrix4x4 m, string user)
			{
				var placement = new Placement(m.GetColumn(3), m.rotation, m.lossyScale);
				if (user == null) return placement;
				var rebuilt = Matrix4x4.TRS(placement.Position, placement.Rotation, placement.Scale);
				for (int i = 0; i < 16; ++i)
				{
					if (Mathf.Abs(rebuilt[i] - m[i]) > 1e-3f * Mathf.Max(1.0f, Mathf.Abs(m[i])))
					{
						Debug.LogWarning($"'{user}' is sheared against its bone, which a placement can't hold: its shear is left out.");
						break;
					}
				}
				return placement;
			}

			// The subtree's skeleton, deferred until its skins' nodes are made, then its animation:
			// one on its root's node, if its clips move a node or pose a skin, which poses each of
			// its skins (SR_3D_NODE_SKIN_POSED_BY_ANIMATION).
			private void Finish(PackPrefab prefab, AnimatedRoot animated)
			{
				AddSkeletons(prefab, animated);
				var animation = SampleAnimation(prefab, animated);
				if (animation == null && animated.Skins.Count == 0)
				{
					Debug.LogWarning($"'{animated.Root.name}': its clips move nothing that is exported, so it has no animation.");
					return;
				}
				animation ??= new PackAnimation();
				animation.Node = animated.Node;
				animation.ClipNames = animated.Clips.ConvertAll(c => c.name);
				foreach (var skin in animated.Skins)
				{
					prefab.Nodes[skin].Flags |= NodeSkinPosedByAnimation;
					prefab.Nodes[skin].Animation = prefab.Animations.Count;
				}
				prefab.Animations.Add(animation);
				var values = animation.Frames.Count > 0 ? animation.Frames[0].Length : 0;
				Debug.Log($"'{animated.Root.name}': {animated.Clips.Count} clips, {animation.Channels.Count} channels of {values} values, {animation.Frames.Count} key frames, {animated.Skins.Count} skins posed by them.");
			}

			// What a node holds that an Animator's clips change: a material, a light or a camera. Its
			// channels are count of them from first on, and Tolerances how far a blend between key
			// frames may be from each of its values.
			private class AnimatedObject
			{
				public int Node, Submesh;
				public byte FirstChannel;
				public int ChannelsCount;
				public int[] Tolerances;
			}

			// A light, a camera or a particle system, whose Component the clips pose.
			private sealed class AnimatedComponent : AnimatedObject
			{
				public Component Posed;
				public readonly List<AnimationCurve>[] Curves;

				public AnimatedComponent(int clips)
				{
					Curves = new List<AnimationCurve>[clips];
					for (int i = 0; i < clips; ++i) { Curves[i] = new List<AnimationCurve>(); }
				}
			}

			// One submesh's material of a node's mesh.
			private sealed class AnimatedMaterial : AnimatedObject
			{
				public Transform Renderer;
				public Material Source;
				public MeshExporter.SimpleMaterial Simple;
				public Vector2Int Turns;
				// The most and least of its submesh's texture coordinates along u and v.
				public Vector2 Low, High;
			}

			// The clips' curves of materials' properties, by the renderer's Transform and the curve's
			// name after "material.", such as _Color.r.
			private sealed class MaterialCurves
			{
				public readonly List<Dictionary<(Transform, string), AnimationCurve>> Clips = new ();

				public bool Any(Transform renderer, string component) => Clips.Exists(c => c.ContainsKey((renderer, component)));
			}

			// Where each channel's values are among an AnimatedObject's, from ChannelMaterial on: a
			// material's emissive, diffuse, specular, shininess, transparency, texture scale and
			// offset, then a light's colour, a camera's field of view and planes, and particles' rate.
			private static readonly (int first, int count)[] ObjectChannels = { (0, 3), (3, 3), (6, 3), (9, 1), (10, 1), (11, 2), (13, 2), (0, 3), (0, 1), (1, 2), (0, 1) };
			private const int MaterialValueCount = 15, MaterialTexCoordScale = 5, MaterialChannelsCount = 7;

			// The materials that animated's clips change, and the curves that do. Unity gives a
			// curve on a renderer's material property to every slot whose material has the property.
			// Curves on what isn't exported are left out, with a warning.
			private static (List<AnimatedMaterial>, MaterialCurves) AnimatedMaterials(PackPrefab prefab, AnimatedRoot animated)
			{
				var curves = new MaterialCurves();
				var names = new SortedSet<string>(System.StringComparer.Ordinal);
				foreach (var clip in animated.Clips)
				{
					var found = new Dictionary<(Transform, string), AnimationCurve>();
					foreach (var binding in AnimationUtility.GetCurveBindings(clip))
					{
						const string Prefix = "material.";
						if (!binding.propertyName.StartsWith(Prefix, System.StringComparison.Ordinal)) continue;
						if (AnimationUtility.GetAnimatedObject(animated.Root.gameObject, binding) is Renderer renderer)
						{
							var component = binding.propertyName.Substring(Prefix.Length);
							found[(renderer.transform, component)] = AnimationUtility.GetEditorCurve(clip, binding);
							names.Add(component.Split('.')[0]);
						}
					}
					curves.Clips.Add(found);
				}

				var materials = new List<AnimatedMaterial>();
				if (names.Count == 0) return (materials, curves);

				var exported = new HashSet<string>();
				foreach (var (node, t, _, _, _, user) in animated.Moved)
				{
					if (prefab.Nodes[node].Kind != NodeKindMesh || !curves.Clips.Exists(c => c.Keys.Any(k => k.Item1 == t))) continue;
					var mesh = prefab.Meshes[prefab.Nodes[node].Object].Mesh;
					var submeshes = mesh.Submeshes.FindAll(s => s.Material != null);
					var texCoords = mesh.TexCoords;
					for (int index = 0; index < submeshes.Count; ++index)
					{
						var submesh = submeshes[index];
						var m = new AnimatedMaterial { Node = node, Submesh = index, FirstChannel = ChannelMaterial, ChannelsCount = MaterialChannelsCount, Renderer = t, Simple = submesh.Material, Source = (Material)submesh.Material.Source, Turns = submesh.TexCoordTurns };
						exported.UnionWith(new[] { "_EmissionColor", "_SpecColor", "_Shininess", m.Simple.DiffuseColorProperty });
						if (m.Simple.DiffuseMap != null) { exported.Add(m.Simple.TextureProperty + "_ST"); }
						WarnOfMissingComponents(curves, m, user);

						m.Low = m.High = Vector2.zero;
						if (submesh.Triangles.Count > 0) { m.Low = m.High = texCoords[submesh.Triangles[0].Item1.texCoord]; }
						foreach (var (a, b, c) in submesh.Triangles)
						{
							foreach (var v in new[] { a, b, c })
							{
								m.Low = Vector2.Min(m.Low, texCoords[v.texCoord]);
								m.High = Vector2.Max(m.High, texCoords[v.texCoord]);
							}
						}
						m.Tolerances = MaterialTolerances(m.Simple.DiffuseMap, mesh.TexCoordsScale);
						materials.Add(m);
					}
				}
				names.RemoveWhere(n => exported.Contains(n) || n.EndsWith("_TexelSize", System.StringComparison.Ordinal) || n.EndsWith("_HDR", System.StringComparison.Ordinal));
				if (names.Count > 0)
				{
					Debug.LogWarning($"'{animated.Root.name}': its clips animate {string.Join(", ", names)} of materials, which isn't exported.", animated.Root);
				}
				return (materials, curves);
			}

			// The lights, cameras and particle systems that animated's clips change. Their values are read from the posed
			// components, and their curves tell only where they jump. Curves on what isn't exported
			// are left out, with a warning, and so are a SpriteRenderer's but for its sprite's.
			private static List<AnimatedComponent> AnimatedComponents(PackPrefab prefab, AnimatedRoot animated)
			{
				var found = new Dictionary<Component, AnimatedComponent>();
				var dropped = new SortedSet<string>(System.StringComparer.Ordinal);
				void Drop(Component posed, string property) => dropped.Add($"{posed.GetType().Name}.{property.Split('.')[0]} of '{posed.name}'");
				for (int c = 0; c < animated.Clips.Count; ++c)
				{
					foreach (var binding in AnimationUtility.GetObjectReferenceCurveBindings(animated.Clips[c]))
					{
						if (!(AnimationUtility.GetAnimatedObject(animated.Root.gameObject, binding) is Component posed)) continue;
						if (!MeshExporter.IsSprite(binding) || !animated.Sprites.Values.Any(s => s.renderer == posed)) { Drop(posed, binding.propertyName); }
					}
					foreach (var binding in AnimationUtility.GetCurveBindings(animated.Clips[c]))
					{
						if (!(AnimationUtility.GetAnimatedObject(animated.Root.gameObject, binding) is Component posed)) continue;
						// Its material's are AnimatedMaterials' to warn of.
						if (posed is SpriteRenderer && !binding.propertyName.StartsWith("material.", System.StringComparison.Ordinal)) { Drop(posed, binding.propertyName); }
						if (!(posed is Light || posed is Camera || posed is ParticleSystem)) continue;
						int node = posed is Light ? prefab.LightNodes.Find(n => n.light == posed).node : posed is Camera ? prefab.CameraNodes.Find(n => n.camera == posed).node
							: prefab.ParticleNodes.Find(n => n.system == posed).node;
						var property = binding.propertyName;
						bool exported = posed is Light ? property.StartsWith("m_Color.", System.StringComparison.Ordinal) || property == "m_Intensity" || property == "m_Enabled"
							// One that doesn't loop has its rate in its burst.
							: posed is ParticleSystem system ? system.main.loop && (property == "EmissionModule.rateOverTime.scalar" || property == "EmissionModule.enabled")
							: property == "field of view" || property == "orthographic size" || property == "near clip plane" || property == "far clip plane";
						// A node 0 is none: what the clip animates isn't exported.
						if (!exported || node == 0 || !animated.Moved.Exists(m => m.t == posed.transform))
						{
							Drop(posed, property);
							continue;
						}
						if (!found.TryGetValue(posed, out var o))
						{
							o = new AnimatedComponent(animated.Clips.Count) { Node = node, FirstChannel = posed is Light ? ChannelLightColor : posed is Camera ? ChannelCameraFovy : ChannelParticlesRate, ChannelsCount = posed is Camera ? 2 : 1, Posed = posed };
							o.Tolerances = ComponentTolerances(posed);
							found.Add(posed, o);
						}
						o.Curves[c].Add(AnimationUtility.GetEditorCurve(animated.Clips[c], binding));
					}
				}
				if (dropped.Count > 0)
				{
					Debug.LogWarning($"'{animated.Root.name}': its clips animate {string.Join(", ", dropped)}, which isn't exported.", animated.Root);
				}
				return found.Values.OrderBy(o => o.Node).ToList();
			}

			// How far a blend may be from each of a light's, a camera's or particles' values: 2 of 255
			// for a colour, 1/500 of the field of view and 1/100 of each plane as they are at rest, and
			// 1/10 of a particle a second.
			private static int[] ComponentTolerances(Component posed)
			{
				if (posed is Light) return new[] { 2 * 4096 / 255, 2 * 4096 / 255, 2 * 4096 / 255 };
				if (posed is ParticleSystem) return new[] { 4096 / 10, 0, 0 };
				var rest = ComponentValues(posed);
				return new[] { Mathf.Max(1, rest[0] / 500), Mathf.Max(1, rest[1] / 100), Mathf.Max(1, rest[2] / 100) };
			}

			// A light's, a camera's or a particle system's values as it is posed now, in fixed point.
			private static int[] ComponentValues(Component posed)
			{
				var values = posed is Light light ? LightColor(light) : posed is Camera camera ? CameraValues(camera) : new Vector3(ParticlesRate((ParticleSystem)posed, null), 0.0f, 0.0f);
				var user = $"'{posed.name}' in a clip";
				return new[] { CheckedFixed(values.x, user), CheckedFixed(values.y, user), CheckedFixed(values.z, user) };
			}

			// How far a blend may be from each of a material's values: 2 of 255 for a colour or a
			// transparency, half of 1 for the shininess, and half a texel for the texture.
			private static int[] MaterialTolerances(MeshExporter.SimpleTexture map, int texCoordsScale)
			{
				var tolerances = new int[MaterialValueCount];
				for (int i = 0; i < tolerances.Length; ++i) { tolerances[i] = 2 * 4096 / 255; }
				tolerances[9] = 2048;
				for (int i = 0; i < 2; ++i)
				{
					var texel = map != null ? 2048 / (i == 0 ? map.Width : map.Height) : 0;
					tolerances[11 + i] = Mathf.Max(1, texel / texCoordsScale);
					tolerances[13 + i] = Mathf.Max(1, texel);
				}
				return tolerances;
			}

			// Warns of a colour or texture move that the clips have curves of some components of only:
			// Unity then takes the others as 0, not as the material's, and so does the export.
			private static void WarnOfMissingComponents(MaterialCurves curves, AnimatedMaterial m, string user)
			{
				foreach (var (property, components) in new[] { ("_EmissionColor", "rgb"), ("_SpecColor", "rgb"), (m.Simple.DiffuseColorProperty, m.Simple.AlphaFades ? "rgba" : "rgb"),
					(m.Simple.DiffuseMap != null ? m.Simple.TextureProperty + "_ST" : null, "xyzw") })
				{
					if (property == null) continue;
					var missing = components.Where(c => !curves.Any(m.Renderer, $"{property}.{c}")).ToArray();
					if (missing.Length == 0 || missing.Length == components.Length) continue;
					Debug.LogWarning($"'{user}': its clips animate {property} without its {string.Join(", ", missing)}, which Unity takes as 0, not as material '{m.Source.name}' has it: add a curve of each.", m.Source);
				}
			}

			// A material's values at a time in a clip, or at rest if clip is -1, in fixed point.
			private static int[] MaterialValues(AnimatedMaterial m, MaterialCurves curves, int clip, float time)
			{
				// A property's components: own, unless a clip has a curve of any. Then a component is
				// this clip's curve's, own if only other clips have one, and 0 if none does.
				Vector4 Value(string property, Vector4 own, string components)
				{
					if (clip < 0) return own;
					var names = components.Select(c => $"{property}.{c}").ToArray();
					if (!System.Array.Exists(names, n => curves.Any(m.Renderer, n))) return own;
					var value = own;
					for (int i = 0; i < 4; ++i)
					{
						if (curves.Clips[clip].TryGetValue((m.Renderer, names[i]), out var curve)) { value[i] = curve.Evaluate(time); }
						else if (!curves.Any(m.Renderer, names[i])) { value[i] = 0.0f; }
					}
					return value;
				}

				var simple = m.Simple;
				var user = $"Material '{simple.Name}' in a clip";
				var values = new int[MaterialValueCount];
				void Put(int first, Vector4 v) { for (int i = 0; i < 3; ++i) { values[first + i] = CheckedFixed(v[i], user); } }

				// Unity's shaders leave out the emission of a material without the keyword, animated or not.
				Put(0, m.Source.HasProperty("_EmissionColor") && m.Source.IsKeywordEnabled("_EMISSION") ? Value("_EmissionColor", simple.Emissive, "rgba") : (Vector4)simple.Emissive);
				var diffuse = new Vector4(simple.Diffuse.x, simple.Diffuse.y, simple.Diffuse.z, simple.Alpha);
				if (simple.DiffuseColorProperty != null) { diffuse = Value(simple.DiffuseColorProperty, diffuse, "rgba"); }
				Put(3, diffuse);
				Put(6, m.Source.HasProperty("_SpecColor") ? Value("_SpecColor", simple.Specular, "rgba") : (Vector4)simple.Specular);
				var shininess = simple.Shininess;
				if (clip >= 0 && m.Source.HasProperty("_Shininess") && curves.Clips[clip].TryGetValue((m.Renderer, "_Shininess"), out var shine)) { shininess = shine.Evaluate(time) * 128.0f; }
				values[9] = CheckedFixed(shininess, user);
				values[10] = CheckedFixed(MeshExporter.TransparencyOf(simple, diffuse.w), user);
				var move = new Vector4(simple.Tiling.x, simple.Tiling.y, simple.Offset.x, simple.Offset.y);
				if (simple.DiffuseMap != null) { move = Value(simple.TextureProperty + "_ST", move, "xyzw"); }
				for (int i = 0; i < 2; ++i)
				{
					var (scale, offset) = MovedTexCoord(move[i], move[2 + i], i == 1, m.Turns[i]);
					values[11 + i] = scale;
					values[13 + i] = offset;
				}
				return values;
			}

			// A tiling and offset along an axis as TexCoordMove has them, for texture coordinates that
			// turns whole turns were taken off: the offset puts them back, scaled.
			private static (int scale, int offset) MovedTexCoord(float tiling, float offset, bool topDown, int turns)
			{
				var (scale, moved, _) = MeshExporter.TexCoordMove(tiling, offset, topDown);
				return (scale, moved + turns * scale);
			}

			// Where a clip's materials, lights and cameras jump, by curves, and its sprites change, by
			// spriteKeys, in steps of sr_fixed_t from its start, each to be sampled: the step before a
			// stepped key and the key's, and both of two keys closer than the clip's samples, which
			// would miss the change between them. All are after the first key frame, and before last, the
			// clip's last.
			private static SortedSet<int> ObjectJumps(IEnumerable<AnimationCurve> curves, IEnumerable<ObjectReferenceKeyframe[]> spriteKeys, int last)
			{
				var jumps = new SortedSet<int>();
				void Jump(float time)
				{
					int step = Mathf.CeilToInt(time * 4096.0f);
					jumps.Add(step - 1);
					jumps.Add(step);
				}
				foreach (var keys in spriteKeys)
				{
					for (int k = 1; k < keys.Length; ++k) { if (keys[k].value != keys[k - 1].value) { Jump(keys[k].time); } }
				}
				foreach (var curve in curves)
				{
					var keys = curve.keys;
					for (int k = 1; k < keys.Length; ++k)
					{
						if (keys[k].value == keys[k - 1].value) continue;
						if (float.IsInfinity(keys[k - 1].outTangent) || float.IsInfinity(keys[k].inTangent))
						{
							Jump(keys[k].time);
						}
						else if (keys[k].time - keys[k - 1].time < 1.0f / MeshExporter.SampleRate)
						{
							jumps.Add(Mathf.RoundToInt(keys[k - 1].time * 4096.0f));
							jumps.Add(Mathf.RoundToInt(keys[k].time * 4096.0f));
						}
					}
				}
				jumps.RemoveWhere(j => j <= 0 || j >= last);
				return jumps;
			}

			// Whether a channel's values, sampled at times in seconds, change only where they jump:
			// between samples under a millisecond apart, as ObjectJumps places them, a step or two
			// of sr_fixed_t.
			private static bool OnlyJumps(List<float> times, List<int[]> values)
			{
				for (int i = 1; i < values.Count; ++i)
				{
					if (times[i] - times[i - 1] >= 0.001f && !values[i].SequenceEqual(values[i - 1])) return false;
				}
				return true;
			}

			// Sets the materials' textures to repeat where the clips' poses take them past their
			// edges, as SetTiling does for a material at rest.
			private static void RepeatAnimatedTextures(List<AnimatedMaterial> materials, IEnumerable<int> moved, List<Pose> poses)
			{
				// Objects are the materials first.
				foreach (int index in moved)
				{
					var m = materials[index];
					var map = m.Simple.DiffuseMap;
					for (int i = 0; i < 2; ++i)
					{
						float low = 0.0f, high = 1.0f;
						foreach (var pose in poses)
						{
							float scale = pose.Objects[index][11 + i] / 4096.0f, offset = pose.Objects[index][13 + i] / 4096.0f;
							float from = m.Low[i] * scale + offset, to = m.High[i] * scale + offset;
							low = Mathf.Min(low, Mathf.Min(from, to));
							high = Mathf.Max(high, Mathf.Max(from, to));
						}
						var size = i == 0 ? map.Width : map.Height;
						var user = $"Material '{m.Source.name}': a clip that moves texture '{map.Name}' along {"uv"[i]} takes it past its edges";
						if (Mathf.Max(-low, high) * size >= MeshExporter.MaxTexels)
						{
							throw new System.InvalidOperationException($"{user}, further than the {MeshExporter.MaxTexels} texels sr_3d reaches.");
						}
						// Within a step or two of the edges is rounding.
						if (!m.Simple.Repeats[i] && (low < -2.0f / 4096.0f || high > 1.0f + 2.0f / 4096.0f))
						{
							m.Simple.Repeats[i] = MeshExporter.RepeatsPastEdges(user, m.Simple.Wrap[i], size, m.Source);
						}
					}
				}
			}

			// The nodes' sampled pose: their placements, whether they show, their fades and their sprites'
			// frames, and the values of the animated materials, then lights and cameras.
			private sealed class Pose
			{
				public int[][] Objects;
				public Placement[] Places;
				public bool[] Shows;
				public byte[] Fades;
				public int[] Frames;
			}

			// The channels of what animated's clips move, each clip sampled at the skins' rate on its
			// root, with the key frames a blend of their neighbours doesn't reproduce: always the
			// first, and the last unless the clip loops, as it is set to. A property is a channel if a
			// clip changes it from its value at rest. Materials come from the clips' curves, sampled
			// where they jump as well, and one that a looping clip ends elsewhere than it starts, as
			// a scroll does, has a last key frame just before the loop. Lights and cameras are sampled
			// so too, but as they are posed. A channel of any of these that only jumps, in every clip,
			// is stepped, and needs a key frame at each jump alone. A sprite's frame is sampled where its keys
			// change it, and the library holds it between key frames. Null if the clips move nothing.
			private static PackAnimation SampleAnimation(PackPrefab prefab, AnimatedRoot animated)
			{
				var moved = animated.Moved;
				var (materials, curves) = AnimatedMaterials(prefab, animated);
				var components = AnimatedComponents(prefab, animated);
				var objects = materials.Concat<AnimatedObject>(components).ToList();
				Pose Sample(int clip, float materialTime)
				{
					var values = materials.Select(m => MaterialValues(m, curves, clip, materialTime)).Concat(components.Select(o => ComponentValues(o.Posed)));
					var pose = new Pose { Objects = values.ToArray(), Places = new Placement[moved.Count], Shows = new bool[moved.Count], Fades = new byte[moved.Count], Frames = new int[moved.Count] };
					for (int i = 0; i < moved.Count; ++i)
					{
						pose.Places[i] = moved[i].place();
						pose.Shows[i] = moved[i].shows();
						pose.Fades[i] = moved[i].fade();
						// A GameObject has one renderer, so that its own node holds its sprite.
						if (animated.Sprites.TryGetValue(moved[i].node, out var shown)) { pose.Frames[i] = FrameOf(shown.sprites, shown.renderer); }
					}
					return pose;
				}

				var rest = Sample(-1, 0.0f);
				var clips = new List<(List<Pose> poses, List<float> times, bool even)>();
				bool wasSampling = AnimationMode.InAnimationMode();
				if (!wasSampling) { AnimationMode.StartAnimationMode(); }
				try
				{
					for (int c = 0; c < animated.Clips.Count; ++c)
					{
						var clip = animated.Clips[c];
						var length = clip.length;
						int intervals = length > 0.0f ? Mathf.Max(1, Mathf.RoundToInt(length * MeshExporter.SampleRate)) : 0;
						// A looping clip's last key frame, a step before the end, is after its jumps.
						int end = (int)FixedFromFloat(length) - (clip.isLooping ? 1 : 0);
						var jumps = ObjectJumps(curves.Clips[c].Where(p => materials.Exists(m => m.Renderer == p.Key.Item1)).Select(p => p.Value).Concat(components.SelectMany(o => o.Curves[c])),
							animated.Sprites.Values.Select(s => MeshExporter.SpriteKeys(animated.Root.gameObject, clip, s.renderer)), end);
						var times = new List<float>();
						for (int i = 0; i <= intervals; ++i)
						{
							var time = intervals > 0 ? length * i / intervals : 0.0f;
							int step = (int)FixedFromFloat(time);
							// Jumps take the place of the samples beside them.
							if (i == 0 || i == intervals || !jumps.Overlaps(new[] { step - 1, step, step + 1 })) { times.Add(time); }
						}
						foreach (var jump in jumps) { times.Add(jump / 4096.0f); }
						times.Sort();
						var poses = new List<Pose>();
						for (int i = 0; i < times.Count; ++i)
						{
							// What nodes hold ends, in a looping clip, as it is just before it starts again.
							var objectTime = i > 0 && i == times.Count - 1 && clip.isLooping ? end / 4096.0f : times[i];
							AnimationMode.BeginSampling();
							AnimationMode.SampleAnimationClip(animated.Root.gameObject, clip, components.Count > 0 ? objectTime : times[i]);
							AnimationMode.EndSampling();
							poses.Add(Sample(c, objectTime));
						}
						clips.Add((poses, times, jumps.Count == 0));
					}
				}
				finally
				{
					if (!wasSampling) { AnimationMode.StopAnimationMode(); }
				}

				// A blend comes within the skins' tolerance of the subtree's size, at that distance
				// from each node; and a node has a channel of what moves it further from its rest.
				var bounds = new Bounds(animated.Root.position, Vector3.zero);
				foreach (var renderer in animated.Root.GetComponentsInChildren<Renderer>(true)) { bounds.Encapsulate(renderer.bounds); }
				var size = Mathf.Max(bounds.size.x, bounds.size.y, bounds.size.z);
				if (size <= 0.0f) { size = 1.0f; }
				var tolerance = MeshExporter.PositionTolerance * size;

				// The channels, in the nodes' order. A placement decomposed from a matrix, as a node's
				// on a bone is, is never quite its rest, which counts only beyond the tolerance.
				var channels = new List<(int index, byte property)>();
				for (int i = 0; i < moved.Count; ++i)
				{
					var at = rest.Places[i];
					bool translated = false, turned = false, scaled = false, shown = false, faded = false, flipped = false;
					foreach (var (poses, _, _) in clips)
					{
						foreach (var pose in poses)
						{
							var p = pose.Places[i];
							translated |= (p.Position - at.Position).magnitude > tolerance;
							turned |= Quaternion.Angle(p.Rotation.normalized, at.Rotation.normalized) * Mathf.Deg2Rad * size > tolerance;
							scaled |= (p.Scale - at.Scale).magnitude * size > tolerance;
							shown |= pose.Shows[i] != rest.Shows[i];
							faded |= pose.Fades[i] != rest.Fades[i];
							flipped |= pose.Frames[i] != rest.Frames[i];
						}
					}
					if (translated) { channels.Add((i, ChannelTranslation)); }
					if (turned) { channels.Add((i, ChannelRotation)); }
					if (scaled) { channels.Add((i, ChannelScale)); }
					if (shown) { channels.Add((i, ChannelVisible)); }
					if (faded) { channels.Add((i, ChannelFade)); }
					if (flipped) { channels.Add((i, ChannelFrame)); }
				}
				// Then those of what nodes hold, whose index is in objects.
				bool Same(int index, byte property, Pose a, Pose b, float weight, Pose middle)
				{
					var (first, count) = ObjectChannels[property - ChannelMaterial];
					for (int v = first; v < first + count; ++v)
					{
						double from = a.Objects[index][v], to = b.Objects[index][v];
						if (System.Math.Abs(from + (to - from) * weight - middle.Objects[index][v]) > objects[index].Tolerances[v]) return false;
					}
					return true;
				}
				for (int i = 0; i < objects.Count; ++i)
				{
					for (int p = 0; p < objects[i].ChannelsCount; ++p)
					{
						var property = (byte)(objects[i].FirstChannel + p);
						if (clips.Exists(c => c.poses.Exists(pose => !Same(i, property, rest, rest, 0.0f, pose)))) { channels.Add((i, property)); }
					}
				}
				if (channels.Count == 0) return null;
				// What particles have room for goes by the most that their rate reaches.
				foreach (var (i, _) in channels.FindAll(c => c.property == ChannelParticlesRate))
				{
					prefab.Particles[prefab.Nodes[objects[i].Node].Object].MostRate = clips.Max(c => c.poses.Max(pose => pose.Objects[i][0])) / 4096.0f;
				}
				RepeatAnimatedTextures(materials, channels.Where(c => c.property >= ChannelMaterial + MaterialTexCoordScale && c.property < ChannelMaterial + MaterialChannelsCount).Select(c => c.index).Distinct(), clips.SelectMany(c => c.poses).ToList());

				// The channels that only jump. One that changes from clip to clip alone, as a pose does,
				// isn't: it is blended as one clip blends into another.
				var stepped = new HashSet<(int, byte)>();
				foreach (var (i, property) in channels)
				{
					if (property < ChannelMaterial) continue;
					var (first, count) = ObjectChannels[property - ChannelMaterial];
					var runs = clips.ConvertAll(c => (c.times, values: c.poses.ConvertAll(pose => pose.Objects[i].Skip(first).Take(count).ToArray())));
					if (runs.TrueForAll(r => OnlyJumps(r.times, r.values)) && runs.Exists(r => r.values.Exists(v => !v.SequenceEqual(r.values[0])))) { stepped.Add((i, property)); }
				}

				bool Reproduces(Pose a, Pose b, float weight, Pose middle)
				{
					foreach (var (i, property) in channels)
					{
						if (property >= ChannelMaterial)
						{
							// Stepped, it is held until the next key frame.
							if (!Same(i, property, a, b, stepped.Contains((i, property)) ? 0.0f : weight, middle)) return false;
							continue;
						}
						Placement pa = a.Places[i], pb = b.Places[i], pm = middle.Places[i];
						switch (property)
						{
						case ChannelTranslation:
							if ((Vector3.LerpUnclamped(pa.Position, pb.Position, weight) - pm.Position).magnitude > tolerance) return false;
							break;
						case ChannelRotation:
							// As the library blends: the short way round, brought back to unit length.
							Quaternion qa = pa.Rotation.normalized, qb = pb.Rotation.normalized;
							if (Quaternion.Dot(qa, qb) < 0.0f) { qb = new Quaternion(-qb.x, -qb.y, -qb.z, -qb.w); }
							var q = new Quaternion(Mathf.LerpUnclamped(qa.x, qb.x, weight), Mathf.LerpUnclamped(qa.y, qb.y, weight),
								Mathf.LerpUnclamped(qa.z, qb.z, weight), Mathf.LerpUnclamped(qa.w, qb.w, weight)).normalized;
							if (Quaternion.Angle(q, pm.Rotation.normalized) * Mathf.Deg2Rad * size > tolerance) return false;
							break;
						case ChannelScale:
							if ((Vector3.LerpUnclamped(pa.Scale, pb.Scale, weight) - pm.Scale).magnitude * size > tolerance) return false;
							break;
						case ChannelFade:
							if (Mathf.Abs(Mathf.LerpUnclamped(a.Fades[i], b.Fades[i], weight) - middle.Fades[i]) > FadeTolerance) return false;
							break;
						// These are held until the next key frame.
						case ChannelFrame:
							if (middle.Frames[i] != a.Frames[i]) return false;
							break;
						default:
							if (middle.Shows[i] != a.Shows[i]) return false;
							break;
						}
					}
					return true;
				}

				var animation = new PackAnimation();
				foreach (var (i, property) in channels)
				{
					var flag = stepped.Contains((i, property)) ? ChannelStepped : (byte)0;
					animation.Channels.Add(property >= ChannelMaterial ? (objects[i].Node, (byte)(property | flag), (byte)objects[i].Submesh) : (moved[i].node, property, (byte)0));
				}
				// Each rotation the same way round as the one before it, so that a blend takes the
				// short way.
				var before = new int[channels.Count][];
				for (int c = 0; c < animated.Clips.Count; ++c)
				{
					var clip = animated.Clips[c];
					var (poses, times, even) = clips[c];
					int last = poses.Count - 1;
					bool loops = last > 0 && clip.isLooping;
					// Whether what a node holds jumps as the clip loops, and so needs its last key frame,
					// which a stepped channel, held until the loop, doesn't.
					bool jumps = false;
					if (loops)
					{
						var end = poses[last];
						jumps = channels.Exists(n => n.property >= ChannelMaterial && !stepped.Contains(n) && !Same(n.index, n.property, poses[0], poses[0], 0.0f, end));
						poses[last] = jumps ? new Pose { Places = poses[0].Places, Shows = poses[0].Shows, Fades = poses[0].Fades, Frames = poses[0].Frames, Objects = end.Objects } : poses[0];
						if (jumps) { times[last] = (FixedFromFloat(clip.length) - 1) / 4096.0f; }
					}
					var kept = new List<int> { 0 };
					for (int from = 0; from < last;)
					{
						int to = from + 1;
						while (to < last)
						{
							bool spans = true;
							for (int j = from + 1; j <= to && spans; ++j)
							{
								spans = Reproduces(poses[from], poses[to + 1], (times[j] - times[from]) / (times[to + 1] - times[from]), poses[j]);
							}
							if (!spans) break;
							++to;
						}
						kept.Add(to);
						from = to;
					}
					if (loops && !jumps) { kept.RemoveAt(kept.Count - 1); }

					int sampled = loops && !jumps ? last : last + 1;
					var simpleClip = new MeshExporter.SimpleClip
					{
						Name = clip.name,
						FirstFrame = animation.Frames.Count,
						Duration = clip.length,
						Loops = loops,
						EvenlySpaced = even && !jumps && kept.Count == sampled,
						FramesPerSecond = last > 0 ? last / clip.length : MeshExporter.SampleRate,
						SampledCount = sampled
					};
					foreach (var k in kept)
					{
						var frame = new List<int>();
						for (int n = 0; n < channels.Count; ++n)
						{
							var (i, property) = channels[n];
							if (property >= ChannelMaterial)
							{
								var (first, count) = ObjectChannels[property - ChannelMaterial];
								frame.AddRange(poses[k].Objects[i].Skip(first).Take(count));
								continue;
							}
							var v = PlacementValues(poses[k].Places[i], null);
							switch (property)
							{
							case ChannelTranslation: frame.AddRange(new[] { v[0], v[1], v[2] }); break;
							case ChannelRotation:
								var q = new[] { v[3], v[4], v[5], v[6] };
								if (before[n] != null && (long)q[0] * before[n][0] + (long)q[1] * before[n][1] + (long)q[2] * before[n][2] + (long)q[3] * before[n][3] < 0)
								{
									for (int x = 0; x < 4; ++x) { q[x] = -q[x]; }
								}
								before[n] = q;
								frame.AddRange(q);
								break;
							case ChannelScale: frame.AddRange(new[] { v[7], v[8], v[9] }); break;
							case ChannelFade: frame.Add(poses[k].Fades[i]); break;
							case ChannelFrame: frame.Add(poses[k].Frames[i]); break;
							default: frame.Add(poses[k].Shows[i] ? 1 : 0); break;
							}
						}
						animation.Frames.Add(frame.ToArray());
						simpleClip.FrameTimes.Add(times[k]);
					}
					animation.Clips.Add(simpleClip);
					Debug.Log($"'{animated.Root.name}', clip '{clip.name}': {clip.length:0.###} s, {kept.Count} of {simpleClip.SampledCount} frames kept{(loops ? ", looping" : "")}.");
				}
				if (animation.Frames.Count > ushort.MaxValue || animation.Frames[0].Length > ushort.MaxValue || channels.Count > ushort.MaxValue)
				{
					throw new System.InvalidOperationException($"'{animated.Root.name}': an animation holds at most {ushort.MaxValue} key frames, values and channels.");
				}
				return animation;
			}

			// Whether a group placed so can be folded into its children: whether placement scales
			// uniformly, or none of them turns.
			private static bool CanFold(Transform t, Placement placement)
			{
				if (placement.ScalesUniformly) return true;
				for (int i = 0; i < t.childCount; ++i)
				{
					var child = t.GetChild(i);
					if (!child.CompareTag("EditorOnly") && Mathf.Abs(Quaternion.Dot(child.localRotation, Quaternion.identity)) < 1.0f - 1e-6f) return false;
				}
				return true;
			}

			// What a GameObject holds that becomes nodes: its MeshFilter's or SkinnedMeshRenderer's
			// mesh, its SpriteRenderer's sprite, its Camera, its Light and its ParticleSystem. A
			// disabled renderer or light, which Unity doesn't draw or light with, is left out, and so are
			// a light sr_3d has none of and particles that aren't sprites, with a warning if warn.
			private readonly struct Objects
			{
				public readonly bool Mesh, Skinned;
				public readonly SpriteRenderer Sprite;
				public readonly Camera Camera;
				public readonly Light Light;
				public readonly ParticleSystem Particles;

				public Objects(Transform t, bool warn)
				{
					var meshFilter = t.GetComponent<MeshFilter>();
					var meshRenderer = t.GetComponent<MeshRenderer>();
					var skin = t.GetComponent<SkinnedMeshRenderer>();
					Skinned = skin != null && skin.sharedMesh != null && skin.enabled;
					Mesh = Skinned || (meshFilter != null && meshFilter.sharedMesh != null && meshRenderer != null && meshRenderer.enabled);
					var spriteRenderer = t.GetComponent<SpriteRenderer>();
					// One may have no sprite until a clip gives it one.
					Sprite = spriteRenderer != null && spriteRenderer.enabled && (spriteRenderer.sprite != null || MeshExporter.SpritesShown(spriteRenderer).Exists(s => s != null)) ? spriteRenderer : null;
					Camera = t.GetComponent<Camera>();
					Light = ExportedLight(t.GetComponent<Light>(), warn);
					Particles = ExportedParticles(t.GetComponent<ParticleSystem>(), warn);
				}

				public bool Any => Mesh || Sprite != null || Camera != null || Light != null || Particles != null;
			}

			// Adds t's node under parent, and a node under it for each of its objects after the first.
			// A skin under an Animator is posed by its clips, and its bones are animated's.
			private int AddObjects(PackPrefab prefab, Transform t, int parent, Placement placement, byte flags, Objects objects, AnimatedRoot animated)
			{
				var scope = 1u << t.gameObject.layer;
				int index = AddNode(prefab, t.name, parent, placement, scope, t.CompareTag("Untagged") ? null : t.name, flags);
				if (NamesAll && t.CompareTag("Untagged")) { UntaggedNames[t.name] = prefab.Nodes[index].Id = AssetHash(t.name); }
				var held = new List<(byte kind, int index)>();
				if (objects.Mesh) { held.Add((NodeKindMesh, MeshObject(prefab, t, objects.Skinned, objects.Skinned ? animated : null))); }
				var sprites = objects.Sprite != null ? MeshExporter.SpritesShown(objects.Sprite) : null;
				if (sprites != null) { held.Add((NodeKindSprite, SpriteObject(prefab, objects.Sprite, sprites))); }
				if (objects.Camera != null) { held.Add((NodeKindCamera, CameraObject(prefab, objects.Camera))); }
				if (objects.Light != null) { held.Add((NodeKindLight, LightObject(prefab, objects.Light))); }
				if (objects.Particles != null && ParticlesObject(prefab, objects.Particles) is var particles && particles >= 0) { held.Add((NodeKindParticles, particles)); }
				for (int i = 0; i < held.Count; ++i)
				{
					int node = i == 0 ? index : AddNode(prefab, t.name, index, Placement.Identity, scope, null, 0);
					prefab.Nodes[node].Kind = held[i].kind;
					prefab.Nodes[node].Object = held[i].index;
					if (held[i].kind == NodeKindSprite)
					{
						prefab.Nodes[node].Frame = FrameOf(sprites, objects.Sprite);
						animated?.Sprites.Add(node, (objects.Sprite, sprites));
					}
					if (held[i].kind == NodeKindCamera) { prefab.CameraNodes.Add((node, objects.Camera)); }
					if (held[i].kind == NodeKindLight) { prefab.LightNodes.Add((node, objects.Light)); }
					if (held[i].kind == NodeKindParticles) { prefab.ParticleNodes.Add((node, objects.Particles)); }
				}
				if (objects.Skinned && animated != null && prefab.Meshes[held[0].index] is var pm && pm.Mesh.Skinned)
				{
					animated.Skins.Add(index);
					var bones = BonesOf(pm, t);
					for (int b = 0; b < bones.Length; ++b)
					{
						if (!animated.Bones.ContainsKey(bones[b])) { animated.Bones.Add(bones[b], (index, t, pm.Mesh, b)); }
					}
				}
				return index;
			}

			private int AddNode(PackPrefab prefab, string user, int parent, Placement placement, uint scope, string name, byte flags)
			{
				if (prefab.Nodes.Count == ushort.MaxValue) { throw new System.InvalidOperationException($"'{user}': a prefab holds at most {ushort.MaxValue} nodes."); }
				uint id = 0;
				if (name != null)
				{
					id = AssetHash(name);
					NodeNames[name] = id;
				}
				prefab.Nodes.Add(new PackNode { User = user, Placement = placement, Id = id, Scope = scope, Parent = parent, Flags = flags });
				return prefab.Nodes.Count - 1;
			}

			// The Transforms of pm's bones in t's instance of it, which may not be the one it was made from.
			private static Transform[] BonesOf(PackMesh pm, Transform t)
			{
				var bones = t.GetComponent<SkinnedMeshRenderer>().bones;
				return System.Array.ConvertAll(pm.BoneSources, b => b < 0 ? t : bones[b]);
			}

			// What tells an object from every other while Unity runs, for keys. None is 0.
			private static string IdOf(UnityEngine.Object o)
			{
				if (o == null) return "0";
#if UNITY_6000_4_OR_NEWER
				return o.GetEntityId().ToString();
#else
				return o.GetInstanceID().ToString();
#endif
			}

			// What a skin's mesh in the pack is made from, so that instances alike in it share one, as a
			// prefab and its instances in a scene are: its mesh, materials, blend shapes' weights and
			// clips, and how it and its bones are placed at rest under the Animator, or under
			// their nearest common ancestor without one. The placements are compared exactly: an instance
			// posed otherwise has a mesh of its own.
			private static string SkinKey(Transform t, AnimatedRoot animated)
			{
				var skin = t.GetComponent<SkinnedMeshRenderer>();
				var bones = skin.bones;
				var root = animated != null ? animated.Root : t;
				if (animated == null)
				{
					while (root != null && !System.Array.TrueForAll(bones, b => b == null || b.IsChildOf(root))) { root = root.parent; }
				}
				if (root == null || !System.Array.TrueForAll(bones, b => b != null && b.IsChildOf(root))) return $"node {IdOf(t)}";

				var key = new StringBuilder($"skin {IdOf(skin.sharedMesh)}");
				foreach (var m in skin.sharedMaterials) { key.Append($",{IdOf(m)}"); }
				key.Append(":");
				for (int i = 0; i < skin.sharedMesh.blendShapeCount; ++i) { key.Append($"{Exact(skin.GetBlendShapeWeight(i))},"); }
				if (animated != null)
				{
					foreach (var clip in animated.Clips) { key.Append($":clip {IdOf(clip)}"); }
					var animator = root.GetComponent<Animator>();
					if (animator != null && animator.avatar != null) { key.Append($":avatar {IdOf(animator.avatar)}"); }
				}
				// Each Transform's name, which clips find it by, and placement, and its parent's number.
				var numbers = new Dictionary<Transform, int> { { root, 0 } };
				int Number(Transform a)
				{
					if (numbers.TryGetValue(a, out var number)) return number;
					int parent = Number(a.parent);
					var (p, q, s) = (a.localPosition, a.localRotation, a.localScale);
					key.Append($":{parent} {a.name.Length} {a.name}");
					foreach (var v in new[] { p.x, p.y, p.z, q.x, q.y, q.z, q.w, s.x, s.y, s.z }) { key.Append($" {Exact(v)}"); }
					numbers.Add(a, numbers.Count);
					return numbers.Count - 1;
				}
				var numbered = new List<int> { Number(t) };
				foreach (var bone in bones) { numbered.Add(Number(bone)); }
				return key.Append($":{string.Join(",", numbered)}").ToString();
			}

			// A float's bits, 0 and -0 alike.
			private static int Exact(float value) => value == 0.0f ? 0 : System.BitConverter.ToInt32(System.BitConverter.GetBytes(value), 0);

			// The index in the prefab's meshes of t's mesh, in t's own space: a skin with key frames
			// of animated's clips, if it is under an Animator, and else as it is posed.
			private int MeshObject(PackPrefab prefab, Transform t, bool skinned, AnimatedRoot animated)
			{
				string key, name;
				if (skinned)
				{
					// Posed as its skin is now, or by its Animator's clips.
					key = SkinKey(t, animated);
					name = t.name;
				}
				else
				{
					var mesh = t.GetComponent<MeshFilter>().sharedMesh;
					var materials = t.GetComponent<MeshRenderer>().sharedMaterials;
					key = $"mesh {IdOf(mesh)}:{string.Join(",", System.Array.ConvertAll(materials, IdOf))}";
					name = mesh.name;
				}
				if (!meshesByKey.TryGetValue(key, out var pm))
				{
					MeshStarted?.Invoke(name);
					var simple = MeshExporter.CreateSimpleMesh(t, animated?.Root.gameObject, animated != null ? animated.Clips : new List<AnimationClip>());
					pm = new PackMesh { Name = UniqueMeshName(name), Mesh = simple, Order = OrderVertices(simple) };
					if (skinned)
					{
						var bones = t.GetComponent<SkinnedMeshRenderer>().bones;
						pm.BoneSources = simple.BoneTransforms.ConvertAll(b => System.Array.IndexOf(bones, b)).ToArray();
					}
					meshesByKey.Add(key, pm);
					Meshes.Add(pm);
				}
				return IndexIn(prefab.Meshes, pm);
			}

			// A mesh's name in the pack (MeshFileName), _2 and on after one already there.
			private string UniqueMeshName(string meshName)
			{
				var name = MeshFileName(meshName);
				var unique = name;
				for (int n = 2; Meshes.Exists(m => m.Name == unique); ++n) { unique = $"{name}_{n}"; }
				return unique;
			}

			private static int IndexIn<T>(List<T> list, T item) where T : class
			{
				int index = list.IndexOf(item);
				if (index >= 0) return index;
				list.Add(item);
				return list.Count - 1;
			}

			// Which of sprites, those that renderer shows, it shows as it is now: its frame of their sheet.
			private static int FrameOf(List<Sprite> sprites, SpriteRenderer renderer)
			{
				var sprite = renderer.sprite;
				return sprites.FindIndex(s => s == sprite);
			}

			// The index in the prefab's sprites of the sheet of sprites, those that renderer shows
			// (MeshExporter.SpritesShown): a frame each. It is named after its sprite, or the renderer if
			// its clips show several.
			private int SpriteObject(PackPrefab prefab, SpriteRenderer renderer, List<Sprite> sprites)
			{
				var key = string.Join(",", sprites.ConvertAll(IdOf));
				if (!spritesByKey.TryGetValue(key, out var ps))
				{
					ps = SheetOf(sprites.Count == 1 ? sprites[0].name : renderer.name, CellsOf(sprites, renderer.name));
					spritesByKey.Add(key, ps);
					Sprites.Add(ps);
				}
				if ((renderer.transform.lossyScale - Vector3.one).sqrMagnitude > 1e-8f)
				{
					Debug.LogWarning($"'{renderer.name}' is scaled by {renderer.transform.lossyScale}: an sr_3d sprite's size is its sprite's, whatever its node's scale.");
				}
				if (renderer.color != Color.white || renderer.flipX || renderer.flipY)
				{
					Debug.LogWarning($"'{renderer.name}': its SpriteRenderer's colour and flips are left out.");
				}
				return IndexIn(prefab.Sprites, ps);
			}

			// A camera's field of view, or the height that an orthographic one sees, and its near and
			// far planes, as it is now, within what sr_3d's projections take.
			private static Vector3 CameraValues(Camera camera)
			{
				bool flat = camera.orthographic;
				var near = Mathf.Max(camera.nearClipPlane, flat ? 0.0f : 1.0f / 128.0f);
				return new Vector3(flat ? Mathf.Max(2.0f * camera.orthographicSize, 1.0f / 64.0f) : Mathf.Clamp(camera.fieldOfView, 0.1f, 179.0f), near, Mathf.Max(camera.farClipPlane, near + 1.0f / 64.0f));
			}

			// A light's colour times its intensity, as it is now: black for one that a clip disables.
			private static Vector3 LightColor(Light light)
			{
				var color = light.enabled ? light.color * light.intensity : Color.clear;
				return new Vector3(color.r, color.g, color.b);
			}

			// The index in the prefab's cameras of a camera: perspective with its vertical field of
			// view, or orthographic with the height it sees, with its planes and culling mask.
			private static int CameraObject(PackPrefab prefab, Camera camera)
			{
				var values = CameraValues(camera);
				if (values.y != camera.nearClipPlane)
				{
					Debug.LogWarning($"Camera '{camera.name}': its near plane, {camera.nearClipPlane}, is moved out to {values.y}, the nearest that sr_3d takes.");
				}
				prefab.Cameras.Add(new PackCamera
				{
					Fovy = values.x,
					Near = values.y,
					Far = values.z,
					Scope = unchecked((uint)camera.cullingMask),
					Type = (byte)(camera.orthographic ? 1 : 0)
				});
				return prefab.Cameras.Count - 1;
			}

			// The light, or null for none, one disabled, which lights nothing in Unity, or one of a
			// type sr_3d has none of, with a warning if warn.
			private static Light ExportedLight(Light light, bool warn)
			{
				if (light == null || !light.enabled) return null;
				if (light.type == LightType.Directional || light.type == LightType.Point || light.type == LightType.Spot) return light;
				if (warn) { Debug.LogWarning($"Light '{light.name}' is a {light.type} light, which sr_3d has none of: it is left out."); }
				return null;
			}

			// The index in the prefab's lights of a light: its colour times its intensity. A point
			// light is omni. A point or spot light's falloff over its range is M3G's quadratic
			// attenuation, as Unity's built-in pipeline's 1 / (1 + 25 d^2 / range^2); a spot light's
			// cone is hard-edged, with no exponent.
			private static int LightObject(PackPrefab prefab, Light light)
			{
				bool directional = light.type == LightType.Directional;
				prefab.Lights.Add(new PackLight
				{
					Color = LightColor(light),
					Attenuation = directional ? Vector3.zero : new Vector3(1.0f, 0.0f, 25.0f / Mathf.Max(light.range * light.range, 1e-6f)),
					SpotAngle = light.type == LightType.Spot ? light.spotAngle / 2.0f : 0.0f,
					Scope = unchecked((uint)light.cullingMask),
					Type = (byte)(directional ? 1 : light.type == LightType.Point ? 2 : 3)
				});
				return prefab.Lights.Count - 1;
			}

			// The particle system, or null for none, one that Unity doesn't draw, one whose particles
			// aren't billboards, or one that another emits from, as each particle of that dies, with a
			// warning if warn.
			private static ParticleSystem ExportedParticles(ParticleSystem system, bool warn)
			{
				if (system == null) return null;
				var renderer = system.GetComponent<ParticleSystemRenderer>();
				if (renderer == null || !renderer.enabled || renderer.renderMode == ParticleSystemRenderMode.None) return null;
				string why = null;
				if (renderer.renderMode == ParticleSystemRenderMode.Mesh || renderer.renderMode == ParticleSystemRenderMode.Stretch) { why = $"draws its particles as {renderer.renderMode}, and sr_3d only as sprites facing the camera"; }
				else if (renderer.sharedMaterial == null) { why = "has no material"; }
				for (var above = system.transform.parent; above != null && why == null; above = above.parent)
				{
					if (!above.TryGetComponent<ParticleSystem>(out var parent) || !parent.subEmitters.enabled) continue;
					for (int i = 0; i < parent.subEmitters.subEmittersCount; ++i)
					{
						if (parent.subEmitters.GetSubEmitterSystem(i) == system) { why = $"is a sub-emitter of '{parent.name}', which sr_3d has none of"; }
					}
				}
				if (why == null) return system;
				if (warn) { Debug.LogWarning($"Particle system '{system.name}' {why}: it is left out.", system); }
				return null;
			}

			// The index in the prefab's particles of a system, with one warning of all that it loses, or
			// -1 if it can't be exported: particles never stop an export.
			private int ParticlesObject(PackPrefab prefab, ParticleSystem system)
			{
				var lost = new SortedSet<string>(System.StringComparer.Ordinal);
				PackParticles particles;
				try
				{
					particles = ParticlesOf(system, lost);
				}
				catch (System.Exception e)
				{
					Debug.LogWarning($"Particle system '{system.name}' can't be exported, and is left out: {e.Message}", system);
					return -1;
				}
				if (lost.Count > 0) { Debug.LogWarning($"Particle system '{system.name}' is exported without what sr_3d has none of: {string.Join("; ", lost)}.", system); }
				prefab.Particles.Add(particles);
				return prefab.Particles.Count - 1;
			}

			// A value and its variation: the middle of a range between two constants, and half of it.
			// A curve over the system's duration is its mean.
			private static (float value, float variation) Range(ParticleSystem.MinMaxCurve curve, string what, SortedSet<string> lost)
			{
				switch (curve.mode)
				{
				case ParticleSystemCurveMode.Constant: return (curve.constant, 0.0f);
				case ParticleSystemCurveMode.TwoConstants: return ((curve.constantMin + curve.constantMax) / 2.0f, Mathf.Abs(curve.constantMax - curve.constantMin) / 2.0f);
				}
				lost?.Add($"the curve of its {what} (its mean is taken)");
				float low = 0.0f, high = 0.0f;
				const int Samples = 17;
				for (int i = 0; i < Samples; ++i)
				{
					low += curve.Evaluate(i / (Samples - 1.0f), 0.0f) / Samples;
					high += curve.Evaluate(i / (Samples - 1.0f), 1.0f) / Samples;
				}
				return ((low + high) / 2.0f, Mathf.Abs(high - low) / 2.0f);
			}

			// The particles that a system has born a second, as it is now.
			private static float ParticlesRate(ParticleSystem system, SortedSet<string> lost)
			{
				var emission = system.emission;
				if (!emission.enabled) return 0.0f;
				var (rate, variation) = Range(emission.rateOverTime, "rate", lost);
				if (variation > 0.0f) { lost?.Add("the variation of its rate"); }
				rate *= system.main.simulationSpeed;
				if (rate > MostParticlesRate) { lost?.Add($"its rate over {MostParticlesRate} a second"); }
				return Mathf.Clamp(rate, 0.0f, MostParticlesRate);
			}

			// A system as sr_3d_node_particles_t holds it. What that can't hold is named in lost.
			private PackParticles ParticlesOf(ParticleSystem system, SortedSet<string> lost)
			{
				var main = system.main;
				var renderer = system.GetComponent<ParticleSystemRenderer>();
				var speedUp = Mathf.Max(main.simulationSpeed, 1e-3f);
				var particles = new PackParticles { MaxParticles = main.maxParticles };

				var (lifetime, lifetimeVariation) = Range(main.startLifetime, "lifetime", lost);
				if ((lifetime + lifetimeVariation) / speedUp > MostParticlesLifetime) { lost.Add($"its lifetime over {MostParticlesLifetime} seconds"); }
				particles.Lifetime = Mathf.Clamp(lifetime / speedUp, 1.0f / 64.0f, MostParticlesLifetime);
				particles.LifetimeVariation = Mathf.Clamp(lifetimeVariation / speedUp, 0.0f, Mathf.Min(particles.Lifetime - 1.0f / 1024.0f, MostParticlesLifetime - particles.Lifetime));

				// All that a system that stops emits is its burst, at its start.
				particles.Rate = ParticlesRate(system, lost);
				var burst = 0.0f;
				if (!main.loop)
				{
					burst = particles.Rate * main.duration / speedUp;
					if (burst > 0.0f) { lost.Add("its emitting over time, as it doesn't loop (all at once)"); }
					particles.Rate = 0.0f;
				}
				for (int i = 0; system.emission.enabled && i < system.emission.burstCount; ++i)
				{
					var b = system.emission.GetBurst(i);
					if (b.time > 0.0f) { lost.Add("bursts after its start"); continue; }
					var (count, variation) = Range(b.count, "bursts", lost);
					if (variation > 0.0f) { lost.Add("the variation of its bursts"); }
					if (b.probability < 1.0f) { lost.Add("the chance of its bursts"); }
					if (b.cycleCount != 1 || main.loop) { lost.Add("its bursts' repeating"); }
					burst += count;
				}
				particles.Burst = Mathf.Min(Mathf.RoundToInt(Mathf.Clamp(burst, 0.0f, ushort.MaxValue)), Mathf.Max(main.maxParticles, 1));

				// A node's whole scale applies to its particles: what Scaling Mode leaves out is
				// divided out.
				var t = system.transform;
				var lossy = Mathf.Max(Mathf.Abs(t.lossyScale.x), 1e-4f);
				var scale = main.scalingMode == ParticleSystemScalingMode.Hierarchy ? 1.0f : main.scalingMode == ParticleSystemScalingMode.Local ? Mathf.Abs(t.localScale.x) / lossy : 1.0f / lossy;
				var (speed, speedVariation) = Range(main.startSpeed, "speed", lost);
				ParticlesShape(particles, system.shape, speed * speedUp * scale, speedVariation * speedUp * scale, main.scalingMode == ParticleSystemScalingMode.Shape ? 1.0f : scale, lost);

				particles.Acceleration = Physics.gravity * (Range(main.gravityModifier, "gravity", lost).value * speedUp * speedUp);
				var force = system.forceOverLifetime;
				if (force.enabled)
				{
					var pull = new Vector3(Range(force.x, "force", lost).value, Range(force.y, "force", lost).value, Range(force.z, "force", lost).value) * (speedUp * speedUp);
					if (force.space == ParticleSystemSimulationSpace.Local)
					{
						lost.Add("its force's turning with it");
						pull = t.rotation * pull;
					}
					particles.Acceleration += pull;
				}

				var (width, widthVariation) = Range(main.startSize3D ? main.startSizeX : main.startSize, "size", lost);
				var height = main.startSize3D ? Range(main.startSizeY, "size", lost).value : width;
				particles.ScaleVariation = width > 0.0f ? Mathf.Clamp01(widthVariation / width) : 0.0f;
				if (system.sizeOverLifetime.enabled) { ParticlesScales(particles, system.sizeOverLifetime, lost); }

				var color = main.startColor;
				var tint = (color.Evaluate(0.0f, 0.0f) + color.Evaluate(0.0f, 1.0f)) / 2.0f;
				if (color.mode != ParticleSystemGradientMode.Color) { lost.Add("its start colours' variation (their mean is taken)"); }
				if (system.colorOverLifetime.enabled) { tint *= ParticlesFades(particles, system.colorOverLifetime.color, lost); }
				// A sprite of size 0 would be drawn at its frame's pixel size.
				particles.Sprite = ParticlesSprite(system, renderer, tint, Mathf.Max(width * scale, 1.0f / 1024.0f), Mathf.Max(height * scale, 1.0f / 1024.0f), lost);
				particles.Flips = renderer.flip.x > 0.0f || renderer.flip.y > 0.0f;

				foreach (var (used, what) in new[] {
					(main.simulationSpace != ParticleSystemSimulationSpace.World, "its simulation space (its particles stay where they are as it moves)"),
					(main.prewarm && main.loop, "prewarm"),
					(!main.playOnAwake, "Play On Awake's being off (it starts when its node shows)"),
					(Range(main.startDelay, "delay", null).value > 0.0f, "its start delay"),
					(main.startRotation3D || Range(main.startRotation, "rotation", null) != (0.0f, 0.0f) || system.rotationOverLifetime.enabled || system.rotationBySpeed.enabled, "rotation"),
					(Range(system.emission.rateOverDistance, "rate", null).value > 0.0f, "its rate over distance"),
					(system.velocityOverLifetime.enabled, "velocity over lifetime"),
					(system.limitVelocityOverLifetime.enabled, "its velocity's limit"),
					(system.inheritVelocity.enabled, "inherited velocity"),
					(system.colorBySpeed.enabled || system.sizeBySpeed.enabled, "colour and size by speed"),
					(system.externalForces.enabled, "external forces"),
					(system.noise.enabled, "noise"),
					(system.collision.enabled || system.trigger.enabled, "collision"),
					(system.subEmitters.enabled && system.subEmitters.subEmittersCount > 0, "sub-emitters"),
					(system.lights.enabled, "lights"),
					(system.trails.enabled, "trails"),
					(renderer.renderMode != ParticleSystemRenderMode.Billboard || renderer.alignment != ParticleSystemRenderSpace.View, "its particles' facing (they face the camera)"),
					(renderer.pivot != Vector3.zero, "its particles' pivot") })
				{
					if (used) { lost.Add(what); }
				}
				return particles;
			}

			// Where a system's particles are born and how fast, as the box nearest its shape: an equal
			// volume of positions, and of velocities along each axis the range that the shape gives.
			// speed and variation are along the shape's directions.
			private static void ParticlesShape(PackParticles particles, ParticleSystem.ShapeModule shape, float speed, float variation, float scale, SortedSet<string> lost)
			{
				// Half the sides of a cube of a ball's volume, and of a square of a disc's area.
				const float Ball = 0.806f, Disc = 0.886f;
				Vector3 box = Vector3.zero, velocity = new (0.0f, 0.0f, speed), spread = new (0.0f, 0.0f, variation);
				if (!shape.enabled)
				{
					particles.Velocity = velocity;
					particles.VelocityVariation = spread;
					return;
				}
				var outwards = Mathf.Abs(speed);
				switch (shape.shapeType)
				{
				case ParticleSystemShapeType.Sphere:
					box = Vector3.one * (shape.radius * Ball);
					(velocity, spread) = (Vector3.zero, Vector3.one * outwards);
					break;
				case ParticleSystemShapeType.Hemisphere:
					box = Vector3.one * (shape.radius * Ball);
					(velocity, spread) = (new Vector3(0.0f, 0.0f, speed / 2.0f), new Vector3(outwards, outwards, outwards / 2.0f));
					break;
				case ParticleSystemShapeType.Cone:
				case ParticleSystemShapeType.ConeVolume:
					box = new Vector3(shape.radius, shape.radius, 0.0f) * Disc;
					var edge = Mathf.Cos(shape.angle * Mathf.Deg2Rad);
					var along = new[] { speed - variation, speed + variation, (speed - variation) * edge, (speed + variation) * edge };
					var across = outwards * Mathf.Sin(shape.angle * Mathf.Deg2Rad) * Disc;
					velocity.z = (along.Min() + along.Max()) / 2.0f;
					spread = new Vector3(across, across, (along.Max() - along.Min()) / 2.0f);
					if (shape.shapeType == ParticleSystemShapeType.ConeVolume) { lost.Add("its cone's length"); }
					break;
				case ParticleSystemShapeType.Circle:
					box = new Vector3(shape.radius, shape.radius, 0.0f) * Disc;
					(velocity, spread) = (Vector3.zero, new Vector3(outwards, outwards, 0.0f));
					break;
				case ParticleSystemShapeType.Box:
				case ParticleSystemShapeType.BoxShell:
				case ParticleSystemShapeType.BoxEdge:
					box = Vector3.one / 2.0f;
					break;
				case ParticleSystemShapeType.Rectangle:
					box = new Vector3(0.5f, 0.5f, 0.0f);
					break;
				case ParticleSystemShapeType.SingleSidedEdge:
					box = new Vector3(shape.radius, 0.0f, 0.0f);
					(velocity, spread) = (new Vector3(0.0f, speed, 0.0f), new Vector3(0.0f, variation, 0.0f));
					break;
				default:
					lost.Add($"its shape, {shape.shapeType} (its particles are born at a point)");
					break;
				}
				if (shape.position != Vector3.zero) { lost.Add("its shape's position (move its Transform instead)"); }
				if (shape.randomDirectionAmount > 0.0f || shape.sphericalDirectionAmount > 0.0f || shape.randomPositionAmount > 0.0f) { lost.Add("its shape's random directions and positions"); }
				if (shape.arc < 360.0f) { lost.Add("its shape's arc"); }

				var turn = Quaternion.Euler(shape.rotation);
				// The box round a turned box, given half its sides.
				Vector3 Turned(Vector3 half)
				{
					Vector3 x = turn * new Vector3(half.x, 0.0f, 0.0f), y = turn * new Vector3(0.0f, half.y, 0.0f), z = turn * new Vector3(0.0f, 0.0f, half.z);
					return new Vector3(Mathf.Abs(x.x) + Mathf.Abs(y.x) + Mathf.Abs(z.x), Mathf.Abs(x.y) + Mathf.Abs(y.y) + Mathf.Abs(z.y), Mathf.Abs(x.z) + Mathf.Abs(y.z) + Mathf.Abs(z.z));
				}
				particles.PositionVariation = Turned(Vector3.Scale(box, shape.scale)) * scale;
				particles.Velocity = turn * velocity;
				particles.VelocityVariation = Turned(spread);
			}

			// Whether values, evenly spaced, are near a straight line from the first to the last.
			private static bool Straight(float[] values)
			{
				var most = values.Max(Mathf.Abs);
				for (int i = 1; i < values.Length - 1; ++i)
				{
					if (Mathf.Abs(Mathf.Lerp(values[0], values[values.Length - 1], i / (values.Length - 1.0f)) - values[i]) > 0.1f * most) return false;
				}
				return true;
			}

			// The size over lifetime as a straight line from birth to death, or if both are 0, as of
			// what grows and then shrinks, its mean throughout: two scales of 0 stand for 1.
			private static void ParticlesScales(PackParticles particles, ParticleSystem.SizeOverLifetimeModule module, SortedSet<string> lost)
			{
				var size = module.separateAxes ? module.x : module.size;
				var sizes = new float[17];
				for (int i = 0; i < sizes.Length; ++i)
				{
					var time = i / (sizes.Length - 1.0f);
					sizes[i] = Mathf.Max((size.Evaluate(time, 0.0f) + size.Evaluate(time, 1.0f)) / 2.0f, 0.0f);
				}
				(particles.ScaleBirth, particles.ScaleDeath) = (sizes[0], sizes[sizes.Length - 1]);
				if (particles.ScaleBirth < 1.0f / 1024.0f && particles.ScaleDeath < 1.0f / 1024.0f) { particles.ScaleBirth = particles.ScaleDeath = Mathf.Max(sizes.Average(), 1.0f / 1024.0f); }
				if (!Straight(sizes)) { lost.Add("the curve of its size over lifetime (a straight line from birth to death)"); }
				if (module.separateAxes) { lost.Add("its size over lifetime's separate axes"); }
				if (size.mode == ParticleSystemCurveMode.TwoConstants || size.mode == ParticleSystemCurveMode.TwoCurves) { lost.Add("its size over lifetime's variation"); }
			}

			// The alpha over lifetime as a straight line of fades, from the most it reaches to its end;
			// returns the colour to bake into the texture for the colours over lifetime: their mean, by
			// how visible each is.
			private static Color ParticlesFades(PackParticles particles, ParticleSystem.MinMaxGradient gradient, SortedSet<string> lost)
			{
				var colors = new Color[17];
				for (int i = 0; i < colors.Length; ++i)
				{
					var time = i / (colors.Length - 1.0f);
					colors[i] = (gradient.Evaluate(time, 0.0f) + gradient.Evaluate(time, 1.0f)) / 2.0f;
				}
				var alphas = System.Array.ConvertAll(colors, c => Mathf.Clamp01(c.a));
				var most = alphas.Max();
				particles.FadeBirth = FadeOf(most);
				particles.FadeDeath = FadeOf(alphas[alphas.Length - 1]);
				if (alphas[0] < 0.9f * most) { lost.Add("its fading in"); }
				if (!Straight(alphas.Skip(System.Array.IndexOf(alphas, most)).ToArray())) { lost.Add("the curve of its alpha over lifetime (a straight line to its end)"); }

				var mean = Color.clear;
				var weights = 0.0f;
				foreach (var c in colors)
				{
					var weight = Mathf.Clamp01(c.a) + 1e-3f;
					mean += c * weight;
					weights += weight;
				}
				mean /= weights;
				if (System.Array.Exists(colors, c => c.a > 0.05f && (Mathf.Abs(c.r - mean.r) > 0.05f || Mathf.Abs(c.g - mean.g) > 0.05f || Mathf.Abs(c.b - mean.b) > 0.05f))) { lost.Add("its colour over lifetime (its mean is taken)"); }
				mean.a = 1.0f;
				return mean;
			}

			// The sprites made for particles, and their textures, by what they are made from.
			private readonly Dictionary<string, PackSprite> particlesSprites = new ();
			private readonly Dictionary<string, MeshExporter.SimpleTexture> particlesTextures = new ();

			// The sprite of a system's particles, width by height: its material's texture, multiplied by
			// tint and by the material's colour, and the frames that its texture sheet plays. Systems
			// alike in it share one, and those alike in their colour and material share a texture.
			private PackSprite ParticlesSprite(ParticleSystem system, ParticleSystemRenderer renderer, Color tint, float width, float height, SortedSet<string> lost)
			{
				var material = renderer.sharedMaterial;
				foreach (var property in new[] { "_TintColor", "_BaseColor", "_Color" })
				{
					if (!material.HasProperty(property)) continue;
					// The shaders with _TintColor double it.
					tint *= material.GetColor(property) * (property == "_TintColor" ? 2.0f : 1.0f);
					break;
				}
				var map = MeshExporter.DiffuseTexture(material);
				foreach (var property in new[] { "_BaseMap", "_MainTex" })
				{
					if (map != null && material.HasTexture(property) && material.GetTexture(property) == map && (material.GetTextureScale(property) != Vector2.one || material.GetTextureOffset(property) != Vector2.zero)) { lost.Add("its texture's tiling and offset"); }
				}
				var (columns, rows, first, count) = ParticlesFrames(system.textureSheetAnimation, lost);

				var bytes = new int[4];
				for (int i = 0; i < 4; ++i) { bytes[i] = Mathf.RoundToInt(Mathf.Clamp(tint[i], 0.0f, 8.0f) * 255.0f); }
				var textureKey = $"{IdOf(material)} {string.Join(",", bytes)}";
				var key = $"{textureKey} {columns} {rows} {first} {count} {Exact(width)} {Exact(height)}";
				if (particlesSprites.TryGetValue(key, out var sprite)) return sprite;

				var simple = new MeshExporter.SimpleMaterial();
				var alpha = MeshExporter.SetCompositing(simple, material);
				var (w, h) = map != null ? (map.width, map.height) : (1, 1);
				if (columns > w || rows > h) { (columns, rows, first, count) = (1, 1, 0, 1); }
				var name = system.name;
				if (!particlesTextures.TryGetValue(textureKey, out var texture))
				{
					var pixels = map != null ? MeshExporter.DrawnPixels(map) : new Color32[] { new (255, 255, 255, 255) };
					for (int i = 0; i < pixels.Length; ++i)
					{
						byte Tinted(byte v, int channel) => (byte)Mathf.Min((v * bytes[channel] + 127) / 255, 255);
						var c = pixels[i];
						pixels[i] = new Color32(Tinted(c.r, 0), Tinted(c.g, 1), Tinted(c.b, 2), Tinted(c.a, 3));
					}
					texture = new MeshExporter.SimpleTexture
					{
						Name = name.ToLower().Replace(" ", "_").Replace("-", "_"), Width = w, Height = h, Pixels = pixels, Alpha = MeshExporter.ApplyAlpha(pixels, alpha)
					};
					particlesTextures.Add(textureKey, texture);
				}
				sprite = new PackSprite
				{
					Name = name, Texture = texture, X = first % columns * (w / columns), Y = first / columns * (h / rows), W = w / columns, H = h / rows,
					StrideX = w / columns, StrideY = h / rows, Columns = columns, Count = count, Width = width, Height = height,
					Compositing = simple.Compositing, Layer = MeshExporter.RenderQueueLayer(material),
					AfterOpaque = material.renderQueue > (int)UnityEngine.Rendering.RenderQueue.GeometryLast
				};
				particlesSprites.Add(key, sprite);
				Sprites.Add(sprite);
				return sprite;
			}

			// The grid of a texture sheet, the first frame of it that particles play, and how many. A
			// particle plays them once, evenly.
			private static (int columns, int rows, int first, int count) ParticlesFrames(ParticleSystem.TextureSheetAnimationModule sheet, SortedSet<string> lost)
			{
				if (!sheet.enabled) return (1, 1, 0, 1);
				if (sheet.mode != ParticleSystemAnimationMode.Grid)
				{
					lost.Add("its texture sheet of sprites");
					return (1, 1, 0, 1);
				}
				int columns = Mathf.Max(sheet.numTilesX, 1), rows = Mathf.Max(sheet.numTilesY, 1), first = 0, count = columns * rows;
				if (sheet.animation == ParticleSystemAnimationType.SingleRow)
				{
					count = columns;
					if (sheet.rowMode == ParticleSystemAnimationRowMode.Custom) { first = Mathf.Clamp(sheet.rowIndex, 0, rows - 1) * columns; }
					else { lost.Add("its texture sheet's random rows (the first is taken)"); }
				}
				var frames = sheet.frameOverTime;
				if (frames.mode == ParticleSystemCurveMode.Constant || frames.mode == ParticleSystemCurveMode.TwoConstants)
				{
					if (frames.mode == ParticleSystemCurveMode.TwoConstants) { lost.Add("its random frames (one is taken)"); }
					return (columns, rows, first + Mathf.Clamp(Mathf.FloorToInt(Range(frames, "frames", null).value * count), 0, count - 1), 1);
				}
				var played = new float[17];
				for (int i = 0; i < played.Length; ++i) { played[i] = frames.Evaluate(i / (played.Length - 1.0f), 1.0f); }
				if (sheet.cycleCount != 1 || played[0] > 0.1f || played[played.Length - 1] < 0.9f || !Straight(played) || Range(sheet.startFrame, "frames", null).value > 0.0f) { lost.Add("its frames' timing (all are played once, evenly)"); }
				return (columns, rows, first, count);
			}
		}

		// A value as sr_fixed_t, which must fit in its range.
		private static int CheckedFixed(float value, string user)
		{
			if (!(Mathf.Abs(value) < 524288.0f)) { throw new System.InvalidOperationException($"{user}: {value} is beyond sr_fixed_t's range, under 524288."); }
			return FixedOfText(value);
		}

		// A quaternion's component as sr_3d_quaternion_t's, 2.30.
		private static int QuaternionComponent(float value) => (int)System.Math.Round((double)value * (1 << 30));

		// A placement's values as sr_3d_node_t holds them, and its channels: its position, its
		// rotation, 2.30, and its scale, right-handed (ToRightHanded), the rotation's z mirrored with
		// it. user names it in messages, or is null for no warning about a scale of 0.
		private static int[] PlacementValues(Placement placement, string user)
		{
			var values = new int[10];
			var position = MeshExporter.ToRightHanded(placement.Position);
			for (int i = 0; i < 3; ++i) { values[i] = CheckedFixed(position[i], user ?? "A node in a clip"); }
			var q = placement.Rotation.normalized;
			values[3] = QuaternionComponent(-q.x); values[4] = QuaternionComponent(-q.y); values[5] = QuaternionComponent(q.z); values[6] = QuaternionComponent(q.w);
			for (int i = 0; i < 3; ++i)
			{
				var scale = CheckedFixed(placement.Scale[i], user ?? "A node in a clip");
				if (scale == 0)
				{
					// No axis can scale to nothing: the least sr_fixed_t is near enough.
					if (user != null) { Debug.LogWarning($"{user} is scaled by {placement.Scale[i]} along an axis, which is stored as 1/4096."); }
					scale = placement.Scale[i] < 0.0f ? -1 : 1;
				}
				values[7 + i] = scale;
			}
			return values;
		}

		// A node's 64 bytes: sr_3d_node_t (PlacementValues). Node 0 is all 0.
		private static void WriteNode(BinaryWriter w, PackNode node)
		{
			if (node == null) { w.Write(new byte[64]); return; }
			foreach (var v in PlacementValues(node.Placement, $"Node '{node.User}'")) { w.Write(v); }
			w.Write(node.Id); w.Write(node.Scope);
			w.Write((ushort)node.Object); w.Write((ushort)node.Parent); w.Write((ushort)node.Frame); w.Write((ushort)node.Animation);
			w.Write(node.Bone); w.Write(node.Kind); w.Write(node.Flags); w.Write(node.Fade);
			w.Write(0u);
		}

		// A prefab's record, its arrays written into the pack, meshes and sprites as indices in
		// the pack's.
		private static byte[] PackPrefabRecord(PackBuffer pack, PackPrefab prefab, List<PackMesh> meshes, List<PackSprite> sprites)
		{
			var nodes = pack.Array(Bytes(w => { foreach (var node in prefab.Nodes) { WriteNode(w, node); } }));
			var meshIndices = pack.Array(Bytes(w => { foreach (var pm in prefab.Meshes) { w.Write((uint)meshes.IndexOf(pm)); } }));
			var spriteIndices = pack.Array(Bytes(w => { foreach (var ps in prefab.Sprites) { w.Write((uint)sprites.IndexOf(ps)); } }));
			var cameras = pack.Array(Bytes(w =>
			{
				foreach (var c in prefab.Cameras)
				{
					var user = "A camera";
					w.Write(CheckedFixed(c.Fovy, user)); w.Write(CheckedFixed(c.Near, user)); w.Write(CheckedFixed(c.Far, user));
					w.Write(c.Scope); w.Write(c.Type); w.Write((byte)0); w.Write((byte)0); w.Write((byte)0);
				}
			}));
			var lights = pack.Array(Bytes(w =>
			{
				foreach (var l in prefab.Lights)
				{
					var user = "A light";
					foreach (var v in new[] { l.Color, l.Attenuation }) { w.Write(CheckedFixed(v.x, user)); w.Write(CheckedFixed(v.y, user)); w.Write(CheckedFixed(v.z, user)); }
					w.Write(CheckedFixed(l.SpotAngle, user)); w.Write(0); // No spot exponent: a hard-edged cone.
					w.Write(l.Scope); w.Write(l.Type); w.Write((byte)0); w.Write((byte)0); w.Write((byte)0);
				}
			}));
			// sr_assets_file_particles_t. Values out of range are brought within it, as nothing about
			// particles stops an export.
			var particles = pack.Array(Bytes(w =>
			{
				static float Within(float value, float low, float high) => float.IsNaN(value) ? low : Mathf.Clamp(value, low, high);
				void Vector(Vector3 v, bool turned)
				{
					if (turned) { v = MeshExporter.ToRightHanded(v); }
					for (int i = 0; i < 3; ++i) { w.Write(FixedOfText(Within(v[i], -500000.0f, 500000.0f))); }
				}
				foreach (var p in prefab.Particles)
				{
					w.Write((uint)sprites.IndexOf(p.Sprite));
					w.Write(FixedOfText(Within(p.Rate, 0.0f, MostParticlesRate))); w.Write(FixedOfText(p.Lifetime)); w.Write(FixedOfText(p.LifetimeVariation));
					Vector(p.PositionVariation, false); Vector(p.Velocity, true); Vector(p.VelocityVariation, false); Vector(p.Acceleration, true);
					w.Write(FixedOfText(Within(p.ScaleBirth, 0.0f, 1000.0f))); w.Write(FixedOfText(Within(p.ScaleDeath, 0.0f, 1000.0f))); w.Write(FixedOfText(Within(p.ScaleVariation, 0.0f, 1.0f)));
					w.Write((ushort)p.Capacity); w.Write((ushort)p.Burst);
					w.Write(p.FadeBirth); w.Write(p.FadeDeath); w.Write((byte)(p.Flips ? 1 : 0)); w.Write(new byte[13]); // SR_3D_PARTICLES_FLIP.
				}
			}));
			// sr_assets_file_animation_t, each one's channels and key frames written first.
			var animationRecords = new List<byte[]>();
			foreach (var a in prefab.Animations)
			{
				var channels = pack.Array(Bytes(w => { foreach (var (node, property, submesh) in a.Channels) { w.Write((ushort)node); w.Write(property); w.Write(submesh); } }));
				var frames = pack.Array(Bytes(w => { foreach (var frame in a.Frames) { foreach (var v in frame) { w.Write(v); } } }));
				animationRecords.Add(Bytes(w =>
				{
					w.Write(channels); w.Write(frames); w.Write(a.Clips.Count > 0 ? a.FirstClip : 0u);
					w.Write((ushort)a.Channels.Count); w.Write((ushort)(a.Frames.Count > 0 ? a.Frames[0].Length : 0));
					w.Write((ushort)a.Frames.Count); w.Write((ushort)a.Clips.Count); w.Write((ushort)a.Node); w.Write((ushort)0);
				}));
			}
			var animations = pack.Array(Bytes(w => { foreach (var record in animationRecords) { w.Write(record); } }));
			return Bytes(w =>
			{
				w.Write(nodes); w.Write(meshIndices); w.Write(spriteIndices); w.Write(cameras); w.Write(lights); w.Write(animations);
				foreach (var count in new[] { prefab.Nodes.Count, prefab.Meshes.Count, prefab.Sprites.Count, prefab.Cameras.Count, prefab.Lights.Count, prefab.Animations.Count }) { w.Write((ushort)count); }
				w.Write(particles); w.Write((ushort)prefab.Particles.Count); w.Write((ushort)0);
			});
		}

		// A scene's record: sr_assets_file_scene_t, its environment an index in the pack's prefabs.
		private static byte[] PackSceneRecord(PackScene scene, List<PackPrefab> prefabs)
		{
			return Bytes(w =>
			{
				w.Write((uint)prefabs.IndexOf(scene.Environment)); w.Write(PackNone);
				if (scene.Fog)
				{
					var user = $"Scene '{scene.Name}''s fog";
					w.Write(scene.FogColor.r); w.Write(scene.FogColor.g); w.Write(scene.FogColor.b); w.Write((byte)0);
					w.Write(CheckedFixed(scene.FogNear, user)); w.Write(CheckedFixed(scene.FogFar, user));
				}
				else { w.Write(new byte[12]); }
				w.Write((ushort)scene.Camera); w.Write(scene.Clear);
				w.Write(scene.Background.r); w.Write(scene.Background.g); w.Write(scene.Background.b);
				w.Write((ushort)0);
			});
		}

		private const int PackTypes = 9;
		// The names section's type, SR_ASSETS_TYPE_NAMES, and its records' size, sr_assets_file_name_t's.
		private const int PackTypeNames = 9, PackNameSize = 12;
		private const int PackTypeTexture = 0, PackTypeSheet = 1, PackTypeSprite = 2, PackTypeMaterial = 3, PackTypeMesh = 4, PackTypeClip = 5, PackTypePrefab = 7, PackTypeScene = 8;
		private static readonly int[] PackRecordSizes = { 16, 24, 20, 80, 88, 16, 28, 44, 28 };
		private const uint PackNone = 0xffffffffu;

		// The pack of meshes, sprites, prefabs and scenes, and the ids header's text. The prefabs
		// include the scenes' environments, which have no names; what they hold is in meshes and
		// sprites, nodeNames are the tagged nodes' names, and untaggedNames the others' that have ids. With names, the pack holds the names of
		// its ids too (sr_assets_name()), as make_pack.py --names writes them: its assets', its
		// nodes', and those of the prefabs' and scenes' own clips (OwnClips). The header is the same.
		private static (byte[], string) BuildPack(List<PackMesh> meshes, List<PackSprite> sprites, List<PackPrefab> prefabs, List<PackScene> scenes,
			SortedDictionary<string, uint> nodeNames, SortedDictionary<string, uint> untaggedNames, string prefix, string packName, bool names)
		{
			// The materials the meshes' submeshes use, then their textures, each once.
			var materials = new List<MeshExporter.SimpleMaterial>();
			var textures = new List<MeshExporter.SimpleTexture>();
			int MaterialIndex(MeshExporter.SimpleMaterial m) => materials.FindIndex(x => x == m || (x.Source != null && x.Source == m.Source));
			int TextureIndex(MeshExporter.SimpleTexture t) => textures.FindIndex(x => x == t || (x.Source != null && x.Source == t.Source && x.Alpha == t.Alpha));
			foreach (var pm in meshes)
			{
				foreach (var submesh in pm.Mesh.Submeshes)
				{
					if (submesh.Material == null) continue;
					var index = MaterialIndex(submesh.Material);
					if (index < 0) { materials.Add(submesh.Material); continue; }
					// Each mesh has its own copy of a material: one that repeats its texture makes
					// the pack's repeat it.
					for (int i = 0; i < 2; ++i) { materials[index].Repeats[i] |= submesh.Material.Repeats[i]; }
				}
			}
			// Unity draws a queue after another whatever their bases, but a layer counts from its own:
			// where that puts a material after the opaque queues (a moon in Transparent-20) before an
			// opaque one (a sky in Geometry+10), all those after are raised to follow it, in their order.
			int lastOpaque = -63, firstAfter = 63;
			foreach (var m in materials)
			{
				if (m.AfterOpaque) { firstAfter = Mathf.Min(firstAfter, m.Layer); } else { lastOpaque = Mathf.Max(lastOpaque, m.Layer); }
			}
			foreach (var sprite in sprites) { if (sprite.AfterOpaque) { firstAfter = Mathf.Min(firstAfter, sprite.Layer); } }
			int raised = Mathf.Max(0, lastOpaque - firstAfter);
			if (raised > 0) { Debug.Log($"The pack's materials in render queues after the opaque ones are raised by {raised} layers, to draw after its opaque layer {lastOpaque}."); }
			int LayerOf(string user, int layer, bool afterOpaque)
			{
				if (afterOpaque) { layer += raised; }
				if (layer > 63) { Debug.LogWarning($"{user}: its layer {layer}, raised to draw after the opaque ones, is over 63: it is clamped."); }
				return Mathf.Min(layer, 63);
			}
			foreach (var m in materials)
			{
				if (m.DiffuseMap != null && TextureIndex(m.DiffuseMap) < 0) { textures.Add(m.DiffuseMap); }
			}
			foreach (var sprite in sprites)
			{
				if (TextureIndex(sprite.Texture) < 0) { textures.Add(sprite.Texture); }
			}
			var clips = new List<MeshExporter.SimpleClip>();
			foreach (var pm in meshes)
			{
				pm.FirstClip = (uint)clips.Count;
				clips.AddRange(pm.Mesh.Clips);
			}
			// Then the prefabs' animations' clips, which have ids only with names.
			foreach (var p in prefabs)
			{
				foreach (var a in p.Animations)
				{
					a.FirstClip = (uint)clips.Count;
					clips.AddRange(a.Clips);
				}
			}
			var counts = new[] { textures.Count, sprites.Count, sprites.Count, materials.Count, meshes.Count, clips.Count, 0, prefabs.Count, scenes.Count };

			// The names, each type's sorted by id; and the ids header.
			var ids = new List<(uint, uint)>[PackTypes];
			for (int t = 0; t < PackTypes; ++t) { ids[t] = new List<(uint, uint)>(); }
			var namesByHash = new SortedDictionary<uint, string>();
			void Id(int type, string kind, string name, int index)
			{
				var hash = AssetHash(name);
				if (ids[type].Exists(id => id.Item1 == hash))
				{
					throw new System.InvalidOperationException($"Two {kind.ToLower()}s in the pack have the id of '{name}': rename one.");
				}
				ids[type].Add((hash, (uint)index));
				StoreName(hash, name);
			}
			void StoreName(uint hash, string name)
			{
				if (!names) return;
				if (namesByHash.TryGetValue(hash, out var other) && other != name)
				{
					throw new System.InvalidOperationException($"'{other}' and '{name}' have the same id, so the pack can't hold both names: rename one.");
				}
				namesByHash[hash] = name;
			}
			var header = new StringBuilder();
			header.Append($"// The ids of the assets in {packName}, for sr_assets_get(): sr_assets_hash() of each\n");
			header.Append("// asset's name, as unity_exporter/MeshExporter.cs exported them. A mesh's clips and\n");
			header.Append("// bones are also numbered as its sr_3d_mesh_t::clips and its skin's bones hold them. A\n");
			header.Append("// sprite's sheet has the sprite's name.");
			if (prefabs.Count > 0)
			{
				header.Append($" {prefix}_NODE_<NAME> is a tagged node's id, and\n// {prefix}_PREFAB_<NAME>_CLIP_<CLIP> and {prefix}_SCENE_<NAME>_CLIP_<CLIP> a clip's index in its\n// animation, for sr_3d_world_node_play().");
			}
			header.Append("\n\n");
			header.Append($"#ifndef {prefix}_ASSETS_H_\n#define {prefix}_ASSETS_H_\n\n");
			void Name(int type, string kind, string name, int index)
			{
				Id(type, kind, name, index);
				header.Append($"#define {AssetMacro(prefix, kind, name)} 0x{AssetHash(name):x8}u\n");
			}
			var textureNames = UniqueIdentifiers(textures.ConvertAll(t => t.Name));
			for (int i = 0; i < textures.Count; ++i) { Name(PackTypeTexture, "TEXTURE", textureNames[i], i); }
			var spriteNames = UniqueIdentifiers(sprites.ConvertAll(p => p.Name));
			for (int i = 0; i < sprites.Count; ++i) { Name(PackTypeSheet, "SHEET", spriteNames[i], i); }
			for (int i = 0; i < sprites.Count; ++i) { Name(PackTypeSprite, "SPRITE", spriteNames[i], i); }
			var materialNames = UniqueIdentifiers(materials.ConvertAll(m => m.Name));
			for (int i = 0; i < materials.Count; ++i) { Name(PackTypeMaterial, "MATERIAL", materialNames[i], i); }
			for (int i = 0; i < meshes.Count; ++i)
			{
				var pm = meshes[i];
				Name(PackTypeMesh, "MESH", pm.Name, i);
				for (int c = 0; c < pm.Mesh.Clips.Count; ++c)
				{
					Name(PackTypeClip, "CLIP", $"{pm.Name}/{pm.Mesh.Clips[c].Name}", (int)pm.FirstClip + c);
				}
				var clipNames = ClipNames(pm.Mesh);
				for (int c = 0; c < clipNames.Count; ++c) { header.Append($"#define {AssetMacro(prefix, "CLIP_INDEX", pm.Name + "_" + clipNames[c])} {c}\n"); }
				var boneNames = UniqueIdentifiers(pm.Mesh.BoneNames);
				for (int b = 0; b < boneNames.Count; ++b) { header.Append($"#define {AssetMacro(prefix, "BONE", pm.Name + "_" + boneNames[b])} {b}\n"); }
			}
			for (int i = 0; i < prefabs.Count; ++i)
			{
				if (prefabs[i].Name != null) { Name(PackTypePrefab, "PREFAB", prefabs[i].Name, i); }
			}
			for (int i = 0; i < scenes.Count; ++i) { Name(PackTypeScene, "SCENE", scenes[i].Name, i); }
			var nodeMacros = new Dictionary<string, string>();
			foreach (var (name, id) in nodeNames)
			{
				var macro = AssetMacro(prefix, "NODE", name);
				if (nodeMacros.TryGetValue(macro, out var other))
				{
					throw new System.InvalidOperationException($"The tagged nodes '{other}' and '{name}' would both be {macro}: rename one.");
				}
				nodeMacros.Add(macro, name);
				StoreName(id, name);
				header.Append($"#define {macro} 0x{id:x8}u\n");
			}
			foreach (var (name, id) in untaggedNames) { StoreName(id, name); }
			// Each animation's clips' indices, as make_pack.py defines them; a name for one value.
			var clipMacros = new Dictionary<string, int>();
			void ClipIndices(string kind, string owner, PackPrefab p)
			{
				foreach (var a in p.Animations)
				{
					var clipNames = UniqueIdentifiers(a.ClipNames);
					for (int c = 0; c < clipNames.Count; ++c)
					{
						var macro = AssetMacro(prefix, kind, $"{owner}_CLIP_{clipNames[c]}");
						if (clipMacros.TryGetValue(macro, out var index))
						{
							if (index != c) { throw new System.InvalidOperationException($"Clip '{a.ClipNames[c]}' of {kind.ToLower()} '{owner}' is {macro}, both {index} and {c}: rename one, or order the clips alike."); }
							continue;
						}
						clipMacros.Add(macro, c);
						header.Append($"#define {macro} {c}\n");
					}
				}
			}
			foreach (var p in prefabs) { if (p.Name != null) { ClipIndices("PREFAB", p.Name, p); } }
			foreach (var s in scenes) { ClipIndices("SCENE", s.Name, s.Environment); }
			// Gives a prefab's or a scene's own clips ids, so that the pack can name them:
			// <owner>/<clip>, or <owner>/2/<clip> and so on where another clip has that name, as
			// when two Animators in a scene both have a "walk". A viewer shows what follows the last /.
			void OwnClips(string owner, PackPrefab p)
			{
				foreach (var a in p.Animations)
				{
					for (int c = 0; c < a.Clips.Count; ++c)
					{
						var name = $"{owner}/{a.ClipNames[c]}";
						for (int n = 2; ids[PackTypeClip].Exists(id => id.Item1 == AssetHash(name)); ++n) { name = $"{owner}/{n}/{a.ClipNames[c]}"; }
						Id(PackTypeClip, "CLIP", name, (int)a.FirstClip + c);
					}
				}
			}
			if (names)
			{
				foreach (var p in prefabs) { if (p.Name != null) { OwnClips(p.Name, p); } }
				foreach (var s in scenes) { OwnClips(s.Name, s.Environment); }
			}
			header.Append($"\n#endif // {prefix}_ASSETS_H_\n");
			foreach (var list in ids) { list.Sort((a, b) => a.Item1.CompareTo(b.Item1)); }

			// The header, the sections, each one's records and ids, then the arrays.
			var pack = new PackBuffer();
			pack.Reserve(32);
			var sectionsCount = PackTypes + (namesByHash.Count > 0 ? 1 : 0);
			var sections = pack.Reserve(sectionsCount * 20);
			var records = new uint[PackTypes];
			for (int t = 0; t < PackTypes; ++t)
			{
				records[t] = counts[t] == 0 ? 0 : pack.Reserve(counts[t] * PackRecordSizes[t]);
				var idsOffset = pack.Array(Bytes(w => { foreach (var (hash, index) in ids[t]) { w.Write(hash); w.Write(index); } }));
				pack.Put(sections + (uint)(t * 20), Bytes(w =>
				{
					w.Write((ushort)t); w.Write((ushort)PackRecordSizes[t]); w.Write((uint)counts[t]);
					w.Write(records[t]); w.Write((uint)ids[t].Count); w.Write(idsOffset);
				}));
			}

			for (int i = 0; i < textures.Count; ++i)
			{
				var texture = textures[i];
				var blended = Blended(texture);
				var pixels = pack.Array(Bytes(w =>
				{
					foreach (var level in Levels(texture))
					{
						foreach (var c in level)
						{
							var v = blended ? Color565(MeshExporter.Premultiplied(c)) : Pixel565(c);
							w.Write((byte)(v >> 8)); w.Write((byte)v);
							if (blended) { w.Write(c.a); w.Write((byte)0); }
						}
					}
				}));
				pack.Put(records[PackTypeTexture] + (uint)(i * 16), Bytes(w =>
				{
					w.Write((ushort)texture.Width); w.Write((ushort)texture.Height); w.Write((ushort)(texture.Width * (blended ? 4 : 2)));
					w.Write((byte)(blended ? 3 : 0)); w.Write((byte)(Keyed(texture) ? 1 : 0)); w.Write((ushort)0xf81f); w.Write((ushort)texture.Mipmaps.Count); w.Write(pixels);
				}));
			}

			for (int i = 0; i < sprites.Count; ++i)
			{
				var p = sprites[i];
				var table = TableOf(p);
				var frames = pack.Array(table == null ? null : Bytes(w =>
				{
					foreach (var f in table)
					{
						foreach (var v in new[] { f.X, f.Y, f.W, f.H, f.OffsetX, f.OffsetY }) { w.Write((short)v); }
					}
				}));
				pack.Put(records[PackTypeSheet] + (uint)(i * 24), Bytes(w =>
				{
					// With a table the grid isn't read, and its x is SR_ASSETS_SHEET_X_TABLE.
					var grid = table == null ? new[] { p.X, p.Y, p.W, p.H, p.StrideX, p.StrideY } : new[] { -1, 0, p.W, p.H, 0, 0 };
					w.Write((uint)TextureIndex(p.Texture));
					foreach (var v in grid) { w.Write((short)v); }
					w.Write((ushort)(table == null ? p.Columns : 0)); w.Write((ushort)p.Count); w.Write(frames);
				}));
				pack.Put(records[PackTypeSprite] + (uint)(i * 20), Bytes(w =>
				{
					// The colour is a bitmap's, which a texture isn't. A SpriteRenderer's or a texture's
					// sprite is depth tested and written, in layer 0.
					w.Write((uint)i); w.Write(FixedOfText(p.Width)); w.Write(FixedOfText(p.Height));
					w.Write(p.Anchor); w.Write(p.Compositing); w.Write((ushort)0);
					w.Write((sbyte)LayerOf($"Particles '{p.Name}'", p.Layer, p.AfterOpaque)); w.Write(new byte[3]); // And 3 reserved bytes.
				}));
			}

			for (int i = 0; i < materials.Count; ++i)
			{
				var m = materials[i];
				pack.Put(records[PackTypeMaterial] + (uint)(i * 80), Bytes(w =>
				{
					foreach (var v in new[] { m.Emissive, m.Diffuse, m.Specular }) { w.Write(FixedOfText(v.x)); w.Write(FixedOfText(v.y)); w.Write(FixedOfText(v.z)); }
					w.Write(FixedOfText(m.Shininess)); w.Write(FixedOfText(MeshExporter.TransparencyOf(m, m.Alpha)));
					w.Write(0); w.Write(0);
					w.Write(m.DiffuseMap != null ? (uint)TextureIndex(m.DiffuseMap) : PackNone);
					// The texture's blend and the shading as the header writes them, both 0.
					w.Write(m.Compositing); w.Write((byte)0);
					w.Write((byte)((m.Repeats[0] ? 1 : 0) | (m.Repeats[1] ? 2 : 0))); // SR_3D_TEXTURE_REPEAT_U and _V.
					w.Write((byte)0); w.Write(m.Culling);
					w.Write((byte)(m.AffineTextures ? 1 : 0));
					w.Write((sbyte)LayerOf($"Material '{m.Name}'", m.Layer, m.AfterOpaque)); w.Write((byte)0); // And a reserved byte.
					foreach (var v in m.TexCoordScale) { w.Write(v); }
					foreach (var v in m.TexCoordOffset) { w.Write(v); }
				}));
			}

			for (int i = 0; i < meshes.Count; ++i)
			{
				pack.Put(records[PackTypeMesh] + (uint)(i * 88), PackMeshRecord(pack, meshes[i], MaterialIndex));
			}

			for (int i = 0; i < clips.Count; ++i)
			{
				var clip = clips[i];
				var times = clip.EvenlySpaced ? 0 : pack.Array(Bytes(w =>
				{
					foreach (var time in clip.FrameTimes) { w.Write((int)FixedFromFloat(time)); }
					if (clip.Loops) { w.Write((int)FixedFromFloat(clip.Duration)); }
				}));
				pack.Put(records[PackTypeClip] + (uint)(i * 16), Bytes(w =>
				{
					w.Write(times); w.Write(clip.EvenlySpaced ? (int)FixedFromFloat(clip.FramesPerSecond) : 0);
					w.Write((ushort)clip.FirstFrame); w.Write((ushort)clip.FrameTimes.Count);
					w.Write((byte)(clip.Loops ? 1 : 0)); w.Write((byte)0); w.Write((byte)0); w.Write((byte)0);
				}));
			}

			for (int i = 0; i < prefabs.Count; ++i)
			{
				pack.Put(records[PackTypePrefab] + (uint)(i * 44), PackPrefabRecord(pack, prefabs[i], meshes, sprites));
			}
			for (int i = 0; i < scenes.Count; ++i)
			{
				pack.Put(records[PackTypeScene] + (uint)(i * 28), PackSceneRecord(scenes[i], prefabs));
			}

			// The names, by id, then their bytes, each with a 0 after it.
			if (namesByHash.Count > 0)
			{
				var nameRecords = pack.Reserve(namesByHash.Count * PackNameSize);
				var text = pack.Array(Bytes(w => { foreach (var name in namesByHash.Values) { w.Write(Encoding.UTF8.GetBytes(name)); w.Write((byte)0); } }));
				pack.Put(nameRecords, Bytes(w =>
				{
					foreach (var (hash, name) in namesByHash)
					{
						var length = (uint)Encoding.UTF8.GetByteCount(name);
						w.Write(hash); w.Write(text); w.Write(length);
						text += length + 1;
					}
				}));
				pack.Put(sections + PackTypes * 20, Bytes(w =>
				{
					w.Write((ushort)PackTypeNames); w.Write((ushort)PackNameSize); w.Write((uint)namesByHash.Count);
					w.Write(nameRecords); w.Write(0u); w.Write(0u);
				}));
			}

			pack.Reserve(0);
			var size = (uint)pack.Size;
			pack.Put(0, Bytes(w =>
			{
				w.Write(Encoding.ASCII.GetBytes("SRPK")); w.Write((ushort)4); w.Write((ushort)12);
				w.Write(size); w.Write((uint)sectionsCount); w.Write(sections); w.Write(0); w.Write(0); w.Write(0);
			}));
			return (pack.ToArray(), header.ToString());
		}

		// A mesh's arrays, written into the pack, and its record, as its header holds them.
		private static byte[] PackMeshRecord(PackBuffer pack, PackMesh pm, System.Func<MeshExporter.SimpleMaterial, int> materialIndex)
		{
			var mesh = pm.Mesh;
			var order = pm.Order;
			var vertices = order.Vertices;
			var stored = order.Stored;
			var positionTracks = mesh.PositionTracks;
			var normalTracks = mesh.NormalTracks;

			var positions = pack.Array(Bytes(w => { foreach (var v in stored.Values) { w.Write(v); } }));
			var normals = pack.Array(Bytes(w =>
			{
				foreach (var v in vertices)
				{
					var n = normalTracks[v.normal].Frames[0];
					w.Write((sbyte)StoredNormal(n.x)); w.Write((sbyte)StoredNormal(n.y)); w.Write((sbyte)StoredNormal(n.z));
				}
			}));
			var texcoords = !mesh.HasTexCoords ? 0 : pack.Array(Bytes(w =>
			{
				var texCoords = mesh.TexCoords;
				ushort Stored(float value) => mesh.TexCoordsScale > 1 ? ScaledTexCoord(value, mesh.TexCoordsScale) : TexCoordOfText(value);
				foreach (var v in vertices) { var t = texCoords[v.texCoord]; w.Write(Stored(t.x)); w.Write(Stored(t.y)); }
			}));
			var colors = mesh.Colors;
			var palette = mesh.MeshColor >= 0 ? 0 : pack.Array(Bytes(w => { foreach (var c in colors) { w.Write(c.r); w.Write(c.g); w.Write(c.b); w.Write(c.a); } }));
			var vertexColors = mesh.MeshColor >= 0 || !mesh.HasVertexColors ? 0 : pack.Array(Bytes(w => { foreach (var v in vertices) { w.Write((byte)System.Math.Max(v.color, 0)); } }));

			// The submeshes with a material, as the header writes them: their records, then each
			// one's arrays.
			var submeshes = mesh.Submeshes.FindAll(s => s.Material != null);
			var submeshRecords = submeshes.Count == 0 ? 0 : pack.Reserve(submeshes.Count * 20);
			for (int i = 0; i < submeshes.Count; ++i)
			{
				var submesh = submeshes[i];
				var strips = pack.Array(Bytes(w => { foreach (var s in submesh.Strips) { w.Write((ushort)order.Remap[s]); } }));
				var lengths = pack.Array(Bytes(w => { foreach (var l in submesh.StripLengths) { w.Write((ushort)l); } }));
				var triangleColors = submesh.TriangleColors == null ? 0 : pack.Array(Bytes(w => { foreach (var c in submesh.TriangleColors) { w.Write((byte)c); } }));
				pack.Put(submeshRecords + (uint)(i * 20), Bytes(w =>
				{
					w.Write(strips); w.Write((ushort)submesh.Strips.Count); w.Write((ushort)submesh.StripLengths.Count);
					w.Write(lengths); w.Write(triangleColors); w.Write((uint)materialIndex(submesh.Material));
				}));
			}

			uint skinVertices = 0, skinFrames = 0;
			if (mesh.Skinned)
			{
				skinVertices = pack.Array(Bytes(w =>
				{
					for (int i = 0; i < vertices.Count; ++i)
					{
						var (b0, b1, weight) = SkinVertex(mesh, vertices[i], order.SkinWeights[i]);
						w.Write((byte)b0); w.Write((byte)b1); w.Write((byte)weight);
					}
				}));
				skinFrames = pack.Array(Bytes(w =>
				{
					for (int f = 0; f < mesh.FramesCount; ++f)
					{
						for (int b = 0; b < mesh.BoneNames.Count; ++b) { foreach (var k in SkinBone(mesh, stored, f, b)) { w.Write((short)k); } }
					}
				}));
			}

			var extents = mesh.Skinned ? SkinExtents(mesh, stored, vertices, positionTracks) : Extents(stored);
			var color = mesh.MeshColor >= 0 ? colors[mesh.MeshColor] : new Color32(0, 0, 0, 0);
			return Bytes(w =>
			{
				w.Write(positions); w.Write((ushort)vertices.Count); w.Write((sbyte)stored.RangeLog2); w.Write((byte)0);
				foreach (var c in stored.Center) { w.Write((int)c); }
				foreach (var e in extents) { w.Write((int)e); }
				w.Write(normals); w.Write(texcoords); w.Write(mesh.HasTexCoords ? 4096 * mesh.TexCoordsScale : 0);
				w.Write(palette); w.Write((ushort)(mesh.MeshColor >= 0 ? 0 : colors.Length)); w.Write((ushort)submeshes.Count);
				w.Write(vertexColors); w.Write(color.r); w.Write(color.g); w.Write(color.b); w.Write(color.a);
				w.Write(submeshRecords); w.Write(skinVertices); w.Write(skinFrames);
				w.Write((ushort)(mesh.Skinned ? order.RigidCount : 0)); w.Write((ushort)(mesh.Skinned ? mesh.FramesCount : 0));
				w.Write((byte)(mesh.Skinned ? mesh.BoneNames.Count : 0)); w.Write((byte)0); w.Write((byte)0); w.Write((byte)0);
				w.Write(mesh.Clips.Count > 0 ? pm.FirstClip : 0u); w.Write((ushort)mesh.Clips.Count); w.Write((ushort)0);
			});
		}

		// Where Export Asset Pack last wrote a pack.
		private const string PackFilePref = "MeshExporter.PackFile";

		// Whether both Export Asset Packs write the names of the pack's ids (BuildPack), which
		// pack_viewer shows in place of ids and games don't need: off until ticked in the menu. Export
		// Asset Pack then keeps every GameObject as a node with an id too (PrefabBuilder.NamesAll).
		private const string PackNamesPref = "MeshExporter.PackNames";
		private const string PackNamesMenu = "Assets/Export Asset Packs With Names";

		[MenuItem (PackNamesMenu, true)]
		static bool TogglePackNamesValidate()
		{
			Menu.SetChecked(PackNamesMenu, EditorPrefs.GetBool(PackNamesPref, false));
			return true;
		}

		[MenuItem (PackNamesMenu, false, 33)]
		static void TogglePackNames() => EditorPrefs.SetBool(PackNamesPref, !EditorPrefs.GetBool(PackNamesPref, false));

		// The scenes selected in the Project window.
		private static List<SceneAsset> SelectedScenes() => new (Selection.GetFiltered<SceneAsset>(SelectionMode.Assets));

		[MenuItem ("Assets/Export Asset Pack...", true)]
		static bool ExportAssetPackValidate() => SelectedMeshAssets().Count > 0 || SelectedSpriteAssets().Count > 0 || SelectedScenes().Count > 0;

		// Exports the prefabs and models selected in the Project window into one asset pack, each
		// as a prefab of nodes (PrefabBuilder) named as Export Meshes names its file; the scenes
		// selected, each as a scene; and the sprites, sprite textures and sprite atlases selected
		// (CollectSprites). The ids header goes beside the app when the pack goes into an app's
		// resources/ folder, else beside the pack: <pack>_assets.h.
		[MenuItem ("Assets/Export Asset Pack...", false, 31)]
		static void ExportAssetPack() => ExportPack(false);

		[MenuItem ("Assets/Export Asset Pack (Flattened)...", true)]
		static bool ExportFlattenedAssetPackValidate() => SelectedMeshAssets().Count > 0 || SelectedSpriteAssets().Count > 0;

		// As Export Asset Pack, but each prefab and model a mesh, as Export Meshes exports it (an
		// instance at the origin), for a game without scenes. Scenes aren't exported.
		[MenuItem ("Assets/Export Asset Pack (Flattened)...", false, 32)]
		static void ExportFlattenedAssetPack() => ExportPack(true);

		private static void ExportPack(bool flatten)
		{
			var title = flatten ? "Export Asset Pack (Flattened)" : "Export Asset Pack";
			var assets = SelectedMeshAssets();
			var spriteAssets = SelectedSpriteAssets();
			var sceneAssets = flatten ? new List<SceneAsset>() : SelectedScenes();
			var selected = assets.Count + spriteAssets.Count + sceneAssets.Count;
			if (selected == 0) return;
			var last = EditorPrefs.GetString(PackFilePref, "");
			var fileName = EditorUtility.SaveFilePanel($"Export {selected} assets as an asset pack", last.Length > 0 ? Path.GetDirectoryName(last) : "",
				last.Length > 0 ? Path.GetFileNameWithoutExtension(last) : "assets", "srpack");
			if (string.IsNullOrEmpty(fileName)) return;
			EditorPrefs.SetString(PackFilePref, fileName);
			var all = new List<Object>(assets);
			all.AddRange(spriteAssets);
			all.AddRange(sceneAssets);
			EditorUserSettings.SetConfigValue(LastPackSetting, JsonUtility.ToJson(new LastPack
			{
				File = fileName,
				Flatten = flatten,
				Assets = all.ConvertAll(asset => GlobalObjectId.GetGlobalObjectIdSlow(asset).ToString())
			}));
			WritePack(title, assets, spriteAssets, sceneAssets, flatten, fileName);
		}

		// What the last Export Asset Pack was of, for Export Asset Pack Again: kept with the project's
		// user settings, as its assets are the project's.
		[System.Serializable]
		private class LastPack
		{
			public string File;
			public bool Flatten;
			public List<string> Assets;		// GlobalObjectIds, as a sprite is a part of its texture's asset.
		}
		private const string LastPackSetting = "MeshExporter.LastPack";

		[MenuItem ("Assets/Export Asset Pack Again", true)]
		static bool ExportAssetPackAgainValidate() => !string.IsNullOrEmpty(EditorUserSettings.GetConfigValue(LastPackSetting));

		// Exports the same assets as the last Export Asset Pack into the same file, whatever is selected.
		[MenuItem ("Assets/Export Asset Pack Again", false, 34)]
		static void ExportAssetPackAgain()
		{
			const string title = "Export Asset Pack Again";
			var last = JsonUtility.FromJson<LastPack>(EditorUserSettings.GetConfigValue(LastPackSetting));
			var assets = new List<GameObject>();
			var spriteAssets = new List<Object>();
			var sceneAssets = new List<SceneAsset>();
			int gone = 0;
			foreach (var text in last.Assets)
			{
				var asset = GlobalObjectId.TryParse(text, out var id) ? GlobalObjectId.GlobalObjectIdentifierToObjectSlow(id) : null;
				if (asset is GameObject prefab) { assets.Add(prefab); }
				else if (asset is SceneAsset scene) { sceneAssets.Add(scene); }
				else if (asset != null) { spriteAssets.Add(asset); }
				else { ++gone; }
			}
			if (gone > 0 || !Directory.Exists(Path.GetDirectoryName(last.File)))
			{
				var why = gone > 0 ? $"{gone} of the {last.Assets.Count} assets that {last.File} was made of are gone" : $"The folder of {last.File} is gone";
				EditorUtility.DisplayDialog(title, $"{why}: use Export Asset Pack...", "OK");
				return;
			}
			WritePack(title, assets, spriteAssets, sceneAssets, last.Flatten, last.File);
		}

		// The ids header of a pack: beside the app if the pack is in its resources/ folder, else beside the pack.
		private static string IdsFileOf(string packFile)
		{
			var folder = Path.GetDirectoryName(packFile);
			var headerFolder = Path.GetFileName(folder) == "resources" ? Path.GetDirectoryName(folder) : folder;
			return Path.Combine(headerFolder, CIdentifier(Path.GetFileNameWithoutExtension(packFile)) + "_assets.h");
		}

		// The names of a pack's assets by their ids, as its ids header has them, in lower case: none if it has no
		// header. A pack that was exported without names has them nowhere else.
		internal static Dictionary<uint, string> NamesOf(string packFile)
		{
			var names = new Dictionary<uint, string>();
			var header = IdsFileOf(packFile);
			if (!File.Exists(header)) return names;
			var prefix = CIdentifier(Path.GetFileNameWithoutExtension(packFile)).ToUpper();
			foreach (Match id in Regex.Matches(File.ReadAllText(header), $@"^#define {prefix}_(?:TEXTURE|SHEET|SPRITE|MATERIAL|MESH|CLIP|FONT|PREFAB|SCENE)_(\w+) 0x([0-9a-f]+)u\r?$", RegexOptions.Multiline))
			{
				names[System.Convert.ToUInt32(id.Groups[2].Value, 16)] = id.Groups[1].Value.ToLowerInvariant();
			}
			return names;
		}

		// Exports assets into the pack fileName and its ids header (IdsFileOf). A pack in the project's own
		// Assets folder gets its ids in C# there too, for the bindings (package/Runtime).
		private static void WritePack(string title, List<GameObject> assets, List<Object> spriteAssets, List<SceneAsset> sceneAssets, bool flatten, string fileName)
		{
			var headerName = IdsFileOf(fileName);

			var textures = new HashSet<Texture2D>();
			foreach (var asset in assets) { AddTexturesUnder(asset, textures); }
			foreach (var asset in spriteAssets)
			{
				if (asset is Sprite sprite) { textures.Add(MeshExporter.SpriteSource(sprite)); }
				else if (asset is Texture2D map) { textures.Add(map); }
			}
			foreach (var sceneAsset in sceneAssets) { AddSceneTextures(AssetDatabase.GetAssetPath(sceneAsset), textures); }
			if (!MeshExporter.ReadableTextures(title, textures)) return;

			void Progress(string what, float done)
			{
				if (EditorUtility.DisplayCancelableProgressBar(title, what, done)) { throw new System.OperationCanceledException(); }
			}
			try
			{
				var (pack, ids) = PackOf(title, assets, spriteAssets, sceneAssets, flatten, EditorPrefs.GetBool(PackNamesPref, false), Path.GetFileName(fileName), Progress);
				File.WriteAllBytes(fileName, pack);
				File.WriteAllText(headerName, ids);
				if (Path.GetFullPath(fileName).StartsWith(Path.GetFullPath(Application.dataPath) + Path.DirectorySeparatorChar))
				{
					var scriptName = Path.ChangeExtension(headerName, ".cs");
					var script = ConstantsOf(ids, CIdentifier(Path.GetFileNameWithoutExtension(fileName)));
					// Written only if it has changed, as Unity reloads the scripts for it.
					if (!File.Exists(scriptName) || File.ReadAllText(scriptName) != script) { File.WriteAllText(scriptName, script); }
					AssetDatabase.Refresh();
				}
				Debug.Log($"{title}: written into {fileName}, ids in {headerName}.");
			}
			catch (System.OperationCanceledException)
			{
				Debug.LogWarning($"{title}: cancelled; the asset pack's files are unchanged.");
			}
			catch (System.Exception e)
			{
				// Nothing is written unless every asset is.
				Debug.LogError($"The asset pack wasn't exported: {e}");
				EditorUtility.DisplayDialog(title, $"The asset pack wasn't exported, and its files are unchanged:\n\n{e.Message}", "OK");
			}
			finally
			{
				EditorUtility.ClearProgressBar();
			}
		}

		// An ids header's constants in C#: RAID_MESH_FENCE is RaidAssets.MESH_FENCE. packName is the
		// identifier that the header's prefix is in capitals.
		internal static string ConstantsOf(string ids, string packName)
		{
			var name = string.Concat(packName.Split('_').Where(word => word.Length > 0).Select(word => char.ToUpper(word[0]) + word.Substring(1)));
			var script = new StringBuilder();
			script.Append($"// The ids of the assets in {packName}.srpack, for SR.Assets.Get(), and of its nodes, for SR.Node.Find(); and the\n");
			script.Append($"// indices of its clips and bones. unity_exporter/MeshExporter.cs exported them, as {packName}_assets.h has them.\n");
			script.Append($"public static class {(char.IsDigit(name[0]) ? "_" : "")}{name}Assets\n{{\n");
			foreach (Match id in Regex.Matches(ids, $@"^#define {packName.ToUpper()}_(\w+) (\w+)$", RegexOptions.Multiline))
			{
				var value = id.Groups[2].Value;
				script.Append($"\tpublic const {(value.EndsWith("u") ? "uint" : "int")} {id.Groups[1].Value} = {value};\n");
			}
			return script.Append("}\n").ToString();
		}

		// The pack of assets, as ExportPack writes it to a file named fileName, and its ids header. It is
		// the same for the same assets in any order. ExportTest.cs calls it too, so that what it
		// makes is what the menu does. progress is given what is being exported and how far through
		// the assets it is, and may throw to stop.
		internal static (byte[] pack, string ids) PackOf(string title, List<GameObject> assets, List<Object> spriteAssets, List<SceneAsset> sceneAssets, bool flatten, bool names, string fileName, System.Action<string, float> progress)
		{
			assets = InOrder(new List<GameObject>(assets));
			spriteAssets = InOrder(new List<Object>(spriteAssets));
			sceneAssets = InOrder(new List<SceneAsset>(sceneAssets));
			var packName = CIdentifier(Path.GetFileNameWithoutExtension(fileName));
			var meshes = new List<PackMesh>();
			var prefabs = new List<PackPrefab>();
			var scenes = new List<PackScene>();
			MeshExporter.ForgetTextures();
			var preview = EditorSceneManager.NewPreviewScene();
			// The asset being exported, and how far through the assets it is.
			string exporting = "";
			float done = 0.0f;
			void Progress(string what) => progress(what, done);
			try
			{
				var sprites = CollectSprites(spriteAssets);
				var builder = new PrefabBuilder(meshes, sprites)
				{
					NamesAll = names,
					MeshStarted = name => Progress($"{exporting}: mesh '{name}', {meshes.Count + 1} in the pack")
				};
				for (int i = 0; i < assets.Count; ++i)
				{
					var asset = assets[i];
					exporting = $"{asset.name} ({i + 1} of {assets.Count + sceneAssets.Count})";
					done = (float)i / (assets.Count + sceneAssets.Count);
					Progress(exporting);
					var instance = (GameObject)PrefabUtility.InstantiatePrefab(asset, preview);
					try
					{
						var name = MeshFileName(asset.name);
						if (flatten)
						{
							instance.transform.localPosition = Vector3.zero;
							var mesh = MeshExporter.CreateSimpleMesh(instance.transform);
							if (meshes.Exists(m => m.Name == name)) { throw new System.InvalidOperationException($"two selected assets are named '{name}': rename one."); }
							meshes.Add(new PackMesh { Name = name, Mesh = mesh, Order = OrderVertices(mesh) });
						}
						else
						{
							if (prefabs.Exists(p => p.Name == name)) { throw new System.InvalidOperationException($"two selected assets are named '{name}': rename one."); }
							prefabs.Add(builder.Prefab(name, instance.transform));
						}
					}
					finally
					{
						Object.DestroyImmediate(instance);
					}
				}
				for (int i = 0; i < sceneAssets.Count; ++i)
				{
					var sceneAsset = sceneAssets[i];
					exporting = $"{sceneAsset.name} ({assets.Count + i + 1} of {assets.Count + sceneAssets.Count})";
					done = (float)(assets.Count + i) / (assets.Count + sceneAssets.Count);
					Progress(exporting);
					var name = MeshFileName(sceneAsset.name);
					if (scenes.Exists(s => s.Name == name)) { throw new System.InvalidOperationException($"two selected scenes are named '{name}': rename one."); }
					scenes.Add(ExportScene(builder, name, AssetDatabase.GetAssetPath(sceneAsset)));
				}
				// The selected prefabs, then the scenes' environments.
				var packPrefabs = new List<PackPrefab>(prefabs);
				foreach (var scene in scenes) { packPrefabs.Add(scene.Environment); }
				var (pack, ids) = BuildPack(meshes, sprites, packPrefabs, scenes, builder.NodeNames, builder.UntaggedNames, packName.ToUpper(), fileName, names);
				foreach (var p in packPrefabs)
				{
					Debug.Log($"{title}: {(p.Name != null ? $"prefab '{p.Name}'" : $"scene '{scenes.Find(s => s.Environment == p).Name}'")}: {p.Nodes.Count} nodes, the instance's group included, {p.Folded} groups folded away.");
				}
				Debug.Log($"{title}: {meshes.Count} meshes, {sprites.Count} sprites, {prefabs.Count} prefabs, {scenes.Count} scenes, {pack.Length} bytes{(names ? " with names" : "")}.");
				return (pack, ids);
			}
			finally
			{
				EditorSceneManager.ClosePreviewScene(preview);
				MeshExporter.ForgetTextures();
			}
		}

		// The pack of what is open in the editor, for the live view, as Export Asset Pack makes it of the
		// asset once it is saved: the active scene, or the root of the prefab open in Prefab Mode if that
		// isn't null. What is open isn't touched: sampling a clip marks what it moves as edited, so
		// animated GameObjects are exported from copies. meshStarted is given each mesh's name before it is
		// made, and may throw to stop. camera is the name of the one that the scene is drawn through, or null.
		internal static (byte[] pack, string camera) PackOfOpen(GameObject prefab, System.Action<string> meshStarted)
		{
			var builder = new PrefabBuilder(new List<PackMesh>(), new List<PackSprite>()) { NamesAll = EditorPrefs.GetBool(PackNamesPref, false), MeshStarted = meshStarted };
			var prefabs = new List<PackPrefab>();
			var scenes = new List<PackScene>();
			var copies = EditorSceneManager.NewPreviewScene();
			GameObject Untouched(GameObject root)
			{
				if (root.GetComponentInChildren<Animator>(true) == null && root.GetComponentInChildren<Animation>(true) == null) return root;
				var copy = Object.Instantiate(root);
				copy.name = root.name;
				UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(copy, copies);
				return copy;
			}
			MeshExporter.ForgetTextures();
			try
			{
				if (prefab != null) { prefabs.Add(builder.Prefab(MeshFileName(prefab.name), Untouched(prefab).transform)); }
				else
				{
					var scene = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
					scenes.Add(builder.Scene(scene.name.Length > 0 ? MeshFileName(scene.name) : "untitled", System.Array.ConvertAll(scene.GetRootGameObjects(), Untouched)));
					prefabs.Add(scenes[0].Environment);
				}
				var pack = BuildPack(builder.Meshes, builder.Sprites, prefabs, scenes, builder.NodeNames, builder.UntaggedNames, "OPEN", "open.srpack", builder.NamesAll).Item1;
				return (pack, scenes.Count > 0 ? scenes[0].CameraName : null);
			}
			finally
			{
				EditorSceneManager.ClosePreviewScene(copies);
				MeshExporter.ForgetTextures();
			}
		}

		// Adds the textures that an export of root and what is under it reads.
		internal static void AddTexturesUnder(GameObject root, HashSet<Texture2D> into)
		{
			foreach (var renderer in root.GetComponentsInChildren<Renderer>(true)) { MeshExporter.AddTextures(renderer, into); }
		}

		// Adds the textures an export of the scene at path may read (MeshExporter.AddTextures):
		// its renderers' if it is open, else those of the models, prefabs, materials and sprites
		// it references, which can be more than it draws, such as its skybox's.
		private static void AddSceneTextures(string path, HashSet<Texture2D> into)
		{
			var scene = UnityEngine.SceneManagement.SceneManager.GetSceneByPath(path);
			if (scene.isLoaded)
			{
				foreach (var root in scene.GetRootGameObjects()) { AddTexturesUnder(root, into); }
				return;
			}
			foreach (var dependency in AssetDatabase.GetDependencies(path, true))
			{
				var type = AssetDatabase.GetMainAssetTypeAtPath(dependency);
				if (type == typeof(Material)) { MeshExporter.AddTextures(AssetDatabase.LoadAssetAtPath<Material>(dependency), into); }
				else if (type == typeof(GameObject)) { AddTexturesUnder(AssetDatabase.LoadAssetAtPath<GameObject>(dependency), into); }
				else if (AssetImporter.GetAtPath(dependency) is TextureImporter { textureType: TextureImporterType.Sprite })
				{
					into.Add(AssetDatabase.LoadAssetAtPath<Texture2D>(dependency));
				}
			}
		}

		// A scene of the scene at path, opened beside the open ones if it isn't, and made active
		// while it is exported, for its RenderSettings: its fog and its ambient
		// light. Nothing in it is changed, and it is closed again if it was opened.
		private static PackScene ExportScene(PrefabBuilder builder, string name, string path)
		{
			var scene = UnityEngine.SceneManagement.SceneManager.GetSceneByPath(path);
			bool opened = !scene.isLoaded;
			if (opened) { scene = EditorSceneManager.OpenScene(path, OpenSceneMode.Additive); }
			var active = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
			try
			{
				UnityEngine.SceneManagement.SceneManager.SetActiveScene(scene);
				return builder.Scene(name, scene.GetRootGameObjects());
			}
			finally
			{
				UnityEngine.SceneManagement.SceneManager.SetActiveScene(active);
				if (opened) { EditorSceneManager.CloseScene(scene, true); }
			}
		}

		// Exports the mesh under root to fileName, a single header named after the file.
		private static void WriteMesh(Transform root, string fileName)
		{
			var mesh = MeshExporter.CreateSimpleMesh(root);

			// The whole file: a single header, as the fonts are. It declares the mesh,
			// <file name>_mesh, and defines it where <FILE NAME>_IMPLEMENTATION is defined. The
			// rest of the data is static there, every name after the file's, as one source file
			// can define several meshes. Callers draw it with sr_3d_draw_mesh().
			var baseName = CIdentifier(Path.GetFileNameWithoutExtension(fileName));
			var prefix = baseName.ToUpper();
			var clipNames = ClipNames(mesh);
			var boneNames = UniqueIdentifiers(mesh.BoneNames);

			var sb = new StringBuilder();
			sb.Append(DeclarationsText(baseName, mesh, clipNames, boneNames));
		
			var positionTracks = mesh.PositionTracks;
			var normalTracks = mesh.NormalTracks;
			var order = OrderVertices(mesh);
			var vertices = order.Vertices;
			var remap = order.Remap;
			var skinWeights = order.SkinWeights;
			var rigidCount = order.RigidCount;
			var stored = order.Stored;
			sb.Append($"static const int16_t {baseName}_positions[] PROGMEM = {{\n");
			for (int i = 0; i < stored.Values.Count; i += 3)
			{
				sb.Append($"    {stored.Values[i],6}, {stored.Values[i + 1],6}, {stored.Values[i + 2],6},\n");
			}
			sb.Append("};\n");

			sb.Append($"static const int8_t {baseName}_normals[] PROGMEM = {{\n");
			var restNormals = new List<Vector3>();
			foreach (var v in vertices) { restNormals.Add(normalTracks[v.normal].Frames[0]); }
			foreach (var v in restNormals)
			{
				sb.Append($"    {StoredNormal(v.x),4}, {StoredNormal(v.y),4}, {StoredNormal(v.z),4},\n");
			}
			sb.Append("};\n");
		
			if (mesh.HasTexCoords)
			{
				var texCoords = mesh.TexCoords;
				sb.Append($"static const uint16_t {baseName}_texcoords[] PROGMEM = {{\n");
				foreach (var v in vertices)
				{
					var t = texCoords[v.texCoord];
					sb.Append(mesh.TexCoordsScale > 1
						? $"    {ScaledTexCoord(t.x, mesh.TexCoordsScale)}, {ScaledTexCoord(t.y, mesh.TexCoordsScale)},\n"
						: $"    SR_3D_FLOAT_TO_TEXCOORD({t.x}), SR_3D_FLOAT_TO_TEXCOORD({t.y}),\n");
				}
				sb.Append("};\n");
			}

			// A palette, unless the mesh has one colour, and an index into it for each vertex if
			// a submesh takes its colours from its vertices.
			var colors = mesh.Colors;
			if (mesh.MeshColor < 0)
			{
				sb.Append($"static const uint8_t {baseName}_colors[] PROGMEM = {{\n");
				foreach (var c in colors)
				{
					sb.Append($"    {c.r}, {c.g}, {c.b}, {c.a},\n");
				}
				sb.Append("};\n");
				if (mesh.HasVertexColors)
				{
					sb.Append($"static const uint8_t {baseName}_vertex_colors[] PROGMEM = {{\n");
					for (int i = 0; i < vertices.Count; i += 16)
					{
						sb.Append("   ");
						for (int k = i; k < i + 16 && k < vertices.Count; ++k) sb.Append($" {System.Math.Max(vertices[k].color, 0)},");
						sb.Append("\n");
					}
					sb.Append("};\n");
				}
			}
		
			var seenTextures = new HashSet<MeshExporter.SimpleTexture>();
			var seenMaterials = new HashSet<MeshExporter.SimpleMaterial>();
		
			foreach (var submesh in mesh.Submeshes)
			{
				var material = submesh.Material;
				if (material == null) continue;
			
				seenMaterials.Add(material);
				if (material.DiffuseMap != null)
				{
					seenTextures.Add(material.DiffuseMap);
				}
			
				var name = $"{baseName}_{submesh.Material.Name}";
			
				sb.Append($"static const uint16_t {name}_strips[] PROGMEM = {{\n");
				for (int i = 0, j = 0; i < submesh.Strips.Count;)
				{
					// One strip per line, wrapped every 16 vertices
					var length = submesh.StripLengths[j];
					for (int k = 0; k < length; ++k)
					{
						if (k % 16 == 0) sb.Append(k == 0 ? "   " : "\n   ");
						sb.Append($" {remap[submesh.Strips[i + k]]},");
					}
					sb.Append("\n");
					i += length;
					++j;
				}
				sb.Append("};\n");

				sb.Append($"static const uint16_t {name}_strip_lengths[] PROGMEM = {{\n");
				foreach (var length in submesh.StripLengths)
				{
					sb.Append($"    {length},\n");
				}
				sb.Append("};\n");

				if (submesh.TriangleColors != null)
				{
					sb.Append($"static const uint8_t {name}_triangle_colors[] PROGMEM = {{\n");
					for (int i = 0; i < submesh.TriangleColors.Count; i += 16)
					{
						sb.Append("   ");
						for (int k = i; k < i + 16 && k < submesh.TriangleColors.Count; ++k) sb.Append($" {submesh.TriangleColors[k]},");
						sb.Append("\n");
					}
					sb.Append("};\n");
				}
			}
		
			foreach (var texture in seenTextures)
			{
				var name = $"{baseName}_{texture.Name}";
				var w = texture.Width;
				var h =texture .Height;
				sb.Append($"#define {name}_pixmap_width {w}\n");
				sb.Append($"#define {name}_pixmap_height {h}\n");
				var blended = Blended(texture);
				sb.Append($"static const {(blended ? "sr_alpha_texel_t" : "sr_pixel_t")} {name}_pixmap[] PROGMEM = {{\n");
				int levelWidth = w;
				foreach (var p in Levels(texture))
				{
					if (p != texture.Pixels) { sb.Append($"    // {levelWidth} x {p.Length / levelWidth}\n"); }
					for (int i = 0; i < p.Length; ++i)
					{
						Color32 c = p[i];
						if (i % levelWidth == 0) { sb.Append("   "); }
						if (blended) { sb.Append($" sr_alpha_texel({c.r}, {c.g}, {c.b}, {c.a}),"); }
						else sb.Append(c.a == 255
							? $" sr_pixel(0x{c.a:x2}{c.r:x2}{c.g:x2}{c.b:x2}),"
							: " SR_PIXEL_MAGENTA,");
						if (i % levelWidth == levelWidth - 1) { sb.Append("\n"); }
					}
					levelWidth = Mathf.Max(levelWidth / 2, 1);
				}
				sb.Append("};\n");
					
				// Designated initialisers throughout, so that a field added to a structure breaks
				// no exported mesh. The backbuffer's other fields (its allocators and the
				// library's own) stay zero.
				sb.Append($"static const sr_backbuffer_t {name}_backbuffer PROGMEM = {{\n");
				sb.Append($"    .buffer = (uint8_t *){name}_pixmap,\n");
				sb.Append($"    .width = {name}_pixmap_width,\n");
				sb.Append($"    .height = {name}_pixmap_height,\n");
				sb.Append($"    .pitch = {name}_pixmap_width * sizeof(*{name}_pixmap),\n");
				sb.Append("    .scissor_x0 = 0,\n");
				sb.Append("    .scissor_y0 = 0,\n");
				sb.Append($"    .scissor_x1 = {name}_pixmap_width - 1,\n");
				sb.Append($"    .scissor_y1 = {name}_pixmap_height - 1,\n");
				// Keyed only with pixels that aren't opaque, which are the key: as the pack's texture.
				if (blended) { sb.Append("    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external | sr_backbuffer_type_alpha),\n"); }
				else if (Keyed(texture))
				{
					sb.Append("    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external | sr_backbuffer_type_keyed),\n");
					sb.Append("    .key = SR_PIXEL_MAGENTA,\n");
				}
				else
				{
					sb.Append("    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),\n");
				}
				if (texture.Mipmaps.Count > 0) { sb.Append($"    .mipmaps_count = {texture.Mipmaps.Count},\n"); }
				sb.Append("};\n");
			}

			foreach (var material in seenMaterials)
			{
				var e = material.Emissive;
				var d = material.Diffuse;
				var s = material.Specular;
				var textureName = material.DiffuseMap != null ?  $"&{baseName}_{material.DiffuseMap.Name}_backbuffer" : "NULL";
				sb.Append($"static const sr_3d_material_t {baseName}_{material.Name} PROGMEM = {{\n");
				sb.Append($"    .emissive = {{ SR_FLOAT_TO_FIXED({e.x}), SR_FLOAT_TO_FIXED({e.y}), SR_FLOAT_TO_FIXED({e.z}) }},\n");
				sb.Append($"    .diffuse = {{ SR_FLOAT_TO_FIXED({d.x}), SR_FLOAT_TO_FIXED({d.y}), SR_FLOAT_TO_FIXED({d.z}) }},\n");
				sb.Append($"    .specular = {{ SR_FLOAT_TO_FIXED({s.x}), SR_FLOAT_TO_FIXED({s.y}), SR_FLOAT_TO_FIXED({s.z}) }},\n");
				sb.Append($"    .shininess = SR_FLOAT_TO_FIXED({material.Shininess}),\n");
				var transparency = MeshExporter.TransparencyOf(material, material.Alpha);
				if (transparency > 0.0f) { sb.Append($"    .transparency = SR_FLOAT_TO_FIXED({transparency}),\n"); }
				sb.Append($"    .diffuse_map = {textureName},\n");
				// As its shader blends and writes depth (SR_3D_DEPTH_TEST_OFF / SR_3D_COLOR_WRITE_OFF to change it by hand)
				var compositing = new List<string>();
				if ((material.Compositing & MeshExporter.DepthWriteOff) != 0) { compositing.Add("SR_3D_DEPTH_WRITE_OFF"); }
				if ((material.Compositing & MeshExporter.BlendAdd) != 0) { compositing.Add("SR_3D_BLEND_ADD"); }
				sb.Append($"    .compositing = {(compositing.Count > 0 ? string.Join(" | ", compositing) : "0")},\n");
				// SR_3D_TEXTURE_REPLACE to change it by hand
				sb.Append("    .texture_blend = SR_3D_TEXTURE_MODULATE,\n");
				// Clamped, but along an axis that the material's tiling or the mesh's coordinates repeat
				// (SR_3D_TEXTURE_REPEAT_U / SR_3D_TEXTURE_REPEAT_V to change it by hand)
				var repeat = new List<string>();
				if (material.Repeats[0]) { repeat.Add("SR_3D_TEXTURE_REPEAT_U"); }
				if (material.Repeats[1]) { repeat.Add("SR_3D_TEXTURE_REPEAT_V"); }
				sb.Append($"    .texture_wrap = {(repeat.Count > 0 ? string.Join(" | ", repeat) : "0")},\n");
				// Lit per vertex (SR_3D_SHADE_FLAT to change it by hand)
				sb.Append("    .shading = SR_3D_SHADE_SMOOTH,\n");
				// The faces its shader culls
				sb.Append($"    .culling = {new[] { "SR_3D_CULL_BACK", "SR_3D_CULL_FRONT", "SR_3D_CULL_NONE" }[material.Culling]},\n");
				// Corrected, unless the material's name is tagged AffineTexturesTag
				sb.Append(material.AffineTextures ? "    .perspective = SR_3D_PERSPECTIVE_AFFINE,\n" : "    .perspective = SR_3D_PERSPECTIVE_CORRECT,\n");
				// Its render queue less its queue's base (RenderQueueLayer)
				if (material.Layer != 0) { sb.Append($"    .layer = {material.Layer},\n"); }
				// Its texture's tiling and offset (SetTiling)
				var scale = material.TexCoordScale;
				var offset = material.TexCoordOffset;
				if (scale[0] != 0 || scale[1] != 0) { sb.Append($"    .texcoord_scale = {{ {FixedText(scale[0])}, {FixedText(scale[1])} }},\n"); }
				if (offset[0] != 0 || offset[1] != 0) { sb.Append($"    .texcoord_offset = {{ {FixedText(offset[0])}, {FixedText(offset[1])} }},\n"); }
				sb.Append("};\n");
			}

			sb.Append($"static const sr_3d_submesh_t {baseName}_submeshes[] PROGMEM = {{\n");
			foreach (var submesh in mesh.Submeshes)
			{
				var material = submesh.Material;
				if (material == null) continue;
			
				var name = $"{baseName}_{submesh.Material.Name}";
				sb.Append("    {\n");
				sb.Append($"        .strips = {name}_strips, .strips_count = sizeof({name}_strips) / sizeof(*{name}_strips),\n");
				sb.Append($"        .strip_lengths = {name}_strip_lengths, .strip_lengths_count = sizeof({name}_strip_lengths) / sizeof(*{name}_strip_lengths),\n");
				if (submesh.TriangleColors != null) sb.Append($"        .triangle_colors = {name}_triangle_colors,\n");
				sb.Append($"        .material = &{name},\n");
				sb.Append("    },\n");
			}
			sb.Append("};\n");
		
			var animated = mesh.Clips.Count > 0;
			if (animated)
			{
				for (int c = 0; c < mesh.Clips.Count; ++c)
				{
					var clip = mesh.Clips[c];
					if (clip.EvenlySpaced) continue;
					sb.Append($"static const sr_fixed_t {baseName}_{clipNames[c]}_frame_times[] PROGMEM = {{\n   ");
					foreach (var time in clip.FrameTimes) { sb.Append($" {FixedText(FixedFromFloat(time))},"); }
					if (clip.Loops) { sb.Append($" {FixedText(FixedFromFloat(clip.Duration))},"); }
					sb.Append("\n};\n");
				}

				sb.Append(SkinText(baseName, mesh, stored, vertices, skinWeights, rigidCount));
				sb.Append($"static const sr_3d_animation_clip_t {baseName}_clips[] PROGMEM = {{\n");
				for (int c = 0; c < mesh.Clips.Count; ++c)
				{
					var clip = mesh.Clips[c];
					var times = clip.EvenlySpaced ? "NULL" : $"{baseName}_{clipNames[c]}_frame_times";
					var rate = clip.EvenlySpaced ? FixedText(FixedFromFloat(clip.FramesPerSecond)) : "0";
					sb.Append($"    // {clip.Name}: {clip.Duration.ToString("0.###", System.Globalization.CultureInfo.InvariantCulture)} s, {clip.FrameTimes.Count} of {clip.SampledCount} key frames{(clip.Loops ? ", looping" : "")}\n");
					sb.Append($"    {{ .frame_times = {times}, .frames_per_second = {rate}, .first_frame = {clip.FirstFrame}, .frames_count = {clip.FrameTimes.Count}, .loops = {(clip.Loops ? "true" : "false")} }},\n");
				}
				sb.Append("};\n");
			}

			sb.Append($"const sr_3d_mesh_t {baseName}_mesh PROGMEM = {{\n");
			sb.Append($"    .positions = {baseName}_positions, .vertices_count = sizeof({baseName}_positions) / sizeof(*{baseName}_positions) / 3,\n");
			sb.Append($"    .positions_range_log2 = {stored.RangeLog2}, .positions_center = {{ {FixedText(stored.Center[0])}, {FixedText(stored.Center[1])}, {FixedText(stored.Center[2])} }},\n");
			sb.Append(ExtentsText(mesh.Skinned ? SkinExtents(mesh, stored, vertices, positionTracks) : Extents(stored)));
			sb.Append($"    .normals = {baseName}_normals,\n");
			if (mesh.Skinned) { sb.Append($"    .skin = &{baseName}_skin,\n"); }
			if (animated) { sb.Append($"    .clips = {baseName}_clips, .clips_count = sizeof({baseName}_clips) / sizeof(*{baseName}_clips),\n"); }
			if (mesh.HasTexCoords)
			{
				sb.Append($"    .texcoords0 = {baseName}_texcoords,\n");
				// The texture coordinates span 0 to this (FitTexCoords)
				sb.Append($"    .texcoords0_scale = {(mesh.TexCoordsScale > 1 ? $"SR_INT32_TO_FIXED({mesh.TexCoordsScale})" : "SR_FIXED_1")},\n");
			}
			if (mesh.MeshColor >= 0)
			{
				var c = colors[mesh.MeshColor];
				sb.Append($"    .color = {{ {c.r}, {c.g}, {c.b}, {c.a} }},\n");
			}
			else
			{
				sb.Append($"    .colors = {baseName}_colors, .colors_count = sizeof({baseName}_colors) / sizeof(*{baseName}_colors) / 4,\n");
				if (mesh.HasVertexColors) sb.Append($"    .vertex_colors = {baseName}_vertex_colors,\n");
			}
			sb.Append($"    .submeshes = {baseName}_submeshes, .submeshes_count = sizeof({baseName}_submeshes) / sizeof(*{baseName}_submeshes),\n");
			sb.Append("};\n");
			sb.Append("\n");
			sb.Append($"#endif // {prefix}_IMPLEMENTATION\n");
 
			using (StreamWriter sw = new StreamWriter(fileName)) 
			{
				sw.Write(sb);
			}
		
			Debug.Log($"Exported Mesh: {mesh.Name}, with the exporter in {Checkout() ?? "no checkout"}");
		}
	}
}