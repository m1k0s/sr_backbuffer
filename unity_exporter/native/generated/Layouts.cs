// Made by unity_exporter/native/make_bindings.py from the library's headers: don't edit it.
using System.Collections.Generic;

namespace SR
{
	/// <summary>Each struct's size and then its fields' offsets, as C# lays them out, for BindingsCheck.cs.</summary>
	internal static unsafe class Layouts
	{
		public static List<(string, uint)> Get()
		{
			var found = new List<(string, uint)>();
			{
				Glyph at;
				found.Add(("sr_glyph_t", (uint)sizeof(Glyph)));
				found.Add(("sr_glyph_t.x", (uint)((byte*)&at.x - (byte*)&at)));
				found.Add(("sr_glyph_t.y", (uint)((byte*)&at.y - (byte*)&at)));
				found.Add(("sr_glyph_t.width", (uint)((byte*)&at.width - (byte*)&at)));
				found.Add(("sr_glyph_t.height", (uint)((byte*)&at.height - (byte*)&at)));
				found.Add(("sr_glyph_t.x_advance", (uint)((byte*)&at.xAdvance - (byte*)&at)));
				found.Add(("sr_glyph_t.x_offset", (uint)((byte*)&at.xOffset - (byte*)&at)));
				found.Add(("sr_glyph_t.y_offset", (uint)((byte*)&at.yOffset - (byte*)&at)));
			}
			{
				Font at;
				found.Add(("sr_font_t", (uint)sizeof(Font)));
				found.Add(("sr_font_t.data", (uint)((byte*)&at.data - (byte*)&at)));
				found.Add(("sr_font_t.glyphs", (uint)((byte*)&at.glyphs - (byte*)&at)));
				found.Add(("sr_font_t.first", (uint)((byte*)&at.first - (byte*)&at)));
				found.Add(("sr_font_t.last", (uint)((byte*)&at.last - (byte*)&at)));
				found.Add(("sr_font_t.y_advance", (uint)((byte*)&at.yAdvance - (byte*)&at)));
				found.Add(("sr_font_t.baseline", (uint)((byte*)&at.baseline - (byte*)&at)));
				found.Add(("sr_font_t.format", (uint)((byte*)&at.format - (byte*)&at)));
				found.Add(("sr_font_t.serial", (uint)((byte*)&at.serial - (byte*)&at)));
			}
			{
				SpriteFrame at;
				found.Add(("sr_sprite_frame_t", (uint)sizeof(SpriteFrame)));
				found.Add(("sr_sprite_frame_t.x", (uint)((byte*)&at.x - (byte*)&at)));
				found.Add(("sr_sprite_frame_t.y", (uint)((byte*)&at.y - (byte*)&at)));
				found.Add(("sr_sprite_frame_t.w", (uint)((byte*)&at.w - (byte*)&at)));
				found.Add(("sr_sprite_frame_t.h", (uint)((byte*)&at.h - (byte*)&at)));
				found.Add(("sr_sprite_frame_t.offset_x", (uint)((byte*)&at.offsetX - (byte*)&at)));
				found.Add(("sr_sprite_frame_t.offset_y", (uint)((byte*)&at.offsetY - (byte*)&at)));
			}
			{
				SpriteSheet at;
				found.Add(("sr_sprite_sheet_t", (uint)sizeof(SpriteSheet)));
				found.Add(("sr_sprite_sheet_t.image", (uint)((byte*)&at.image - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.x", (uint)((byte*)&at.x - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.y", (uint)((byte*)&at.y - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.w", (uint)((byte*)&at.w - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.h", (uint)((byte*)&at.h - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.stride_x", (uint)((byte*)&at.strideX - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.stride_y", (uint)((byte*)&at.strideY - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.columns", (uint)((byte*)&at.columns - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.count", (uint)((byte*)&at.count - (byte*)&at)));
				found.Add(("sr_sprite_sheet_t.frames", (uint)((byte*)&at.frames - (byte*)&at)));
			}
			{
				Color at;
				found.Add(("sr_3d_color_t", (uint)sizeof(Color)));
				found.Add(("sr_3d_color_t.r", (uint)((byte*)&at.r - (byte*)&at)));
				found.Add(("sr_3d_color_t.g", (uint)((byte*)&at.g - (byte*)&at)));
				found.Add(("sr_3d_color_t.b", (uint)((byte*)&at.b - (byte*)&at)));
			}
			{
				Material at;
				found.Add(("sr_3d_material_t", (uint)sizeof(Material)));
				found.Add(("sr_3d_material_t.emissive", (uint)((byte*)&at.emissive - (byte*)&at)));
				found.Add(("sr_3d_material_t.diffuse", (uint)((byte*)&at.diffuse - (byte*)&at)));
				found.Add(("sr_3d_material_t.specular", (uint)((byte*)&at.specular - (byte*)&at)));
				found.Add(("sr_3d_material_t.shininess", (uint)((byte*)&at.shininess - (byte*)&at)));
				found.Add(("sr_3d_material_t.transparency", (uint)((byte*)&at.transparency - (byte*)&at)));
				found.Add(("sr_3d_material_t.diffuse_map", (uint)((byte*)&at.diffuseMap - (byte*)&at)));
				found.Add(("sr_3d_material_t.compositing", (uint)((byte*)&at.compositing - (byte*)&at)));
				found.Add(("sr_3d_material_t.texture_blend", (uint)((byte*)&at.textureBlend - (byte*)&at)));
				found.Add(("sr_3d_material_t.texture_wrap", (uint)((byte*)&at.textureWrap - (byte*)&at)));
				found.Add(("sr_3d_material_t.shading", (uint)((byte*)&at.shading - (byte*)&at)));
				found.Add(("sr_3d_material_t.culling", (uint)((byte*)&at.culling - (byte*)&at)));
				found.Add(("sr_3d_material_t.perspective", (uint)((byte*)&at.perspective - (byte*)&at)));
				found.Add(("sr_3d_material_t.layer", (uint)((byte*)&at.layer - (byte*)&at)));
				found.Add(("sr_3d_material_t.depth_offset_factor", (uint)((byte*)&at.depthOffsetFactor - (byte*)&at)));
				found.Add(("sr_3d_material_t.depth_offset_units", (uint)((byte*)&at.depthOffsetUnits - (byte*)&at)));
				found.Add(("sr_3d_material_t.texcoord_scale", (uint)((byte*)&at.texcoordScale - (byte*)&at)));
				found.Add(("sr_3d_material_t.texcoord_offset", (uint)((byte*)&at.texcoordOffset - (byte*)&at)));
			}
			{
				Submesh at;
				found.Add(("sr_3d_submesh_t", (uint)sizeof(Submesh)));
				found.Add(("sr_3d_submesh_t.strips", (uint)((byte*)&at.strips - (byte*)&at)));
				found.Add(("sr_3d_submesh_t.strips_count", (uint)((byte*)&at.stripsCount - (byte*)&at)));
				found.Add(("sr_3d_submesh_t.strip_lengths", (uint)((byte*)&at.stripLengths - (byte*)&at)));
				found.Add(("sr_3d_submesh_t.strip_lengths_count", (uint)((byte*)&at.stripLengthsCount - (byte*)&at)));
				found.Add(("sr_3d_submesh_t.triangle_colors", (uint)((byte*)&at.triangleColors - (byte*)&at)));
				found.Add(("sr_3d_submesh_t.material", (uint)((byte*)&at.material - (byte*)&at)));
			}
			{
				AnimationClip at;
				found.Add(("sr_3d_animation_clip_t", (uint)sizeof(AnimationClip)));
				found.Add(("sr_3d_animation_clip_t.frame_times", (uint)((byte*)&at.frameTimes - (byte*)&at)));
				found.Add(("sr_3d_animation_clip_t.frames_per_second", (uint)((byte*)&at.framesPerSecond - (byte*)&at)));
				found.Add(("sr_3d_animation_clip_t.first_frame", (uint)((byte*)&at.firstFrame - (byte*)&at)));
				found.Add(("sr_3d_animation_clip_t.frames_count", (uint)((byte*)&at.framesCount - (byte*)&at)));
				found.Add(("sr_3d_animation_clip_t.loops", (uint)((byte*)&at.loops - (byte*)&at)));
			}
			{
				SkinVertex at;
				found.Add(("sr_3d_skin_vertex_t", (uint)sizeof(SkinVertex)));
				found.Add(("sr_3d_skin_vertex_t.bones", (uint)((byte*)&at.bones - (byte*)&at)));
				found.Add(("sr_3d_skin_vertex_t.weight", (uint)((byte*)&at.weight - (byte*)&at)));
			}
			{
				Skin at;
				found.Add(("sr_3d_skin_t", (uint)sizeof(Skin)));
				found.Add(("sr_3d_skin_t.vertices", (uint)((byte*)&at.vertices - (byte*)&at)));
				found.Add(("sr_3d_skin_t.rigid_count", (uint)((byte*)&at.rigidCount - (byte*)&at)));
				found.Add(("sr_3d_skin_t.frames", (uint)((byte*)&at.frames - (byte*)&at)));
				found.Add(("sr_3d_skin_t.frames_count", (uint)((byte*)&at.framesCount - (byte*)&at)));
				found.Add(("sr_3d_skin_t.bones_count", (uint)((byte*)&at.bonesCount - (byte*)&at)));
			}
			{
				Mesh at;
				found.Add(("sr_3d_mesh_t", (uint)sizeof(Mesh)));
				found.Add(("sr_3d_mesh_t.positions", (uint)((byte*)&at.positions - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.vertices_count", (uint)((byte*)&at.verticesCount - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.positions_range_log2", (uint)((byte*)&at.positionsRangeLog2 - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.positions_center", (uint)((byte*)&at.positionsCenter - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.positions_extents", (uint)((byte*)&at.positionsExtents - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.normals", (uint)((byte*)&at.normals - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.skin", (uint)((byte*)&at.skin - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.clips", (uint)((byte*)&at.clips - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.clips_count", (uint)((byte*)&at.clipsCount - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.texcoords0", (uint)((byte*)&at.texcoords0 - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.texcoords0_scale", (uint)((byte*)&at.texcoords0Scale - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.colors", (uint)((byte*)&at.colors - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.colors_count", (uint)((byte*)&at.colorsCount - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.vertex_colors", (uint)((byte*)&at.vertexColors - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.submeshes", (uint)((byte*)&at.submeshes - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.submeshes_count", (uint)((byte*)&at.submeshesCount - (byte*)&at)));
				found.Add(("sr_3d_mesh_t.serial", (uint)((byte*)&at.serial - (byte*)&at)));
			}
			{
				Projection at;
				found.Add(("sr_3d_projection_t", (uint)sizeof(Projection)));
				found.Add(("sr_3d_projection_t.x_scale", (uint)((byte*)&at.xScale - (byte*)&at)));
				found.Add(("sr_3d_projection_t.y_scale", (uint)((byte*)&at.yScale - (byte*)&at)));
				found.Add(("sr_3d_projection_t.near", (uint)((byte*)&at.near - (byte*)&at)));
				found.Add(("sr_3d_projection_t.far", (uint)((byte*)&at.far - (byte*)&at)));
				found.Add(("sr_3d_projection_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_3d_projection_t.depth_scale", (uint)((byte*)&at.depthScale - (byte*)&at)));
			}
			{
				Transform at;
				found.Add(("sr_3d_transform_t", (uint)sizeof(Transform)));
				found.Add(("sr_3d_transform_t.m", (uint)((byte*)&at.m - (byte*)&at)));
				found.Add(("sr_3d_transform_t.t", (uint)((byte*)&at.t - (byte*)&at)));
			}
			{
				Camera at;
				found.Add(("sr_3d_camera_t", (uint)sizeof(Camera)));
				found.Add(("sr_3d_camera_t.transform", (uint)((byte*)&at.transform - (byte*)&at)));
				found.Add(("sr_3d_camera_t.projection", (uint)((byte*)&at.projection - (byte*)&at)));
				found.Add(("sr_3d_camera_t.half_width", (uint)((byte*)&at.halfWidth - (byte*)&at)));
				found.Add(("sr_3d_camera_t.half_height", (uint)((byte*)&at.halfHeight - (byte*)&at)));
			}
			{
				Light at;
				found.Add(("sr_3d_light_t", (uint)sizeof(Light)));
				found.Add(("sr_3d_light_t.transform", (uint)((byte*)&at.transform - (byte*)&at)));
				found.Add(("sr_3d_light_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_3d_light_t.attenuation", (uint)((byte*)&at.attenuation - (byte*)&at)));
				found.Add(("sr_3d_light_t.spot_angle", (uint)((byte*)&at.spotAngle - (byte*)&at)));
				found.Add(("sr_3d_light_t.spot_exponent", (uint)((byte*)&at.spotExponent - (byte*)&at)));
				found.Add(("sr_3d_light_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_3d_light_t.reserved", (uint)((byte*)&at.reserved - (byte*)&at)));
			}
			{
				Lighting at;
				found.Add(("sr_3d_lighting_t", (uint)sizeof(Lighting)));
				found.Add(("sr_3d_lighting_t.ambient", (uint)((byte*)&at.ambient - (byte*)&at)));
				found.Add(("sr_3d_lighting_t.lights", (uint)((byte*)&at.lights - (byte*)&at)));
			}
			{
				Quaternion at;
				found.Add(("sr_3d_quaternion_t", (uint)sizeof(Quaternion)));
				found.Add(("sr_3d_quaternion_t.x", (uint)((byte*)&at.x - (byte*)&at)));
				found.Add(("sr_3d_quaternion_t.y", (uint)((byte*)&at.y - (byte*)&at)));
				found.Add(("sr_3d_quaternion_t.z", (uint)((byte*)&at.z - (byte*)&at)));
				found.Add(("sr_3d_quaternion_t.w", (uint)((byte*)&at.w - (byte*)&at)));
			}
			{
				Placement at;
				found.Add(("sr_3d_placement_t", (uint)sizeof(Placement)));
				found.Add(("sr_3d_placement_t.position", (uint)((byte*)&at.position - (byte*)&at)));
				found.Add(("sr_3d_placement_t.rotation", (uint)((byte*)&at.rotation - (byte*)&at)));
				found.Add(("sr_3d_placement_t.scale", (uint)((byte*)&at.scale - (byte*)&at)));
			}
			{
				Pose at;
				found.Add(("sr_3d_pose_t", (uint)sizeof(Pose)));
				found.Add(("sr_3d_pose_t.frame", (uint)((byte*)&at.frame - (byte*)&at)));
				found.Add(("sr_3d_pose_t.next_frame", (uint)((byte*)&at.nextFrame - (byte*)&at)));
				found.Add(("sr_3d_pose_t.blend", (uint)((byte*)&at.blend - (byte*)&at)));
			}
			{
				Animator at;
				found.Add(("sr_3d_animator_t", (uint)sizeof(Animator)));
				found.Add(("sr_3d_animator_t.clips", (uint)((byte*)&at.clips - (byte*)&at)));
				found.Add(("sr_3d_animator_t.time", (uint)((byte*)&at.time - (byte*)&at)));
				found.Add(("sr_3d_animator_t.previous_time", (uint)((byte*)&at.previousTime - (byte*)&at)));
				found.Add(("sr_3d_animator_t.speed", (uint)((byte*)&at.speed - (byte*)&at)));
				found.Add(("sr_3d_animator_t.blend_time", (uint)((byte*)&at.blendTime - (byte*)&at)));
				found.Add(("sr_3d_animator_t.blend_duration", (uint)((byte*)&at.blendDuration - (byte*)&at)));
				found.Add(("sr_3d_animator_t.clips_count", (uint)((byte*)&at.clipsCount - (byte*)&at)));
				found.Add(("sr_3d_animator_t.clip", (uint)((byte*)&at.clip - (byte*)&at)));
				found.Add(("sr_3d_animator_t.blend_frame", (uint)((byte*)&at.blendFrame - (byte*)&at)));
				found.Add(("sr_3d_animator_t.stepped_frame", (uint)((byte*)&at.steppedFrame - (byte*)&at)));
				found.Add(("sr_3d_animator_t.step_fraction", (uint)((byte*)&at.stepFraction - (byte*)&at)));
				found.Add(("sr_3d_animator_t.flags", (uint)((byte*)&at.flags - (byte*)&at)));
				found.Add(("sr_3d_animator_t.events", (uint)((byte*)&at.events - (byte*)&at)));
				found.Add(("sr_3d_animator_t.paused", (uint)((byte*)&at.paused - (byte*)&at)));
			}
			{
				Fog at;
				found.Add(("sr_3d_fog_t", (uint)sizeof(Fog)));
				found.Add(("sr_3d_fog_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_3d_fog_t.near_distance", (uint)((byte*)&at.nearDistance - (byte*)&at)));
				found.Add(("sr_3d_fog_t.far_distance", (uint)((byte*)&at.farDistance - (byte*)&at)));
			}
			{
				Sprite at;
				found.Add(("sr_3d_sprite_t", (uint)sizeof(Sprite)));
				found.Add(("sr_3d_sprite_t.sheet", (uint)((byte*)&at.sheet - (byte*)&at)));
				found.Add(("sr_3d_sprite_t.size", (uint)((byte*)&at.size - (byte*)&at)));
				found.Add(("sr_3d_sprite_t.anchor", (uint)((byte*)&at.anchor - (byte*)&at)));
				found.Add(("sr_3d_sprite_t.compositing", (uint)((byte*)&at.compositing - (byte*)&at)));
				found.Add(("sr_3d_sprite_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_3d_sprite_t.layer", (uint)((byte*)&at.layer - (byte*)&at)));
			}
			{
				SpriteInstance at;
				found.Add(("sr_3d_sprite_instance_t", (uint)sizeof(SpriteInstance)));
				found.Add(("sr_3d_sprite_instance_t.sprite", (uint)((byte*)&at.sprite - (byte*)&at)));
				found.Add(("sr_3d_sprite_instance_t.position", (uint)((byte*)&at.position - (byte*)&at)));
				found.Add(("sr_3d_sprite_instance_t.frame", (uint)((byte*)&at.frame - (byte*)&at)));
				found.Add(("sr_3d_sprite_instance_t.flags", (uint)((byte*)&at.flags - (byte*)&at)));
				found.Add(("sr_3d_sprite_instance_t.fade", (uint)((byte*)&at.fade - (byte*)&at)));
				found.Add(("sr_3d_sprite_instance_t.scale", (uint)((byte*)&at.scale - (byte*)&at)));
			}
			{
				ParticlesEmitter at;
				found.Add(("sr_3d_particles_emitter_t", (uint)sizeof(ParticlesEmitter)));
				found.Add(("sr_3d_particles_emitter_t.sprite", (uint)((byte*)&at.sprite - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.rate", (uint)((byte*)&at.rate - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.lifetime", (uint)((byte*)&at.lifetime - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.lifetime_variation", (uint)((byte*)&at.lifetimeVariation - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.position_variation", (uint)((byte*)&at.positionVariation - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.velocity", (uint)((byte*)&at.velocity - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.velocity_variation", (uint)((byte*)&at.velocityVariation - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.acceleration", (uint)((byte*)&at.acceleration - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.scale_birth", (uint)((byte*)&at.scaleBirth - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.scale_death", (uint)((byte*)&at.scaleDeath - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.scale_variation", (uint)((byte*)&at.scaleVariation - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.fade_birth", (uint)((byte*)&at.fadeBirth - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.fade_death", (uint)((byte*)&at.fadeDeath - (byte*)&at)));
				found.Add(("sr_3d_particles_emitter_t.flags", (uint)((byte*)&at.flags - (byte*)&at)));
			}
			{
				MeshInstance at;
				found.Add(("sr_3d_mesh_instance_t", (uint)sizeof(MeshInstance)));
				found.Add(("sr_3d_mesh_instance_t.mesh", (uint)((byte*)&at.mesh - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.model", (uint)((byte*)&at.model - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.pose", (uint)((byte*)&at.pose - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.material", (uint)((byte*)&at.material - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.fog", (uint)((byte*)&at.fog - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.fade", (uint)((byte*)&at.fade - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.submeshes", (uint)((byte*)&at.submeshes - (byte*)&at)));
				found.Add(("sr_3d_mesh_instance_t.lighting", (uint)((byte*)&at.lighting - (byte*)&at)));
			}
			{
				Ray at;
				found.Add(("sr_3d_ray_t", (uint)sizeof(Ray)));
				found.Add(("sr_3d_ray_t.origin", (uint)((byte*)&at.origin - (byte*)&at)));
				found.Add(("sr_3d_ray_t.direction", (uint)((byte*)&at.direction - (byte*)&at)));
				found.Add(("sr_3d_ray_t.near", (uint)((byte*)&at.near - (byte*)&at)));
			}
			{
				Hit at;
				found.Add(("sr_3d_hit_t", (uint)sizeof(Hit)));
				found.Add(("sr_3d_hit_t.t", (uint)((byte*)&at.t - (byte*)&at)));
				found.Add(("sr_3d_hit_t.point", (uint)((byte*)&at.point - (byte*)&at)));
				found.Add(("sr_3d_hit_t.normal", (uint)((byte*)&at.normal - (byte*)&at)));
				found.Add(("sr_3d_hit_t.submesh", (uint)((byte*)&at.submesh - (byte*)&at)));
				found.Add(("sr_3d_hit_t.triangle", (uint)((byte*)&at.triangle - (byte*)&at)));
				found.Add(("sr_3d_hit_t.vertices", (uint)((byte*)&at.vertices - (byte*)&at)));
				found.Add(("sr_3d_hit_t.weights", (uint)((byte*)&at.weights - (byte*)&at)));
				found.Add(("sr_3d_hit_t.texel", (uint)((byte*)&at.texel - (byte*)&at)));
			}
			{
				PrefabNode at;
				found.Add(("sr_3d_node_t", (uint)sizeof(PrefabNode)));
				found.Add(("sr_3d_node_t.placement", (uint)((byte*)&at.placement - (byte*)&at)));
				found.Add(("sr_3d_node_t.id", (uint)((byte*)&at.id - (byte*)&at)));
				found.Add(("sr_3d_node_t.scope", (uint)((byte*)&at.scope - (byte*)&at)));
				found.Add(("sr_3d_node_t.object", (uint)((byte*)&at.@object - (byte*)&at)));
				found.Add(("sr_3d_node_t.parent", (uint)((byte*)&at.parent - (byte*)&at)));
				found.Add(("sr_3d_node_t.frame", (uint)((byte*)&at.frame - (byte*)&at)));
				found.Add(("sr_3d_node_t.animation", (uint)((byte*)&at.animation - (byte*)&at)));
				found.Add(("sr_3d_node_t.bone", (uint)((byte*)&at.bone - (byte*)&at)));
				found.Add(("sr_3d_node_t.kind", (uint)((byte*)&at.kind - (byte*)&at)));
				found.Add(("sr_3d_node_t.flags", (uint)((byte*)&at.flags - (byte*)&at)));
				found.Add(("sr_3d_node_t.fade", (uint)((byte*)&at.fade - (byte*)&at)));
				found.Add(("sr_3d_node_t.reserved", (uint)((byte*)&at.reserved - (byte*)&at)));
			}
			{
				NodeCamera at;
				found.Add(("sr_3d_node_camera_t", (uint)sizeof(NodeCamera)));
				found.Add(("sr_3d_node_camera_t.fovy", (uint)((byte*)&at.fovy - (byte*)&at)));
				found.Add(("sr_3d_node_camera_t.near", (uint)((byte*)&at.near - (byte*)&at)));
				found.Add(("sr_3d_node_camera_t.far", (uint)((byte*)&at.far - (byte*)&at)));
				found.Add(("sr_3d_node_camera_t.scope", (uint)((byte*)&at.scope - (byte*)&at)));
				found.Add(("sr_3d_node_camera_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_3d_node_camera_t.reserved", (uint)((byte*)&at.reserved - (byte*)&at)));
			}
			{
				NodeLight at;
				found.Add(("sr_3d_node_light_t", (uint)sizeof(NodeLight)));
				found.Add(("sr_3d_node_light_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_3d_node_light_t.attenuation", (uint)((byte*)&at.attenuation - (byte*)&at)));
				found.Add(("sr_3d_node_light_t.spot_angle", (uint)((byte*)&at.spotAngle - (byte*)&at)));
				found.Add(("sr_3d_node_light_t.spot_exponent", (uint)((byte*)&at.spotExponent - (byte*)&at)));
				found.Add(("sr_3d_node_light_t.scope", (uint)((byte*)&at.scope - (byte*)&at)));
				found.Add(("sr_3d_node_light_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_3d_node_light_t.reserved", (uint)((byte*)&at.reserved - (byte*)&at)));
			}
			{
				NodeParticles at;
				found.Add(("sr_3d_node_particles_t", (uint)sizeof(NodeParticles)));
				found.Add(("sr_3d_node_particles_t.emitter", (uint)((byte*)&at.emitter - (byte*)&at)));
				found.Add(("sr_3d_node_particles_t.capacity", (uint)((byte*)&at.capacity - (byte*)&at)));
				found.Add(("sr_3d_node_particles_t.burst", (uint)((byte*)&at.burst - (byte*)&at)));
			}
			{
				NodeChannel at;
				found.Add(("sr_3d_node_channel_t", (uint)sizeof(NodeChannel)));
				found.Add(("sr_3d_node_channel_t.node", (uint)((byte*)&at.node - (byte*)&at)));
				found.Add(("sr_3d_node_channel_t.property", (uint)((byte*)&at.property - (byte*)&at)));
				found.Add(("sr_3d_node_channel_t.submesh", (uint)((byte*)&at.submesh - (byte*)&at)));
			}
			{
				PrefabAnimation at;
				found.Add(("sr_3d_prefab_animation_t", (uint)sizeof(PrefabAnimation)));
				found.Add(("sr_3d_prefab_animation_t.channels", (uint)((byte*)&at.channels - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.frames", (uint)((byte*)&at.frames - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.clips", (uint)((byte*)&at.clips - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.channels_count", (uint)((byte*)&at.channelsCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.values_count", (uint)((byte*)&at.valuesCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.frames_count", (uint)((byte*)&at.framesCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.clips_count", (uint)((byte*)&at.clipsCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_animation_t.node", (uint)((byte*)&at.node - (byte*)&at)));
			}
			{
				Prefab at;
				found.Add(("sr_3d_prefab_t", (uint)sizeof(Prefab)));
				found.Add(("sr_3d_prefab_t.nodes", (uint)((byte*)&at.nodes - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.meshes", (uint)((byte*)&at.meshes - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.sprites", (uint)((byte*)&at.sprites - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.cameras", (uint)((byte*)&at.cameras - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.lights", (uint)((byte*)&at.lights - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.animations", (uint)((byte*)&at.animations - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.particles", (uint)((byte*)&at.particles - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.nodes_count", (uint)((byte*)&at.nodesCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.meshes_count", (uint)((byte*)&at.meshesCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.sprites_count", (uint)((byte*)&at.spritesCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.cameras_count", (uint)((byte*)&at.camerasCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.lights_count", (uint)((byte*)&at.lightsCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.animations_count", (uint)((byte*)&at.animationsCount - (byte*)&at)));
				found.Add(("sr_3d_prefab_t.particles_count", (uint)((byte*)&at.particlesCount - (byte*)&at)));
			}
			{
				Scene at;
				found.Add(("sr_3d_scene_t", (uint)sizeof(Scene)));
				found.Add(("sr_3d_scene_t.environment", (uint)((byte*)&at.environment - (byte*)&at)));
				found.Add(("sr_3d_scene_t.background_image", (uint)((byte*)&at.backgroundImage - (byte*)&at)));
				found.Add(("sr_3d_scene_t.fog", (uint)((byte*)&at.fog - (byte*)&at)));
				found.Add(("sr_3d_scene_t.camera", (uint)((byte*)&at.camera - (byte*)&at)));
				found.Add(("sr_3d_scene_t.clear", (uint)((byte*)&at.clear - (byte*)&at)));
				found.Add(("sr_3d_scene_t.background_color", (uint)((byte*)&at.backgroundColor - (byte*)&at)));
			}
			{
				Native.sr_allocator_usage_t at;
				found.Add(("sr_allocator_usage_t", (uint)sizeof(Native.sr_allocator_usage_t)));
				found.Add(("sr_allocator_usage_t.size", (uint)((byte*)&at.size - (byte*)&at)));
				found.Add(("sr_allocator_usage_t.used", (uint)((byte*)&at.used - (byte*)&at)));
				found.Add(("sr_allocator_usage_t.largest", (uint)((byte*)&at.largest - (byte*)&at)));
				found.Add(("sr_allocator_usage_t.peak", (uint)((byte*)&at.peak - (byte*)&at)));
			}
			{
				Native.sr_allocator_t at;
				found.Add(("sr_allocator_t", (uint)sizeof(Native.sr_allocator_t)));
				found.Add(("sr_allocator_t.data", (uint)((byte*)&at.data - (byte*)&at)));
				found.Add(("sr_allocator_t.allocate", (uint)((byte*)&at.allocate - (byte*)&at)));
				found.Add(("sr_allocator_t.free", (uint)((byte*)&at.free - (byte*)&at)));
				found.Add(("sr_allocator_t.usage", (uint)((byte*)&at.usage - (byte*)&at)));
			}
			{
				Native.sr_probe_t at;
				found.Add(("sr_probe_t", (uint)sizeof(Native.sr_probe_t)));
				found.Add(("sr_probe_t.name", (uint)((byte*)&at.name - (byte*)&at)));
				found.Add(("sr_probe_t.function", (uint)((byte*)&at.function - (byte*)&at)));
				found.Add(("sr_probe_t.file", (uint)((byte*)&at.file - (byte*)&at)));
				found.Add(("sr_probe_t.line", (uint)((byte*)&at.line - (byte*)&at)));
				found.Add(("sr_probe_t.index", (uint)((byte*)&at.index - (byte*)&at)));
				found.Add(("sr_probe_t.ticks", (uint)((byte*)&at.ticks - (byte*)&at)));
				found.Add(("sr_probe_t.calls", (uint)((byte*)&at.calls - (byte*)&at)));
				found.Add(("sr_probe_t.claimed", (uint)((byte*)&at.claimed - (byte*)&at)));
				found.Add(("sr_probe_t.ticks_low", (uint)((byte*)&at.ticks_low - (byte*)&at)));
				found.Add(("sr_probe_t.ticks_high", (uint)((byte*)&at.ticks_high - (byte*)&at)));
			}
			{
				Native.sr_probe_scope_t at;
				found.Add(("sr_probe_scope_t", (uint)sizeof(Native.sr_probe_scope_t)));
				found.Add(("sr_probe_scope_t.probe", (uint)((byte*)&at.probe - (byte*)&at)));
				found.Add(("sr_probe_scope_t.start", (uint)((byte*)&at.start - (byte*)&at)));
				found.Add(("sr_probe_scope_t.hook", (uint)((byte*)&at.hook - (byte*)&at)));
			}
			{
				Native.sr_backbuffer_t at;
				found.Add(("sr_backbuffer_t", (uint)sizeof(Native.sr_backbuffer_t)));
				found.Add(("sr_backbuffer_t.buffer", (uint)((byte*)&at.buffer - (byte*)&at)));
				found.Add(("sr_backbuffer_t.width", (uint)((byte*)&at.width - (byte*)&at)));
				found.Add(("sr_backbuffer_t.height", (uint)((byte*)&at.height - (byte*)&at)));
				found.Add(("sr_backbuffer_t.pitch", (uint)((byte*)&at.pitch - (byte*)&at)));
				found.Add(("sr_backbuffer_t.scissor_x0", (uint)((byte*)&at.scissor_x0 - (byte*)&at)));
				found.Add(("sr_backbuffer_t.scissor_y0", (uint)((byte*)&at.scissor_y0 - (byte*)&at)));
				found.Add(("sr_backbuffer_t.scissor_x1", (uint)((byte*)&at.scissor_x1 - (byte*)&at)));
				found.Add(("sr_backbuffer_t.scissor_y1", (uint)((byte*)&at.scissor_y1 - (byte*)&at)));
				found.Add(("sr_backbuffer_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_backbuffer_t.key", (uint)((byte*)&at.key - (byte*)&at)));
				found.Add(("sr_backbuffer_t.band_first_row", (uint)((byte*)&at.band_first_row - (byte*)&at)));
				found.Add(("sr_backbuffer_t.band_row_count", (uint)((byte*)&at.band_row_count - (byte*)&at)));
				found.Add(("sr_backbuffer_t.version", (uint)((byte*)&at.version - (byte*)&at)));
				found.Add(("sr_backbuffer_t.display", (uint)((byte*)&at.display - (byte*)&at)));
				found.Add(("sr_backbuffer_t.serial", (uint)((byte*)&at.serial - (byte*)&at)));
				found.Add(("sr_backbuffer_t.mipmaps_count", (uint)((byte*)&at.mipmaps_count - (byte*)&at)));
			}
			{
				Native.sr_pixmap_create_args_t at;
				found.Add(("sr_pixmap_create_args_t", (uint)sizeof(Native.sr_pixmap_create_args_t)));
				found.Add(("sr_pixmap_create_args_t.pixel_allocator", (uint)((byte*)&at.pixel_allocator - (byte*)&at)));
				found.Add(("sr_pixmap_create_args_t.mipmapped", (uint)((byte*)&at.mipmapped - (byte*)&at)));
			}
			{
				Native.sr_draw_outline_args_t at;
				found.Add(("sr_draw_outline_args_t", (uint)sizeof(Native.sr_draw_outline_args_t)));
				found.Add(("sr_draw_outline_args_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_draw_outline_args_t.thickness", (uint)((byte*)&at.thickness - (byte*)&at)));
			}
			{
				Native.sr_draw_sprite_args_t at;
				found.Add(("sr_draw_sprite_args_t", (uint)sizeof(Native.sr_draw_sprite_args_t)));
				found.Add(("sr_draw_sprite_args_t.frame", (uint)((byte*)&at.frame - (byte*)&at)));
				found.Add(("sr_draw_sprite_args_t.w", (uint)((byte*)&at.w - (byte*)&at)));
				found.Add(("sr_draw_sprite_args_t.h", (uint)((byte*)&at.h - (byte*)&at)));
				found.Add(("sr_draw_sprite_args_t.flags", (uint)((byte*)&at.flags - (byte*)&at)));
				found.Add(("sr_draw_sprite_args_t.color", (uint)((byte*)&at.color - (byte*)&at)));
			}
			{
				Native.sr_display_t at;
				found.Add(("sr_display_t", (uint)sizeof(Native.sr_display_t)));
				found.Add(("sr_display_t.data", (uint)((byte*)&at.data - (byte*)&at)));
				found.Add(("sr_display_t.backbuffer", (uint)((byte*)&at.backbuffer - (byte*)&at)));
				found.Add(("sr_display_t.rotation", (uint)((byte*)&at.rotation - (byte*)&at)));
				found.Add(("sr_display_t.band_rows", (uint)((byte*)&at.band_rows - (byte*)&at)));
				found.Add(("sr_display_t.allocator", (uint)((byte*)&at.allocator - (byte*)&at)));
				found.Add(("sr_display_t.pixel_allocator", (uint)((byte*)&at.pixel_allocator - (byte*)&at)));
				found.Add(("sr_display_t.destroy", (uint)((byte*)&at.destroy - (byte*)&at)));
				found.Add(("sr_display_t.send", (uint)((byte*)&at.send - (byte*)&at)));
				found.Add(("sr_display_t.wait", (uint)((byte*)&at.wait - (byte*)&at)));
				found.Add(("sr_display_t.run", (uint)((byte*)&at.run - (byte*)&at)));
				found.Add(("sr_display_t.run_threads", (uint)((byte*)&at.run_threads - (byte*)&at)));
				found.Add(("sr_display_t.bands[0]", (uint)((byte*)&at.bands_0 - (byte*)&at)));
				found.Add(("sr_display_t.bands[1]", (uint)((byte*)&at.bands_1 - (byte*)&at)));
				found.Add(("sr_display_t.next_band", (uint)((byte*)&at.next_band - (byte*)&at)));
				found.Add(("sr_display_t.pixel_capacity", (uint)((byte*)&at.pixel_capacity - (byte*)&at)));
				found.Add(("sr_display_t.redraw", (uint)((byte*)&at.redraw - (byte*)&at)));
				found.Add(("sr_display_t.recorder", (uint)((byte*)&at.recorder - (byte*)&at)));
				found.Add(("sr_display_t.deferred", (uint)((byte*)&at.deferred - (byte*)&at)));
				found.Add(("sr_display_t.presents", (uint)((byte*)&at.presents - (byte*)&at)));
				found.Add(("sr_display_t.serial", (uint)((byte*)&at.serial - (byte*)&at)));
				found.Add(("sr_display_t.changed_first_row", (uint)((byte*)&at.changed_first_row - (byte*)&at)));
				found.Add(("sr_display_t.changed_last_row", (uint)((byte*)&at.changed_last_row - (byte*)&at)));
				found.Add(("sr_display_t.tentative_draw", (uint)((byte*)&at.tentative_draw - (byte*)&at)));
				found.Add(("sr_display_t.tentative_draws_in_band", (uint)((byte*)&at.tentative_draws_in_band - (byte*)&at)));
				found.Add(("sr_display_t.all_changed_frames", (uint)((byte*)&at.all_changed_frames - (byte*)&at)));
			}
			{
				Native.sr_3d_z_buffer_t at;
				found.Add(("sr_3d_z_buffer_t", (uint)sizeof(Native.sr_3d_z_buffer_t)));
				found.Add(("sr_3d_z_buffer_t.depth", (uint)((byte*)&at.depth - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.cleared", (uint)((byte*)&at.cleared - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.width", (uint)((byte*)&at.width - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.height", (uint)((byte*)&at.height - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.segment_shift", (uint)((byte*)&at.segment_shift - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.allocator", (uint)((byte*)&at.allocator - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.target", (uint)((byte*)&at.target - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.source", (uint)((byte*)&at.source - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.version", (uint)((byte*)&at.version - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.far_rows", (uint)((byte*)&at.far_rows - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.source_covered", (uint)((byte*)&at.source_covered - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.serial", (uint)((byte*)&at.serial - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.recording", (uint)((byte*)&at.recording - (byte*)&at)));
				found.Add(("sr_3d_z_buffer_t.recording_presents", (uint)((byte*)&at.recording_presents - (byte*)&at)));
			}
			{
				Native.sr_3d_clear_args_t at;
				found.Add(("sr_3d_clear_args_t", (uint)sizeof(Native.sr_3d_clear_args_t)));
				found.Add(("sr_3d_clear_args_t.color", (uint)((byte*)&at.color - (byte*)&at)));
				found.Add(("sr_3d_clear_args_t.image", (uint)((byte*)&at.image - (byte*)&at)));
				found.Add(("sr_3d_clear_args_t.depth", (uint)((byte*)&at.depth - (byte*)&at)));
				found.Add(("sr_3d_clear_args_t.z_buffer_only", (uint)((byte*)&at.z_buffer_only - (byte*)&at)));
			}
			{
				Native.sr_3d_draw_mesh_args_t at;
				found.Add(("sr_3d_draw_mesh_args_t", (uint)sizeof(Native.sr_3d_draw_mesh_args_t)));
				found.Add(("sr_3d_draw_mesh_args_t.model", (uint)((byte*)&at.model - (byte*)&at)));
				found.Add(("sr_3d_draw_mesh_args_t.run", (uint)((byte*)&at.run - (byte*)&at)));
				found.Add(("sr_3d_draw_mesh_args_t.material", (uint)((byte*)&at.material - (byte*)&at)));
				found.Add(("sr_3d_draw_mesh_args_t.materials", (uint)((byte*)&at.materials - (byte*)&at)));
				found.Add(("sr_3d_draw_mesh_args_t.fog", (uint)((byte*)&at.fog - (byte*)&at)));
				found.Add(("sr_3d_draw_mesh_args_t.fade", (uint)((byte*)&at.fade - (byte*)&at)));
				found.Add(("sr_3d_draw_mesh_args_t.submeshes", (uint)((byte*)&at.submeshes - (byte*)&at)));
			}
			{
				Native.sr_3d_draw_sprites_args_t at;
				found.Add(("sr_3d_draw_sprites_args_t", (uint)sizeof(Native.sr_3d_draw_sprites_args_t)));
				found.Add(("sr_3d_draw_sprites_args_t.count", (uint)((byte*)&at.count - (byte*)&at)));
				found.Add(("sr_3d_draw_sprites_args_t.run", (uint)((byte*)&at.run - (byte*)&at)));
				found.Add(("sr_3d_draw_sprites_args_t.fog", (uint)((byte*)&at.fog - (byte*)&at)));
			}
			{
				Native.sr_3d_particles_t at;
				found.Add(("sr_3d_particles_t", (uint)sizeof(Native.sr_3d_particles_t)));
				found.Add(("sr_3d_particles_t.emitter", (uint)((byte*)&at.emitter - (byte*)&at)));
				found.Add(("sr_3d_particles_t.transform", (uint)((byte*)&at.transform - (byte*)&at)));
				found.Add(("sr_3d_particles_t.sprites", (uint)((byte*)&at.sprites - (byte*)&at)));
				found.Add(("sr_3d_particles_t.count", (uint)((byte*)&at.count - (byte*)&at)));
				found.Add(("sr_3d_particles_t.capacity", (uint)((byte*)&at.capacity - (byte*)&at)));
				found.Add(("sr_3d_particles_t.motions", (uint)((byte*)&at.motions - (byte*)&at)));
				found.Add(("sr_3d_particles_t.births", (uint)((byte*)&at.births - (byte*)&at)));
				found.Add(("sr_3d_particles_t.random", (uint)((byte*)&at.random - (byte*)&at)));
				found.Add(("sr_3d_particles_t.remainders", (uint)((byte*)&at.remainders - (byte*)&at)));
				found.Add(("sr_3d_particles_t.allocator", (uint)((byte*)&at.allocator - (byte*)&at)));
			}
			{
				Native.sr_3d_prepare_meshes_args_t at;
				found.Add(("sr_3d_prepare_meshes_args_t", (uint)sizeof(Native.sr_3d_prepare_meshes_args_t)));
				found.Add(("sr_3d_prepare_meshes_args_t.count", (uint)((byte*)&at.count - (byte*)&at)));
				found.Add(("sr_3d_prepare_meshes_args_t.run", (uint)((byte*)&at.run - (byte*)&at)));
			}
			{
				Native.sr_3d_prepare_sprites_args_t at;
				found.Add(("sr_3d_prepare_sprites_args_t", (uint)sizeof(Native.sr_3d_prepare_sprites_args_t)));
				found.Add(("sr_3d_prepare_sprites_args_t.count", (uint)((byte*)&at.count - (byte*)&at)));
				found.Add(("sr_3d_prepare_sprites_args_t.fog", (uint)((byte*)&at.fog - (byte*)&at)));
			}
			{
				Native.sr_3d_draw_triangle_list_args_t at;
				found.Add(("sr_3d_draw_triangle_list_args_t", (uint)sizeof(Native.sr_3d_draw_triangle_list_args_t)));
				found.Add(("sr_3d_draw_triangle_list_args_t.backbuffer", (uint)((byte*)&at.backbuffer - (byte*)&at)));
				found.Add(("sr_3d_draw_triangle_list_args_t.run", (uint)((byte*)&at.run - (byte*)&at)));
			}
			{
				Native.sr_3d_world_animator_t at;
				found.Add(("sr_3d_world_animator_t", (uint)sizeof(Native.sr_3d_world_animator_t)));
				found.Add(("sr_3d_world_animator_t.animator", (uint)((byte*)&at.animator - (byte*)&at)));
				found.Add(("sr_3d_world_animator_t.animation", (uint)((byte*)&at.animation - (byte*)&at)));
				found.Add(("sr_3d_world_animator_t.next", (uint)((byte*)&at.next - (byte*)&at)));
				found.Add(("sr_3d_world_animator_t.group", (uint)((byte*)&at.group - (byte*)&at)));
				found.Add(("sr_3d_world_animator_t.first_posed_skin", (uint)((byte*)&at.first_posed_skin - (byte*)&at)));
			}
			{
				Native.sr_3d_world_node_t at;
				found.Add(("sr_3d_world_node_t", (uint)sizeof(Native.sr_3d_world_node_t)));
				found.Add(("sr_3d_world_node_t.pose", (uint)((byte*)&at.pose - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.id", (uint)((byte*)&at.id - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.run", (uint)((byte*)&at.run - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.generation", (uint)((byte*)&at.generation - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.scope", (uint)((byte*)&at.scope - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.object", (uint)((byte*)&at.@object - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.placement", (uint)((byte*)&at.placement - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.fade", (uint)((byte*)&at.fade - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.visible", (uint)((byte*)&at.visible - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.pickable", (uint)((byte*)&at.pickable - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.kind", (uint)((byte*)&at.kind - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.bone", (uint)((byte*)&at.bone - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.drawn_alpha", (uint)((byte*)&at.drawn_alpha - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.placed", (uint)((byte*)&at.placed - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.moved", (uint)((byte*)&at.moved - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.parent", (uint)((byte*)&at.parent - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.first_child", (uint)((byte*)&at.first_child - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.next_sibling", (uint)((byte*)&at.next_sibling - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.placed_from", (uint)((byte*)&at.placed_from - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.world", (uint)((byte*)&at.world - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.drawn_depth", (uint)((byte*)&at.drawn_depth - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.next_drawn", (uint)((byte*)&at.next_drawn - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.drawn_rank", (uint)((byte*)&at.drawn_rank - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.drawn_unsorted", (uint)((byte*)&at.drawn_unsorted - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.animator", (uint)((byte*)&at.animator - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.frame", (uint)((byte*)&at.frame - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.first_copy", (uint)((byte*)&at.first_copy - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.run_count", (uint)((byte*)&at.run_count - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.run_live", (uint)((byte*)&at.run_live - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.next_posed_skin", (uint)((byte*)&at.next_posed_skin - (byte*)&at)));
				found.Add(("sr_3d_world_node_t.held_frame", (uint)((byte*)&at.held_frame - (byte*)&at)));
			}
			{
				Native.sr_3d_world_pool_t at;
				found.Add(("sr_3d_world_pool_t", (uint)sizeof(Native.sr_3d_world_pool_t)));
				found.Add(("sr_3d_world_pool_t.chunks", (uint)((byte*)&at.chunks - (byte*)&at)));
				found.Add(("sr_3d_world_pool_t.chunks_count", (uint)((byte*)&at.chunks_count - (byte*)&at)));
				found.Add(("sr_3d_world_pool_t.chunks_capacity", (uint)((byte*)&at.chunks_capacity - (byte*)&at)));
				found.Add(("sr_3d_world_pool_t.chunk_size", (uint)((byte*)&at.chunk_size - (byte*)&at)));
			}
			{
				Native.sr_3d_world_t at;
				found.Add(("sr_3d_world_t", (uint)sizeof(Native.sr_3d_world_t)));
				found.Add(("sr_3d_world_t.camera", (uint)((byte*)&at.camera - (byte*)&at)));
				found.Add(("sr_3d_world_t.fog", (uint)((byte*)&at.fog - (byte*)&at)));
				found.Add(("sr_3d_world_t.background_image", (uint)((byte*)&at.background_image - (byte*)&at)));
				found.Add(("sr_3d_world_t.background_color", (uint)((byte*)&at.background_color - (byte*)&at)));
				found.Add(("sr_3d_world_t.clear", (uint)((byte*)&at.clear - (byte*)&at)));
				found.Add(("sr_3d_world_t.root", (uint)((byte*)&at.root - (byte*)&at)));
				found.Add(("sr_3d_world_t.drawn_camera", (uint)((byte*)&at.drawn_camera - (byte*)&at)));
				found.Add(("sr_3d_world_t.drawn_scope", (uint)((byte*)&at.drawn_scope - (byte*)&at)));
				found.Add(("sr_3d_world_t.allocator", (uint)((byte*)&at.allocator - (byte*)&at)));
				found.Add(("sr_3d_world_t.nodes", (uint)((byte*)&at.nodes - (byte*)&at)));
				found.Add(("sr_3d_world_t.animators", (uint)((byte*)&at.animators - (byte*)&at)));
				found.Add(("sr_3d_world_t.copies", (uint)((byte*)&at.copies - (byte*)&at)));
				found.Add(("sr_3d_world_t.particles", (uint)((byte*)&at.particles - (byte*)&at)));
				found.Add(("sr_3d_world_t.particles_started", (uint)((byte*)&at.particles_started - (byte*)&at)));
				found.Add(("sr_3d_world_t.free_run", (uint)((byte*)&at.free_run - (byte*)&at)));
				found.Add(("sr_3d_world_t.first_light", (uint)((byte*)&at.first_light - (byte*)&at)));
			}
			{
				Native.sr_3d_world_node_reparent_args_t at;
				found.Add(("sr_3d_world_node_reparent_args_t", (uint)sizeof(Native.sr_3d_world_node_reparent_args_t)));
				found.Add(("sr_3d_world_node_reparent_args_t.parent", (uint)((byte*)&at.parent - (byte*)&at)));
				found.Add(("sr_3d_world_node_reparent_args_t.in_place", (uint)((byte*)&at.in_place - (byte*)&at)));
			}
			{
				Native.sr_3d_world_node_reparent_to_bone_args_t at;
				found.Add(("sr_3d_world_node_reparent_to_bone_args_t", (uint)sizeof(Native.sr_3d_world_node_reparent_to_bone_args_t)));
				found.Add(("sr_3d_world_node_reparent_to_bone_args_t.bone", (uint)((byte*)&at.bone - (byte*)&at)));
				found.Add(("sr_3d_world_node_reparent_to_bone_args_t.in_place", (uint)((byte*)&at.in_place - (byte*)&at)));
			}
			{
				Native.sr_3d_world_draw_args_t at;
				found.Add(("sr_3d_world_draw_args_t", (uint)sizeof(Native.sr_3d_world_draw_args_t)));
				found.Add(("sr_3d_world_draw_args_t.z_buffer", (uint)((byte*)&at.z_buffer - (byte*)&at)));
				found.Add(("sr_3d_world_draw_args_t.camera", (uint)((byte*)&at.camera - (byte*)&at)));
				found.Add(("sr_3d_world_draw_args_t.run", (uint)((byte*)&at.run - (byte*)&at)));
			}
			{
				Native.sr_assets_error_t at;
				found.Add(("sr_assets_error_t", (uint)sizeof(Native.sr_assets_error_t)));
				found.Add(("sr_assets_error_t.kind", (uint)((byte*)&at.kind - (byte*)&at)));
				found.Add(("sr_assets_error_t.reason", (uint)((byte*)&at.reason - (byte*)&at)));
				found.Add(("sr_assets_error_t.value", (uint)((byte*)&at.value - (byte*)&at)));
				found.Add(("sr_assets_error_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_assets_error_t.index", (uint)((byte*)&at.index - (byte*)&at)));
				found.Add(("sr_assets_error_t.id", (uint)((byte*)&at.id - (byte*)&at)));
				found.Add(("sr_assets_error_t.name", (uint)((byte*)&at.name - (byte*)&at)));
				found.Add(("sr_assets_error_t.part", (uint)((byte*)&at.part - (byte*)&at)));
				found.Add(("sr_assets_error_t.part_index", (uint)((byte*)&at.part_index - (byte*)&at)));
			}
			{
				Native.sr_assets_load_args_t at;
				found.Add(("sr_assets_load_args_t", (uint)sizeof(Native.sr_assets_load_args_t)));
				found.Add(("sr_assets_load_args_t.allocator", (uint)((byte*)&at.allocator - (byte*)&at)));
				found.Add(("sr_assets_load_args_t.error", (uint)((byte*)&at.error - (byte*)&at)));
			}
			{
				Native.sr_assets_entry_t at;
				found.Add(("sr_assets_entry_t", (uint)sizeof(Native.sr_assets_entry_t)));
				found.Add(("sr_assets_entry_t.type", (uint)((byte*)&at.type - (byte*)&at)));
				found.Add(("sr_assets_entry_t.name", (uint)((byte*)&at.name - (byte*)&at)));
				found.Add(("sr_assets_entry_t.asset", (uint)((byte*)&at.asset - (byte*)&at)));
			}
			{
				Native.sr_assets_write_args_t at;
				found.Add(("sr_assets_write_args_t", (uint)sizeof(Native.sr_assets_write_args_t)));
				found.Add(("sr_assets_write_args_t.names", (uint)((byte*)&at.names - (byte*)&at)));
				found.Add(("sr_assets_write_args_t.extra_names", (uint)((byte*)&at.extra_names - (byte*)&at)));
				found.Add(("sr_assets_write_args_t.extra_names_count", (uint)((byte*)&at.extra_names_count - (byte*)&at)));
			}
			return found;
		}
	}
}
