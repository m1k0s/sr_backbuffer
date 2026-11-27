using System.Collections.Generic;
using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;

namespace Editor
{
	public static class MeshExporter
	{
		private static readonly Dictionary<int, int> VertexLookup = new ();
		private static readonly Dictionary<int, int> NormalLookup = new ();
		private static readonly Dictionary<Material, SimpleMaterial> MaterialPool = new ();
		private static readonly Dictionary<Texture2D, SimpleTexture> TexturePool = new ();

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

		public class SimpleTexture
		{
			public string Name;
			public int Width;
			public int Height;
			public Color32[] Pixels;
		}

		public class SimpleMaterial
		{
			public string Name;
			public Vector3 Ambient = new (0.0f, 0.0f, 0.0f);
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
		}

		public class SimpleMesh
		{
			public string Name;
		
			internal readonly Dictionary<Vector3, int> VertexPool = new ();
			internal readonly Dictionary<Vector3, int> NormalPool = new ();
			internal readonly Dictionary<Vector2, int> TexCoordPool = new ();
			internal readonly Dictionary<Color32, int> ColorPool = new ();

			public IReadOnlyCollection<Vector3> Vertices => VertexPool.Keys;
			public IReadOnlyCollection<Vector3> Normals => NormalPool.Keys;
			public IReadOnlyCollection<Vector2> TexCoords => TexCoordPool.Keys;
			public IReadOnlyCollection<Color32> Colors => ColorPool.Keys;
		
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
				public readonly List<Vertex> Strips = new ();
				public readonly List<int> StripLengths = new ();
				public SimpleMaterial Material;
			}
	
			public readonly List<Submesh> Submeshes = new ();
		}
 
		private static void Reset()
		{
			VertexLookup.Clear();
			NormalLookup.Clear();
		
			MaterialPool.Clear();
			TexturePool.Clear();
		}

		public static SimpleTexture CreateSimpleTexture(Texture texture)
		{
			if (texture)
			{
				if (texture.isReadable)
				{
					var map = texture as Texture2D;

					if (map != null)
					{
						if (!TexturePool.TryGetValue(map, out var simpleTexture))
						{
							simpleTexture = new SimpleTexture
							{
								Name = map.name.ToLower().Replace(" ", "_").Replace("-", "_"),
								Width = map.width,
								Height = map.height,
								Pixels = map.GetPixels32()
							};
							TexturePool.Add(map, simpleTexture);
						}
					
						return simpleTexture;
					}
			
					Debug.LogWarning($"Texture '{texture.name}' is not Texture2D.");
				}
			
				Debug.LogWarning($"Texture '{texture.name}' is not readable.");
			}

			return null;
		}
	
		public static SimpleMaterial CreateSimpleMaterial(Material material)
		{
			if (material != null)
			{
				if (!MaterialPool.TryGetValue(material, out var simpleMaterial))
				{
					var ambientSkyColor = RenderSettings.ambientSkyColor;
					var bakeVertexColors = material.name.Contains(BakeVertexColorsTag);
					var affineTextures = material.name.Contains(AffineTexturesTag);
					var name = material.name.Replace(BakeVertexColorsTag, "").Replace(AffineTexturesTag, "").Trim();

					simpleMaterial = new SimpleMaterial()
					{
						Name = name.ToLower().Replace(" ", "_").Replace("-", "_"),
						Ambient = new Vector3(ambientSkyColor.r, ambientSkyColor.g, ambientSkyColor.b),
						AffineTextures = affineTextures
					};
					MaterialPool.Add(material, simpleMaterial);
				
					foreach (var prop in material.GetPropertyNames(MaterialPropertyType.Vector))
					{
						if (prop == "_Color" || prop == "_TintColor")
						{
							var c =  material.GetColor(prop);
							simpleMaterial.Diffuse = new Vector3(c.r, c.g, c.b);
							simpleMaterial.Alpha = c.a;
						}
						else if (prop == "_SpecColor")
						{
							var c =  material.GetColor(prop);
							simpleMaterial.Specular = new Vector3(c.r, c.g, c.b);
						}
						else if (prop == "_EmissionColor")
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
				
					foreach (var prop in material.GetPropertyNames(MaterialPropertyType.Texture))
					{
						if (prop == "_MainTex")
						{
							simpleMaterial.DiffuseMap = CreateSimpleTexture(material.GetTexture(prop));
						}
					}

					if (bakeVertexColors)
					{
						// The texture becomes vertex colours, so it is not exported as a map.
						simpleMaterial.VertexColorSource = simpleMaterial.DiffuseMap;
						simpleMaterial.DiffuseMap = null;
						if (simpleMaterial.VertexColorSource == null)
						{
							Debug.LogWarning($"Material '{material.name}' has no readable diffuse map to bake into vertex colours.");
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
		private static Vector3 ToRightHanded(Vector3 v)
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

		// Point-samples the texel under uv (v = 0 is the bottom row, as in GetPixels32).
		private static Color32 SampleTexel(SimpleTexture texture, Vector2 uv)
		{
			int x = Mathf.Clamp(Mathf.FloorToInt(uv.x * texture.Width), 0, texture.Width - 1);
			int y = Mathf.Clamp(Mathf.FloorToInt(uv.y * texture.Height), 0, texture.Height - 1);
			return texture.Pixels[y * texture.Width + x];
		}

		private static void AddSimpleMesh(MeshFilter mf, Transform t, SimpleMesh mesh)
		{
			Mesh m = mf.sharedMesh;
			if (m == null) return;

			// Unity is left-handed (it mirrors z when it imports a right-handed model) and its
			// front faces are clockwise. sr_backbuffer's mesh_3d is right-handed and y-up, as
			// in OpenGL, with counter-clockwise front faces, so mirror z back (positions and
			// normals) and reverse each triangle (see the triangle loop below).
			int vertexLookupStartIndex = VertexLookup.Count;
			var vertices = m.vertices;
			{
				for (int index = 0; index < vertices.Length; ++index)
				{
					var v = ToRightHanded(t.TransformPoint(vertices[index]));
					if (mesh.VertexPool.TryGetValue(v, out var lookup))
					{
						VertexLookup.Add(index + vertexLookupStartIndex, lookup);
					}
					else
					{
						int next = mesh.VertexPool.Count;
						VertexLookup.Add(index + vertexLookupStartIndex, next);
						mesh.VertexPool.Add(v, next);
					}
				}
			}
		
			int normalLookupStartIndex = NormalLookup.Count;
			var normals = m.normals;
			if (normals != null && normals.Length > 0)
			{
				Debug.Assert(normals.Length == vertices.Length);
				for (int index = 0; index < vertices.Length; ++index)
				{
					var v = ToRightHanded(t.TransformDirection(normals[index]));
					if (mesh.NormalPool.TryGetValue(v, out var lookup))
					{
						NormalLookup.Add(index + normalLookupStartIndex, lookup);
					}
					else
					{
						int next = mesh.NormalPool.Count;
						NormalLookup.Add(index + normalLookupStartIndex, next);
						mesh.NormalPool.Add(v, next);
					}
				}
			}
			else
			{
				var v = ToRightHanded(t.TransformDirection(Vector3.forward));
				if (mesh.NormalPool.TryGetValue(v, out var lookup))
				{
					for (int index = 0; index < vertices.Length; ++index)
					{
						NormalLookup.Add(index + normalLookupStartIndex, lookup);
					}
				}
				else
				{
					int next = mesh.NormalPool.Count;
					mesh.NormalPool.Add(v, next);
					for (int index = 0; index < vertices.Length; ++index)
					{
						NormalLookup.Add(index + normalLookupStartIndex, next);
					}
				}
			}
		
			// Texcoords and colours are pooled as triangles use them (below), rather than for every
			// vertex up front, so any that a baked material replaces are left out of the export.
			var texCoords = m.uv;
			bool hasTexCoords = texCoords != null && texCoords.Length > 0;
			Debug.Assert(!hasTexCoords || texCoords.Length == vertices.Length);
			var colors = m.colors32;
			bool hasColors = colors != null && colors.Length > 0;
			Debug.Assert(!hasColors || colors.Length == vertices.Length);
			var white = new Color32(255, 255, 255, 255);
		
			Material[] materials = mf.GetComponent<Renderer>().sharedMaterials;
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
				bool bake = bakeSource != null && hasTexCoords;
				if (bakeSource != null && !bake)
				{
					Debug.LogWarning($"Mesh '{m.name}' has no UVs to bake material '{materials[index].name}' into vertex colours.");
				}
				// Baked triangles have no map to sample, so they all share one placeholder texcoord.
				int bakedTexCoord = bake ? Intern(mesh.TexCoordPool, Vector2.zero) : 0;

				int[] triangles = m.GetTriangles(index);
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
						bakedColor = Intern(mesh.ColorPool, SampleTexel(bakeSource, centroid));
					}

					for (int k = 0; k < 3; ++k)
					{
						int local = triangles[i + order[k]];
						int tri = local + vertexLookupStartIndex;
						corners[k] = new SimpleMesh.Submesh.Vertex
						{
							vertex = VertexLookup[tri],
							normal = NormalLookup[tri],
							texCoord = bake ? bakedTexCoord : Intern(mesh.TexCoordPool, hasTexCoords ? texCoords[local] : Vector2.zero),
							color = bake ? bakedColor : Intern(mesh.ColorPool, hasColors ? colors[local] : white)
						};
					}
					s.Triangles.Add((corners[0], corners[1], corners[2]));
				}
			}
		}

		private static void BuildStrips(SimpleMesh mesh)
		{
			foreach (var s in mesh.Submeshes)
			{
				var strips = TriangleStripper.Strip(s.Triangles);
				var error = TriangleStripper.Verify(s.Triangles, strips);
				if (error != null)
				{
					Debug.LogError($"Stripping submesh '{s.Material.Name}' went wrong ({error}); exporting its triangles unstripped.");
					strips = s.Triangles.ConvertAll(t => new List<SimpleMesh.Submesh.Vertex> { t.Item1, t.Item2, t.Item3 });
				}

				s.Strips.Clear();
				s.StripLengths.Clear();
				foreach (var strip in strips)
				{
					s.Strips.AddRange(strip);
					s.StripLengths.Add(strip.Count);
				}

				Debug.Log($"Submesh '{s.Material.Name}': {s.Triangles.Count} triangles in {strips.Count} strips of {s.Strips.Count} vertices (was {s.Triangles.Count * 3}).");
			}
		}

		private static void ProcessTransform(Transform t, SimpleMesh mesh)
		{
			var mf = t.GetComponent<MeshFilter>();
			if (mf != null)
			{
				AddSimpleMesh(mf, t, mesh);
			}
 
			for(int i = 0; i < t.childCount; i++)
			{
				ProcessTransform(t.GetChild(i), mesh);
			}
		}
	
		public static SimpleMesh CreateSimpleMesh(Transform t)
		{
			SimpleMesh mesh = new SimpleMesh
			{
				Name = t.name.ToLower().Replace(" ", "_").Replace("-", "_")
			};

			Reset();
			ProcessTransform(t, mesh);
			Reset();
			BuildStrips(mesh);
		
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

		// What SR_FLOAT_TO_FIXED makes of a float written as it is in the positions: the number
		// the C compiler reads, times 4096 (1 << SR_FIXED_SHIFT), truncated.
		private static long Fixed(float value)
		{
			return (long)(double.Parse($"{value}") * 4096.0);
		}

		// A fixed-point number k / 4096 written so that SR_FLOAT_TO_FIXED gives k back exactly.
		private static string FixedText(long k)
		{
			return "SR_FLOAT_TO_FIXED(" + (k / 4096.0).ToString("R", System.Globalization.CultureInfo.InvariantCulture) + ")";
		}

		// The mesh's bounding box (sr_3d_mesh_t::bounds_centre and bounds_extents), as sr_3d_mesh_compute_bounds()
		// works it out from the positions as written: the centre rounded down between each
		// axis's minimum and maximum, the extent from it to the maximum.
		private static string BoundsText(IReadOnlyCollection<Vector3> vertices)
		{
			var min = new long[3];
			var max = new long[3];
			var first = true;
			foreach (var v in vertices)
			{
				long[] p = { Fixed(v.x), Fixed(v.y), Fixed(v.z) };
				for (int axis = 0; axis < 3; ++axis)
				{
					if (first || p[axis] < min[axis]) { min[axis] = p[axis]; }
					if (first || p[axis] > max[axis]) { max[axis] = p[axis]; }
				}
				first = false;
			}
			var centre = new long[3];
			var extents = new long[3];
			for (int axis = 0; axis < 3; ++axis)
			{
				centre[axis] = (long)System.Math.Floor((min[axis] + max[axis]) / 2.0);
				extents[axis] = max[axis] - centre[axis];
			}
			return $"        .bounds_centre = {{ {FixedText(centre[0])}, {FixedText(centre[1])}, {FixedText(centre[2])} }},\n" +
				$"        .bounds_extents = {{ {FixedText(extents[0])}, {FixedText(extents[1])}, {FixedText(extents[2])} }},\n";
		}

		[MenuItem ("File/Export/Export Mesh")]
		static void Export()
		{
			if (Selection.gameObjects.Length == 0)
			{
				Debug.LogWarning("Nothing selected.");
				return;
			}
 
			var meshName = Selection.gameObjects[0].name.ToLower().Replace(" ", "_").Replace("-", "_");
			var fileName = EditorUtility.SaveFilePanel("Export .c file", "", meshName, "c");
			if (string.IsNullOrEmpty(fileName)) return;
 
			var mesh = MeshExporter.CreateSimpleMesh(Selection.gameObjects[0].transform);

			// The whole file: one function, <file name>_mesh(), which returns the mesh, with
			// all of its data static inside it. Callers draw it with sr_3d_draw_mesh().
			var functionName = CIdentifier(Path.GetFileNameWithoutExtension(fileName)) + "_mesh";

			var sb = new StringBuilder();
			sb.Append("#include \"sr_3d.h\"\n");
			sb.Append("\n");
			sb.Append("// The mesh, as exported by mesh_3d_unity_exporter/MeshExporter.cs.\n");
			sb.Append($"const sr_3d_mesh_t* {functionName}(void)\n");
			sb.Append("{\n");
		
			sb.Append("    static const sr_fixed_t positions[] PROGMEM = {\n");
			foreach (var v in mesh.Vertices)
			{
				sb.Append($"        SR_FLOAT_TO_FIXED({v.x}), SR_FLOAT_TO_FIXED({v.y}), SR_FLOAT_TO_FIXED({v.z}),\n");
			}
			sb.Append("    };\n");
		
			sb.Append("    static const sr_fixed_t normals[] PROGMEM = {\n");
			foreach (var v in mesh.Normals)
			{
				sb.Append($"        SR_FLOAT_TO_FIXED({v.x}), SR_FLOAT_TO_FIXED({v.y}), SR_FLOAT_TO_FIXED({v.z}),\n");
			}
			sb.Append("    };\n");
		
			sb.Append("    static const uint16_t texcoords[] PROGMEM = {\n");
			foreach (var v in mesh.TexCoords)
			{
				sb.Append($"        SR_3D_FLOAT_TO_TEXCOORD({v.x}), SR_3D_FLOAT_TO_TEXCOORD({v.y}),\n");
			}
			sb.Append("    };\n");
		
			sb.Append("    static const uint8_t colors[] PROGMEM = {\n");
			foreach (var c in mesh.Colors)
			{
				sb.Append($"        {c.r}, {c.g}, {c.b}, {c.a},\n");
			}
			sb.Append("    };\n");
		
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
			
				var name = submesh.Material.Name;
			
				sb.Append($"    static const sr_3d_vertex_t {name}_strips[] PROGMEM = {{\n");
				for (int i = 0, j = 0; i < submesh.Strips.Count;)
				{
					// One strip per line, wrapped every 8 vertices
					var length = submesh.StripLengths[j];
					for (int k = 0; k < length; ++k)
					{
						if (k % 8 == 0) sb.Append(k == 0 ? "       " : "\n       ");
						var v = submesh.Strips[i + k];
						sb.Append($" {{ {v.vertex}, {v.normal}, {v.texCoord}, {v.color} }},");
					}
					sb.Append("\n");
					i += length;
					++j;
				}
				sb.Append("    };\n");
			
				sb.Append($"    static const uint16_t {name}_strip_lengths[] PROGMEM = {{\n");
				foreach (var length in submesh.StripLengths)
				{
					sb.Append($"        {length},\n");
				}
				sb.Append("    };\n");
			}
		
			foreach (var texture in seenTextures)
			{
				var name = texture.Name;
				var w = texture.Width;
				var h =texture .Height;
				var p =texture .Pixels;
				sb.Append($"    #define {name}_pixmap_width {w}\n");
				sb.Append($"    #define {name}_pixmap_height {h}\n");
				sb.Append($"    static const sr_pixel_t {name}_pixmap[] PROGMEM = {{\n");
				for (int y = 0; y < h; ++y)
				{
					sb.Append("       ");
					for (int x = 0; x < w; ++x)
					{
						Color32 c = p[y * w + x];
						sb.Append(c.a == 255
							? $" sr_pixel(0x{c.a:x2}{c.r:x2}{c.g:x2}{c.b:x2}),"
							: " SR_PIXEL_MAGENTA,");
					}
					sb.Append("\n");
				}
				sb.Append("    };\n");
					
				// Designated initialisers throughout, so that a field added to a structure breaks
				// no exported mesh. The backbuffer's other fields (its allocators and the
				// library's own) stay zero.
				sb.Append($"    static const sr_backbuffer_t {name}_backbuffer PROGMEM = {{\n");
				sb.Append($"        .buffer = (uint8_t *){name}_pixmap,\n");
				sb.Append($"        .width = {name}_pixmap_width,\n");
				sb.Append($"        .height = {name}_pixmap_height,\n");
				sb.Append($"        .pitch = {name}_pixmap_width * sizeof(*{name}_pixmap),\n");
				sb.Append("        .scissor_x0 = 0,\n");
				sb.Append("        .scissor_y0 = 0,\n");
				sb.Append($"        .scissor_x1 = {name}_pixmap_width - 1,\n");
				sb.Append($"        .scissor_y1 = {name}_pixmap_height - 1,\n");
				sb.Append("        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),\n");
				sb.Append("        .transparent = SR_PIXEL_MAGENTA,\n");
				sb.Append("    };\n");
			}

			foreach (var material in seenMaterials)
			{
				var a = material.Ambient;
				var d = material.Diffuse;
				var s = material.Specular;
				var textureName = material.DiffuseMap != null ?  $"&{material.DiffuseMap.Name}_backbuffer" : "NULL";
				sb.Append($"    static const sr_3d_material_t {material.Name} PROGMEM = {{\n");
				sb.Append($"        .ambient = {{ SR_FLOAT_TO_FIXED({a.x}), SR_FLOAT_TO_FIXED({a.y}), SR_FLOAT_TO_FIXED({a.z}) }},\n");
				sb.Append($"        .diffuse = {{ SR_FLOAT_TO_FIXED({d.x}), SR_FLOAT_TO_FIXED({d.y}), SR_FLOAT_TO_FIXED({d.z}) }},\n");
				sb.Append($"        .specular = {{ SR_FLOAT_TO_FIXED({s.x}), SR_FLOAT_TO_FIXED({s.y}), SR_FLOAT_TO_FIXED({s.z}) }},\n");
				sb.Append($"        .shininess = SR_FLOAT_TO_FIXED({material.Shininess}),\n");
				sb.Append($"        .alpha = SR_FLOAT_TO_FIXED({material.Alpha}),\n");
				sb.Append($"        .diffuse_map = {textureName},\n");
				// Depth test and write (SR_3D_DEPTH_TEST_OFF / SR_3D_DEPTH_WRITE_OFF to change it by hand)
				sb.Append("        .depth_mode = 0,\n");
				// SR_3D_TEXTURE_REPLACE to change it by hand
				sb.Append("        .texture_blend = SR_3D_TEXTURE_MODULATE,\n");
				// Clamp both axes (SR_3D_TEXTURE_REPEAT_U / SR_3D_TEXTURE_REPEAT_V to change it by hand)
				sb.Append("        .texture_wrap = 0,\n");
				// Lit per vertex (SR_3D_SHADE_FLAT to change it by hand)
				sb.Append("        .shading = SR_3D_SHADE_SMOOTH,\n");
				// Front faces only (SR_3D_CULL_FRONT / SR_3D_CULL_NONE to change it by hand)
				sb.Append("        .culling = SR_3D_CULL_BACK,\n");
				// Corrected, unless the material's name is tagged AffineTexturesTag
				sb.Append(material.AffineTextures ? "        .perspective = SR_3D_PERSPECTIVE_AFFINE,\n" : "        .perspective = SR_3D_PERSPECTIVE_CORRECT,\n");
				sb.Append("    };\n");
			}

			sb.Append("    static const sr_3d_submesh_t submeshes[] PROGMEM = {\n");
			foreach (var submesh in mesh.Submeshes)
			{
				var material = submesh.Material;
				if (material == null) continue;
			
				var name = submesh.Material.Name;
				sb.Append("        {\n");
				sb.Append($"            .strips = {name}_strips, .strips_count = sizeof({name}_strips) / sizeof(*{name}_strips),\n");
				sb.Append($"            .strip_lengths = {name}_strip_lengths, .strip_lengths_count = sizeof({name}_strip_lengths) / sizeof(*{name}_strip_lengths),\n");
				sb.Append($"            .material = &{name},\n");
				sb.Append("        },\n");
			}
			sb.Append("    };\n");
		
			sb.Append($"    static const sr_3d_mesh_t {mesh.Name} PROGMEM = {{\n");
			sb.Append("        .positions = positions, .positions_count = sizeof(positions) / sizeof(*positions),\n");
			sb.Append("        .normals = normals, .normals_count = sizeof(normals) / sizeof(*normals),\n");
			sb.Append("        .texcoords0 = texcoords, .texcoords0_count = sizeof(texcoords) / sizeof(*texcoords),\n");
			// The texture coordinates span 0 to 1
			sb.Append("        .texcoords0_scale = SR_FIXED_1,\n");
			sb.Append("        .colors = colors, .colors_count = sizeof(colors) / sizeof(*colors),\n");
			sb.Append("        .submeshes = submeshes, .submeshes_count = sizeof(submeshes) / sizeof(*submeshes),\n");
			sb.Append(BoundsText(mesh.Vertices));
			sb.Append("    };\n");
			sb.Append($"    return &{mesh.Name};\n");
			sb.Append("}\n");
 
			using (StreamWriter sw = new StreamWriter(fileName)) 
			{
				sw.Write(sb);
			}
		
			Debug.Log($"Exported Mesh: {mesh.Name}");
		}
	}
}