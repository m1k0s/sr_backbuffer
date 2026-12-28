# Changelog

Changes to the library (`sr_backbuffer.h`, `sr_3d.h` and `nuklear_backbuffer.h`, which share one
version, `SR_BACKBUFFER_VERSION`) and to the platforms, apps and tools around it. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[semantic versioning](https://semver.org): before 1.0, a minor version may break the API. A change
to the pixels drawn is listed under Changed.

## [Unreleased]

### Added

- A sprite sheet can have a frame table (`sr_sprite_sheet_t::frames`). For each frame, the table gives the
  rectangle of the image that holds its pixels, and the position of that rectangle in the whole frame. An
  image can therefore leave out the empty edges of its frames and pack them tightly, as Unity's sprite atlases
  do, and drawing skips the edges. A sprite's position, size, anchor, scale and flips still apply to the whole
  frame. `sr_draw_sprite()`, `sr_3d_draw_sprites()` and picking all support frame tables.
  `sr_sprite_sheet_frame_size()` returns the size of the whole frame.
- Asset packs hold sprite sheets' tables, and `make_pack.py` and `apps/pack_viewer` show them. Older packs
  load as before. Builds from before this refuse a pack with a table.
- `MeshExporter.cs` leaves out the empty edges of sprites' frames, so they draw faster. It exports
  sprites with any pivot, which it refused unless it was at the centre or the bottom.
- `MeshExporter.cs`'s Export Asset Pack exports clips that change a `SpriteRenderer`'s sprite, which is how
  Unity animates 2D sprites. The sprites that a renderer's clips show become the frames of one sheet, so
  they must be in one texture or on one page of a sprite atlas: otherwise it refuses, naming them.
- `sr_3d.h` has simple particles, for fire, smoke, sparks and fountains.
  An emitter (`sr_3d_particles_emitter_t`) says how they are born, move, grow and fade;
  `sr_3d_particles_advance()` moves a system of them on, `sr_3d_particles_burst()` adds many at once,
  and `sr_3d_draw_sprites()` draws them. All its memory is allocated by `sr_3d_particles_create()`.
- `sr_3d_scene.h`: a node can hold particles (`SR_3D_NODE_KIND_PARTICLES`, `sr_3d_node_particles_t`), so a
  prefab can have a fire or an explosion. `sr_3d_world_advance()` advances them from the node's place,
  and `sr_3d_world_draw()` draws them in order with what else blends. Hiding a node empties it, and
  showing it starts it again. `sr_3d_world_node_particles()` gives a node's system to change,
  `sr_3d_world_node_burst()` adds to it, and animations change an emitter's rate, velocity and scales.
- Asset packs hold prefabs' particles, and `make_pack.py` and `apps/pack_viewer` show them. Older packs
  load as before. Builds from before this refuse a prefab with a particle node.
- `MeshExporter.cs`'s Export Asset Pack exports Unity's particle systems as particle nodes: their
  rate, bursts, lifetime, speed, size, shape, gravity, colour, texture sheet and fades, and a clip's
  curve on their rate. What sr_3d has none of, such as noise and colours that change, is left out
  with one warning for each system.
- `apps/particle_fountain`: a fountain of sparks that sways and changes colour, with bursts where asked.
- Ruin Dash lays obstacles in designed patterns of two to four from 500 units on, and harder ones up to 2,000,
  so that a run keeps getting harder. It stopped at 1,000. The course to 500 units is the same for a seed as before.
- Textures can have mipmaps, so that far or slanted surfaces no longer shimmer.
  `sr_pixmap_create(w, h, NULL, allocator, pixel_allocator, .mipmapped = true)` makes a pixmap whose
  smaller levels follow its rows in the same buffer, `sr_pixmap_update_mipmaps()` averages them from
  its pixels, and `sr_pixmap_mipmap()` gives a level as a pixmap to draw into. An
  `sr_backbuffer_t` of an app's own has them by its new `mipmaps_count`. sr_3d chooses a level for each
  run of 32 pixels with perspective correction, and for each triangle without; a size must be powers
  of two. Sprites and `sr_draw_image()` draw the whole image as before.
- Asset packs hold textures' mipmaps, in every pixel format. Builds from before this load such packs and
  draw without them. `MeshExporter.cs` exports the mipmaps of textures whose import settings generate
  them, in packs and headers, and warns of those whose size isn't powers of two.
- `MeshExporter.cs` stores a skinned mesh once in a pack for all its instances that rest alike, such as a
  prefab's and those in a scene, rather than once each, and a pack no longer depends on the order in
  which its assets were selected.
- `pack_viewer` draws a texture with its mipmaps or without, to compare, and shows each level. It
  makes them for a pack that has none.
- `pack_viewer`'s inspector lists the bones of a mesh with a skin, each with the nodes that hang from it.
  A click on one shows its position, rotation and scale as the mesh is posed now, blends between clips
  included, and chooses its line in the Animation panel, where a click on a bone's line opens it.
  A right click in that panel's graph pauses the clip at the key frame under the pointer.
- A desktop's `--script` has `command TEXT`, which gives the app the rest of the line as an
  `APP_EVENT_COMMAND`, for commands of the app's own. `pack_viewer` has `command select NAME`, which
  selects a node by the name that the hierarchy shows.
- A desktop's `--script` can click, move to and drag from a control by its name, such as `click "Orbit"` or
  `click "minimize" in "Animation"`, rather than a position, and `targets` lists the names. A name that
  isn't in view stops the script. An app supports it with `app_config_t::find_target` and `list_targets`,
  as `pack_viewer` does. For Nuklear's widgets, `nk_backbuffer_widgets_init()` records where they are,
  `nk_backbuffer_find_widget()` finds one by its text or the label to its left,
  `nk_backbuffer_list_widgets()` lists them, and `nk_backbuffer_name_widget()` and
  `nk_backbuffer_name_part()` name those without a text. A tree's arrow is `NAME/expand`. It is built in with `NK_BACKBUFFER_WIDGETS`, which
  builds with `REPORT_SNAPSHOT` set.
- `sr_hash_string()` returns the hash of a string that `sr_assets_hash()` gives as an asset's id.
- `MeshExporter.cs` exports how a Unity material's shader blends, writes depth and culls: additive
  materials add (`SR_3D_BLEND_ADD`), those that blend by alpha have an alpha pixmap and their colour's
  alpha as their transparency, and `ZWrite Off` and `Cull Off` export too. It warns of blends that
  sr_3d can't do. In a pack, what Unity draws after its opaque queues has a layer after theirs.
- `sr_backbuffer_identify()` tells an `sr_backbuffer_t` that an app defines itself, such as an alpha
  pixmap, from another image that was in its memory before, so that a banded display and
  `nk_backbuffer_changed()` don't take it for that one. `sr_font_identify()` does the same for an
  `sr_font_t` that an app defines itself, and is called again after changing a font's glyphs.
- `sr_3d_mesh_identify()` tells an `sr_3d_mesh_t` whose arrays an app has changed in place, or put
  in memory that held another mesh's, from the mesh as it was: a banded display otherwise leaves
  the old one on the screen, which builds with assertions check. `sr_3d_mesh_compute_extents()`
  calls it, and `sr_assets_load()` does for a pack's meshes. `sr_3d_mesh_t` has a `serial` at its
  end for it, internal.
- Probes can feed a profiler that shows a timeline. In `-DSR_PROBE_HOOKS=1` builds each run of a
  probe calls `sr_probe_hook_begin()` and `sr_probe_hook_end()`, which the program defines, with or
  without `SR_PROBES` counting them. `sr_probe_t` says which function, file and line a probe is in.
  The library, the platforms and the demo have probes around a frame's stages and the thread
  pool's jobs, which `-DSR_PROBES=1` builds count too. `SR_CLEANUP()` and `SR_ATOMIC_ADD32()` are
  new compiler shims.
- `pack_viewer` lists a pack's materials and textures, with or without names. A click opens one in the
  inspector: a material to edit, a texture as a large picture. The inspector also shows how many
  triangles a mesh has, and whether it has normals, texture coordinates and colours, and edits the
  scale and offset of a material's texture coordinates, with a picture of the texture as they place it.
  It lists sprites, sprite sheets, fonts and animation clips too: a sprite or a sheet opens with a picture
  of any of its frames, and a font with all its characters. A click on a clip plays it, on what is shown
  if that has the clip, or else on the mesh, prefab or scene that does, and selects and frames it.
  What an animation changes of a node, its light or its materials shows in the inspector as it plays,
  and a sprite's node shows its sprite, with the frame to edit.
  Its `anim_test` pack has sprites, signs whose materials move and lights, and it has a pack of fonts.
- The desktops' builds can send the probes to [Tracy](https://github.com/wolfpld/tracy), which shows
  each frame's stages on every thread on a timeline, live: `build.sh --tracy DIR` (`build.bat`,
  `run.sh`), where `DIR` is a checkout of Tracy. MSVC's cl can't build it.
- An ESP32 board can record the probes of a few seconds' frames, on both cores, and
  `tools/board.py ENV --trace FILE.json` writes them as a timeline that Perfetto opens, and that
  Tracy's `tracy-import-chrome` converts for its viewer. `-DREPORT_TRACE=1` builds do it.
- A desktop app can record the same timeline as a board, for Perfetto: `build.sh --trace` (`build.bat`,
  not with MSVC's cl) builds in the recorder, and the app's `--trace FILE.json` writes the probes of
  every thread for a few seconds (`--trace-after`, `--trace-seconds`), of a scripted run too.
- The timelines, Tracy's, a desktop's and a board's, show what the platform's default allocator allocates and
  frees, and the bytes it holds.
- `sr_3d_z_buffer_read()` copies the depths of a rectangle of a z-buffer into the caller's memory, to
  find which pixels a mesh drawn into it covers, or how far away they are, without its internal
  fields. `pack_viewer`'s outline uses it.
- Animations' channels can hold each key frame's values until the next, rather than blend them:
  `SR_3D_NODE_CHANNEL_STEPPED`, combined with any property of `sr_3d_node_channel_t`. A texture that
  flips through pictures then needs one key frame for each, and doesn't slide while one clip blends
  into another. Asset packs can hold such channels; builds from before this refuse such packs.
  `m3g_to_header.py` makes stepped channels of what only jumps, and `pack_viewer` and
  `make_pack.py --dump` show them. `MeshExporter.cs` makes them of materials, lights and cameras whose
  curves only step, in every clip of their Animator, with one key frame a jump rather than two.
- `sr_assets_load()` can say why it refuses a pack: `sr_assets_load(data, size, allocator, .error =
  &error)` fills an `sr_assets_error_t` with the kind of failure (another format version or
  `SR_FIXED_SHIFT`, a truncated pack, no memory, an invalid asset), the check that failed, its value,
  and which asset and part of it. `sr_assets_error_text()` writes it as a line of text, which
  `make_pack.py`, `pack_viewer`, `scene_raid` and `ruin_dash` show. `sr_assets_load()` is now a macro
  over `sr_assets_load_with_args()`; calls to it stay as they are.
- A desktop app built with `-DREPORT_SNAPSHOT=1` runs a script with `--script FILE` (`-` for
  stdin): a command a line gives it clicks, drags, the wheel, touches and keys, lets frames run and
  writes PNGs, as many as wanted in one run. The app's clock moves on a 60th of a second a frame and
  the window's own input is ignored, so that a script makes the same frames every run
  (`docs/scripting.md` lists the commands).
- `tools/board.py ENV --fps --app APP` times an app's frames on a board, with vsync off
  (`-DVSYNC_FPS=0`, new). It takes `--against REV`, `--against-lib REV`, `--pads` and `--input`, so
  that two builds of an app can be compared in one run, as the perf suite's could. `--step MS` moves the
  app's clock on by MS milliseconds a frame (`-DCLOCK_STEP_MS`, new), so that every build of an app that
  plays itself draws the same frames, still stretches included.
- `tools/board.py --input @FILE` reads a board's input from a file, and `--input` takes a step a line
  and comments (`#`) as well as steps separated by semicolons, so that one file of waits, keys,
  touches and drags works both on a board and with a desktop's `--script`.
- Animations can change a light's colour (`SR_3D_NODE_CHANNEL_LIGHT_COLOR`), and a camera's field of
  view (`SR_3D_NODE_CHANNEL_CAMERA_FOVY`) and near and far planes (`_CAMERA_PLANES`). Instances of
  such a prefab have lights and cameras of their own from the start.
  `sr_3d_world_node_unshare_light()` and `sr_3d_world_node_unshare_camera()` give any light or camera
  node its own copy, for a game to flicker or zoom, and `sr_3d_world_node_t::object` then points to
  the copy. Asset packs can hold these channels; builds from before this refuse such packs.
- `m3g_to_header.py` converts animated lights' colours and intensities, and animated cameras' fields
  of view and planes, which it dropped. `pack_viewer`'s Animation panel shows them, and its inspector
  changes the colour of the chosen light alone, not of every node that shares it.
- `MeshExporter.cs` exports clips that animate lights' colours, intensities and whether they are
  enabled, and cameras' fields of view, orthographic sizes and planes. It warns of what else clips
  animate of them, such as a light's range or spot angle.
- Nodes of a world can have materials of their own. `sr_3d_world_node_unshare_material()` gives a node
  its own copy of one of its mesh's materials, to recolour, fade or scroll a part of that node alone,
  and `sr_3d_world_node_material()` returns the copy if there is one. Animations can change
  materials' properties: `SR_3D_NODE_CHANNEL_EMISSIVE`, `_DIFFUSE`, `_SPECULAR`, `_SHININESS`,
  `_TRANSPARENCY`, `_TEXCOORD_SCALE` and `_TEXCOORD_OFFSET`, each of the submesh that
  `sr_3d_node_channel_t::submesh` names (it was `reserved`). Instances of such a prefab have copies
  from the start. Asset packs can hold these channels; builds from before this refuse such packs.
- `m3g_to_header.py` converts the animation of materials and textures, which it dropped: textures
  that scroll, scale or flip through pictures, and materials' colours, shininess and alpha. One that
  lasts as long as the nodes that its AnimationController moves plays in their clip, and any other
  in a clip of its own. Textures that turn stay as stored. `pack_viewer`'s Animation panel has a
  line for each submesh whose material changes, with a graph of each property.
- `MeshExporter.cs` exports clips that animate materials to asset packs: a texture's tiling and
  offset, and the diffuse, specular and emissive colours and shininess, and the alpha of a material
  that blends in Unity. As in Unity, a curve changes every material of its renderer that has the
  property. Textures flip on stepped keys and scroll through a clip's loop without sliding back. It
  warns of properties that it doesn't export, and of colours and textures with curves of only some
  components, whose others Unity takes as 0.
- Several lights, and omni, spot and ambient ones. `sr_3d_draw_mesh()`, `sr_3d_prepare_mesh()` and
  `sr_3d_prepare_meshes()` take an `sr_3d_lighting_t`: an ambient light and up to
  `SR_3D_MAX_LIGHTS` (4) others, each directional, omni or spot (`sr_3d_light_t::type`), the last
  two fading with distance as M3G's do. `sr_3d_mesh_instance_t::lighting` gives an instance lights of its own.
  Scenes lit by one directional light take up to about 2% longer than before on the ESP32-S3.
- `sr_3d_world_draw()` lights each mesh with its world's ambient lights, added up, its directional
  lights and the omni and spot lights that reach it, the strongest there if they are too many.
  `sr_3d_world_lighting()` gives the same lights for what is drawn outside the world.
- `sr_3d_sprite_instance_t::scale` multiplies a sprite's width and height, so that instances of one
  sprite can differ in size and change it over time. It is 0 by default, which means 1. Sprites
  drawn at their frame's pixel size ignore it.
- `sr_3d_world_node_sprite_instance()` returns a sprite node as the world's last draw placed and
  scaled it, to draw or pick it again in another way, such as for an outline.
- Animations can change whether a node can be picked: `SR_3D_NODE_CHANNEL_PICKABLE`, held between key
  frames as visibility is. Picking ignores visibility and fades, so a node that a clip hides or
  fades out could be picked until the game cleared its `pickable`. Asset packs can hold the channel;
  builds from before this refuse such packs. `m3g_to_header.py` converts animated picking, which it
  dropped, and `pack_viewer`'s Animation panel shows it.
- Fades from Unity: `SrFade`, a component that fades a GameObject and what is under it.
  `MeshExporter.cs` exports it to asset packs as its node's fade, and as a channel where a clip
  animates it. Unity shows the fade on materials that blend. Sync Exporter From... installs it in
  `Assets/SrBackbuffer/`; copy the new `sync/` into the project before syncing.
- `sr_3d_draw_mesh()` can draw single submeshes with other materials: `.materials` takes an array of
  a pointer per submesh, NULL for the submesh's own. The array and the materials are copied, so a
  material can change as soon as the call returns, which lets instances of one mesh each scroll,
  fade or recolour a part of it.
- Materials can scale and offset their texture: `sr_3d_material_t::texcoord_scale` and
  `texcoord_offset`, for u and v. Changing the offset scrolls the texture, and meshes can share
  geometry while tiling a texture differently. Both are 0 by default, which changes nothing. Asset
  packs store them; packs from before load as they did, and older builds load new packs without
  them.
- `MeshExporter.cs` exports the tiling and offset of a Unity material's texture, as
  `texcoord_scale` and `texcoord_offset`, where it ignored them before. The texture repeats
  (`texture_wrap`) along an axis that they take past its edges, if its wrap mode in Unity is Repeat
  and its size a power of two. It warns of what it can't match: other sizes, which are clamped, and
  the mirrored wrap modes. Colours baked from a texture take them too. Other materials export as
  before.
- `MeshExporter.cs` exports meshes whose own texture coordinates go below 0 or above 1, which came
  out wrong without a warning. They are moved by whole repeats of the texture to start from 0 up,
  and `texcoords0_scale` is set to hold them. The texture repeats where they pass its edges, by the
  same rules as for a material's tiling; in an asset pack, it then repeats for every mesh that
  shares the material. Baked colours wrap around too. It warns of what it can't match, and refuses
  coordinates beyond the library's range. Meshes whose coordinates are from 0 to 1 export as before.
- An automatic pixel size on the desktops: `app_config_t::pixel_size` 0, the default, shows each
  backbuffer pixel at the scale of the display the window is on, 2 screen pixels across on a
  Retina display and 1 on one of ordinary density. On macOS, where the default was always 2, and
  on Windows, it changes when the window moves to a display of another scale. Command-0 on macOS
  and Ctrl-0 elsewhere return to it from Command- or Ctrl-1 to 4's fixed sizes.
- Several animations of a prefab can be played on the same node, if they have the same number of
  clips. They share the node's animator: `sr_3d_world_node_play()` switches them all, and pausing,
  seeking or changing the speed of `sr_3d_world_node_animator()` applies to them all. Asset packs
  can hold them too; builds from before this refuse such packs. `m3g_to_header.py` uses this to
  store each node of a character with several clips at its own key frames, which makes those files
  much smaller.
- Listing a pack's assets: `sr_assets_count()` returns how many named assets of a type a pack
  holds, and `sr_assets_at()` returns each of them with its id, in order of id. Viewers and tools
  use them to show what a pack contains.
- Optional names in asset packs, off by default. `sr_assets_write_with_args(..., .names = true)`
  stores the names of a pack's ids, both the entries' names and any `extra_names`, such as node
  names. `sr_assets_name()` looks a name up by its id. `make_pack.py --names` writes names and
  names a prefab's or scene's own clips `<prefab>/<clip>`. The clips of a listed prefab that is also
  a scene's environment are named once, for the prefab. Passing `-` as IDS writes no ids header.
  Packs without names are unchanged, and older builds load packs with names by skipping the names.
- `MeshExporter.cs` writes those names too when Assets > Export Asset Packs With Names is ticked, so
  that `pack_viewer` shows the names in packs exported from Unity. It is off by default. A clip whose
  name another clip of its prefab or scene already has is named `<prefab>/2/<clip>`, and so on.
- An app's resources now include a list of themselves. Every build adds `manifest.txt` to them
  (`build.c` on the desktops, `pack_resources.py` on the boards), with one file name per line,
  because an app cannot list a folder. An app's own `resources/` must not contain a
  `manifest.txt`.
- `pack_viewer`, a desktop app for inspecting the asset packs in its resources. It shows their
  scenes, prefabs and meshes with their animations, a hierarchy of the world's nodes and an
  inspector for editing a node, in Nuklear windows over an orbit camera. Packs written with names
  show them; other packs show ids.
  The inspector lists a mesh's materials, and one chosen opens below the list to be edited, in
  three groups: material (transparency, colours, shininess and texture), polygon (culling and
  shading) and compositing (blending, colour and depth writes, depth test, depth offset and layer).
  The Animation panel shows the playing clip's key frames, read-only: a timeline with a line for each
  node or bone, thick where it changes, and a graph of the chosen one's position, rotation, scale,
  visibility, fade or sprite frame with its values at the clip's time or at a key frame. It shows the
  animation that changes the selected node, even when that is played on another.
  Cmd+Z, or Ctrl+Z off the Mac, undoes the inspector's edits, and with shift redoes them.
  The left button selects, the right turns the camera, the middle, or shift with the right, moves it
  and the wheel zooms. A double click on a node, in the world or in the hierarchy, moves the camera
  to have it in the middle, as large as fits.
  What is selected is outlined, with handles to drag it along its axes or two at a time. A gizmo
  shows the world's axes: a click on one turns the camera to look along it, and on its cube changes
  between perspective and isometric.
- `MeshExporter.cs`: a material tagged `(Ignore Vertex Colors)` draws white rather than in its
  model's vertex colours, which Unity's importer can't drop. A mesh with more than 256 colours
  no longer exports, rather than exporting a pack that doesn't load or a header whose colour
  indices wrap.
- `MeshExporter.cs` warns when a textured material's triangles have vertex colours that aren't
  white, which tint its texture where Unity's own shaders ignore them, and suggests
  `(Ignore Vertex Colors)`. What is exported doesn't change.
- Drawing some of a mesh's submeshes in sr_3d: `sr_3d_draw_mesh_args_t::submeshes`, a bit each,
  0 for all, with the same field in `sr_3d_mesh_instance_t` for lists, so that a mesh's blended
  submeshes can be drawn after everything opaque. Code that fills in an `sr_3d_mesh_instance_t`
  field by field must set `submeshes` to 0. A mesh has at most 32 submeshes
  (`SR_3D_MESH_MAX_SUBMESHES`): drawing one with more asserts, and `sr_assets_load` refuses it.
  `sr_3d_material_blends()` says whether a material blends.
- `sr_3d_clear(backbuffer, z_buffer, 0, .z_buffer_only = true)` clears the z-buffer alone and
  leaves the pixels, for a pass drawn over what the frame already holds, such as a weapon or a 3D
  HUD over the world. Into a display's backbuffer it is deferred between the meshes before and
  after it, so that one `sr_display_wait()` still prepares them all, and a banded display clears
  each band between its passes. A z-buffer takes a byte more a row.
- `sr_3d_clear`'s `.image` takes an image of any size, stretched to the whole backbuffer as
  `sr_draw_image()` scales, a keyed one's key left, and still deferred. One of the backbuffer's
  size draws as it did.
- `sr_3d_scene.h`, the start of a scene graph over `sr_3d.h`, in a header of its own: its types
  (prefabs of nodes and their animations, scenes, worlds and handles), `sr_3d_world_create()`,
  `sr_3d_world_destroy()` and `sr_3d_world_node()`. Nothing plays a world's animations yet.
- A prefab's nodes set only what they need, as a field left 0 is its default: a node of a kind and an
  object is drawn opaque, in every scope, where its instance is. Node 0 stands for the instance's
  group and is left all 0, so a parent of 0 is the group and a scene's camera of 0 is none. A node
  hangs from a bone with `SR_3D_NODE_ON_BONE` and an animation poses its skin with
  `SR_3D_NODE_SKIN_POSED_BY_ANIMATION`. Nodes have a `fade`, 0 for opaque and 255 for invisible.
- The scene graph's tree: `sr_3d_world_instantiate()` puts a prefab under any node of a world,
  `sr_3d_world_node_add()`, `_remove()`, `_reparent()` and `_reparent_to_bone()` change the tree,
  `sr_3d_world_node_next()` walks it, and `sr_3d_prefab_node_find()`, `sr_3d_world_instance_node()` and
  `sr_3d_world_node_find()` find nodes by id. `sr_3d_world_create()` instantiates the scene's
  environment and takes its camera.
- `sr_3d_world_node_reparent(world, sword, world->root, .in_place = true)` keeps a node where it is
  in the world as it changes parent, such as a sword dropped from a hand. Without it, the node
  keeps its placement. `sr_3d_world_node_reparent_to_bone()` takes it too.
- `apps/scene_raid`: a game loop over a scene graph, its scene and prefabs in an asset pack that Unity
  exported: an arena, from Kenney's Mini Arena, whose gates and trophy the game finds, soldiers
  instantiated at the gates, a sword or a spear on a soldier's hand that it drops where it is,
  soldiers' animation events, and taps picked by scope against hidden boxes.
- The scene graph's world transforms: `sr_3d_world_node_transform()` gives where a node is in the
  world, from its ancestors' placements, or the pose of the skin whose bone it hangs from.
- Drawing a scene graph's world: `sr_3d_world_draw()` draws its meshes and sprites through its
  camera node, or a camera of the caller's, with its first directional light, its fog and its clear
  to a colour, by visibility and scope and faded, each with its ancestors'. The demo's
  `test_scene_graph` shows it.
- The scene graph's drawing order: `sr_3d_world_draw()` draws by layer, in a layer what is opaque
  and then what blends from back to front, whatever order the nodes were made in. A mesh whose
  materials differ in layer or kind is drawn in parts, so that a tree behind a car is seen through
  its windows. The demo's `test_scene_order` shows it.
- Picking in a scene graph's world: `sr_3d_world_pick()` gives the nearest mesh or sprite node at a
  point of the last draw's viewport, among those that are pickable and whose scope meets the one
  given. Hidden ones can be picked, so that a simple mesh can stand in for a detailed one. A draw
  therefore places hidden nodes too: clear `pickable` as well as `visible` to have it skip them.
- A scene graph's background image, stretched to the backbuffer, and `SR_3D_SCENE_CLEAR_Z_BUFFER`,
  which draws a world over what is drawn already, such as a weapon or a 3D HUD over another world.
  The demo's `test_scene_over` shows both.
- Animation in a scene graph's world: each instance has animators of its own for its prefab's
  animations, its first clips playing. `sr_3d_world_advance()` moves them on and writes what they
  animate into the nodes, `sr_3d_world_node_play()` plays a clip, shown at once, and
  `sr_3d_world_node_animator()` gives a node's animator, for its events and speed. An animation can
  pose a mesh's skin. The demo's `test_scene_animation` shows it.
- A prefab's animation with no channels and no clips plays those of the mesh whose skin it poses,
  the first if it poses several, so a character's can be a constant that gives its node alone, in a
  header or a pack. Such an animation had no animator.
- The perf suite times a scene graph's worlds of 103 and 353 nodes against the same draws by hand,
  placing their nodes alone, and advancing animators that play, have finished or are paused.
- `tools/assets/make_pack.py` packs prefabs and scenes from headers that list them
  (`<NAME>_PREFABS(X)`, `<NAME>_SCENES(X)`), and writes their ids, the ids of the nodes' names
  (`<NAME>_NODE_NAMES`) and each prefab's clips' indices for `sr_3d_world_node_play()`, from
  `<PREFAB>_PREFAB_CLIP_NAMES` or the names of the clips of the mesh whose skin its animation
  poses. It refuses a node id without a name, a name no node has and a name for two values, and
  writes nothing then. `--compare` checks prefabs and scenes, and `--view` draws each scene through its
  camera and each prefab framed. `tools/assets/check_make_pack.py` checks it.
- Prefabs and scenes in asset packs, `SR_ASSETS_TYPE_PREFAB` and `SR_ASSETS_TYPE_SCENE`: a scene
  graph's nodes, cameras, lights, animations, fog and background, with the meshes and sprites they
  hold. Nodes, cameras, lights and fog are read in place: an `sr_3d_node_t` holds an index in its
  prefab's tables of meshes, sprites, cameras and lights. `sr_assets_load` refuses a pack with one
  that breaks what `sr_3d_scene.h` asks, such as a parent after its child, a scale of 0 or a bone
  its parent doesn't have. Packs from before load, and older builds load new ones without them.
  `sr_assets.h` now includes `sr_3d_scene.h`, whose implementation only a program that uses worlds
  needs.
- Layers on materials and sprites, `sr_3d_material_t::layer` and `sr_3d_sprite_t::layer`: -63 to
  63, lower ones drawn first, 0 by default, for code that orders what it draws, as M3G's
  Appearance has. sr_3d's own draw calls don't read them. Asset packs keep them: a pack from
  before loads with 0, and older builds load a new one, without them. `sr_assets_load` refuses a
  layer out of range.
- `MeshExporter.cs`: Assets > Export Asset Pack... writes the selected prefabs and models as
  prefabs (`sr_3d_scene.h`) and the selected scenes as scenes, rather than flattening them: each
  GameObject a node with its placement, its mesh in its own space and written once for the nodes
  that share it, its sprite, camera (the scene's own the one tagged MainCamera) or light, its
  layer as its scope, and inactive ones hidden; a scene's camera's clear and background colour,
  and its linear fog. A tagged GameObject's id is its name's hash, which the ids header defines
  (`<PREFIX>_NODE_<NAME>`), and untagged groups that change nothing are folded into their
  children, as each node costs a draw its placing. An Animator's or Animation's clips become an
  animation on its node, sampled on the nodes under it as channels of what they change, with
  the key frames a blend doesn't reproduce; its skins' meshes have the same clips and are posed
  by it (`SR_3D_NODE_SKIN_POSED_BY_ANIMATION`), and the ids header gives each clip's index
  (`<PREFIX>_PREFAB_<NAME>_CLIP_<CLIP>`). A skin's bones aren't nodes: a GameObject under one is
  a node on that bone (`SR_3D_NODE_ON_BONE`), such as a hand to hold a sword. Export Asset Pack
  (Flattened)... exports as before. Every export gives a material the layer of its render queue,
  less its queue's base (Geometry+1 is 1).
- `tools/assets/m3g_to_header.py` converts M3G's sprites (Sprite3D), which it skipped: each that
  differs from the others becomes an `sr_3d_sprite_t`, listed by `<NAME>_SPRITES(X)` in draw
  order (by layer, opaque before blended), and `make_pack.py` packs, compares and views them. Its
  image is a texture as a mesh's is, keyed or an alpha pixmap by its blending; its crop a sheet
  of it, or past the image's edge or mirrored an image of its own, cut out outside. A scaled
  sprite's size is its node's scale, an unscaled one's its crop's. A file of sprites alone
  converts. Crop animation is reported, as dropped.
- `tools/assets/m3g_to_header.py` converts an M3G file to a scene (`sr_3d_scene.h`) when it holds
  a World, and to a prefab when it doesn't, rather than flattening it: its nodes with their
  placements, each mesh in its node's space and written once, each sprite placed by its node and
  its alpha factor the node's fade rather than its texels', cameras, every light, the
  Background as the scene's clear, colour and image, the fog most submeshes use, layers on
  materials and sprites, and alpha factors as nodes' fades. A node's id is the hash of its name
  from the authoring tool's table, which `<NAME>_NODE_NAMES` lists for `make_pack.py`. A node
  whose transform shears is split in two. Groups without a userID that nothing changes are folded
  into their children, and with `--fold` named ones too, as each node costs a draw its placing.
  Animation is dropped until nodes play it; `--flatten` converts as before, animation included. `make_pack.py --view` draws the scene.
- `tools/assets/m3g_to_header.py` animates a scene's or a prefab's nodes rather than dropping
  their animation: what of a node's translation, orientation, scale, visibility and alpha factor
  changes becomes its channels, the node placed as it is at time 0, so a mesh that moves whole has
  no skin and keeps its positions' precision and a node its non-uniform scale. Each node keeps
  the key frames it needs, and nodes merge into one animation, played on the first of them,
  while that costs at most a quarter more. Each AnimationController is a clip: controllers over
  the same nodes, as a character's actions, are one animation's clips, on the nodes' common
  ancestor, named after their userIDs in `<NAME>_PREFAB_CLIP_NAMES` (or `_SCENE_`); the others
  play from instantiating. A SkinnedMesh's skin has its group's clips and is posed by its animation.
  `make_pack.py --view --time SECONDS` draws worlds that far into their animations.
- `make_pack.py` names a scene's clips, `<PREFIX>_SCENE_<NAME>_CLIP_<CLIP>`, from
  `<NAME>_SCENE_CLIP_NAMES`, as a prefab's; an animation that only poses skins, whose mesh's clips
  have no names, takes its turn in either list.
- A desktop snapshot or recording takes `--snap-size WxH`, which keeps the backbuffer at that
  size for the whole run, whatever the window and the display it is on, so that an app that
  follows the window makes the same frames on every display.
- Alpha pixmaps, `sr_backbuffer_type_alpha`: images drawn from whose texels
  (`sr_alpha_texel_t`, made with `sr_alpha_texel()`) hold a colour premultiplied by its alpha
  and the alpha in 8 bits, in 32 bits each. `sr_draw_image()` and `sr_draw_sprite()` blend them
  over the backbuffer, unscaled, scaled to the nearest texel or with `SR_DRAW_BILINEAR`, which
  blends four texels' colours and alphas alike, and mirrored, as colour + (1 - alpha) * pixel,
  saturated. On 565 the weight takes 5 bits, dithered under `SR_DITHER`. A texel of alpha 0
  isn't drawn.
- Alpha pixmaps in asset packs: `sr_assets_load` gives a texture of the pack's alpha texels,
  read in place in `SR_PIXEL_RGB565_SWAPPED` builds and converted as it loads in others, and
  `sr_assets_write` writes them, their colour as 565 and their alpha in 8 bits. A font's image
  can't be one. `tools/assets/m3g_to_header.py` draws M3G's blending rather than drawing it
  opaque: a texture with graded alpha whose appearance blends becomes an alpha pixmap, its colour
  premultiplied and, for 565, error-diffused; one with only 0 and 255 a key, which reads nothing
  behind it. A Material's diffuse alpha (or the vertex colours' alpha they all share), times the
  node's alpha factor as stored, becomes the material's transparency, and BLEND_ALPHA_ADD
  `SR_3D_BLEND_ADD`. A mesh's opaque submeshes come before its blended ones in each layer.
  Animated alpha factors and modulate blending are reported, as dropped. `check_m3g.py` checks
  these choices on synthetic textures.
- Blended sprites in sr_3d. A sprite drawn from an alpha pixmap blends, its texels of alpha 0
  cut out of colour, depth and picking as a key is. `SR_3D_BLEND_ADD` in
  `sr_3d_sprite_t::compositing` adds a sprite's colour, for glows and sparks.
  `sr_3d_sprite_instance_t::fade`, 0 to 255, fades any sprite towards invisible at 255, which
  draws nothing. Fog fades a blended sprite towards the fog's colour times its alpha, and an
  added one towards black. For scanline functions of the caller's, `sr_backbuffer.h` gives the
  blend: `sr_blend_alpha_texel()`, `sr_blend_alpha_store()`, `sr_alpha_texel_fade()`,
  `sr_alpha_dither_offsets()`, `sr_coverage_spread()`, `sr_spread_scale()`, `sr_spread_add()`
  and `SR_ALPHA_TEXEL_ALPHA()`.
- Blended meshes in sr_3d. `sr_3d_material_t::transparency`, 0 for opaque to `SR_FIXED_1` for
  invisible, lets what is behind a material show through; `SR_3D_BLEND_ADD` in a material's
  `compositing` adds its colour; and `sr_3d_draw_mesh_args_t::fade` (with
  `sr_3d_mesh_instance_t::fade` for lists) fades every material of a mesh out together, at
  `SR_FIXED_1` drawing nothing. A blended pixel is the lit colour scaled by
  (1 - fade) * (1 - transparency), plus what is behind it times 1 - that, or plus what is behind
  it as it is if added. Nothing is sorted: draw blended meshes after what they are in front of,
  usually with `SR_3D_DEPTH_WRITE_OFF`. A keyed map's key is still cut out, and fog fades a
  blended surface towards the fog's colour scaled the same, an added one towards black.
- Alpha pixmaps as sr_3d diffuse maps. A material whose `diffuse_map` is an alpha pixmap blends
  by its texels' alpha, times the fade and transparency if any, lit or as they are, added under
  `SR_3D_BLEND_ADD`. Its texels of alpha 0 are cut out of the colour and the depth, drawing depth
  alone too, as a key is; its specular highlight is scaled by the texel's alpha.

- `apps/procedural_worlds`: the two worlds of a small 3D graphics library from the Acorn
  Archimedes, ported to fixed point: a fractal landscape with a sea, and a plain scattered with
  blocks. Neither has an edge, and nothing is stored: each frame regenerates what the camera
  sees by recursive subdivision of a square round it, seeded from where each division is.
  Divisions out of view are dropped whole, detail follows distance with neighbours at most a
  level apart and stitched without cracks, and painting back to front needs no depth buffer. A
  division wholly inside a side of the screen passes its `SR_CLIP_CHECKED_*` bit down to
  `sr_fill_polygon`. The landscape is coloured by height, sand at the shore through grass and
  rock to snow, with steep slopes turning to rock, and only cliffs among the snow. Fog thickens
  with depth to the sky's colour at the far plane, so the world fades out rather than ending,
  and the top right shows the frames a second and the polygons filled a frame. The arrow keys,
  a drag or a board's buttons fly it; left alone, it flies itself.

- `tools/assets/m3g_to_header.py` converts M3G (JSR 184) files to mesh headers, a header a file,
  which `tools/assets/make_pack.py` packs. The scene is flattened: each mesh it renders is baked
  into the root's space, with its materials, textures, vertex colours, culling, shading and
  depth state. Skinned meshes and meshes under animated nodes become skins, with one clip each
  that plays the scene's animation from its start, sampled as M3G's `animate()` plays it, and
  morphing meshes are drawn at their initial weights. What sr_3d can't draw (blending, fog,
  sprites, cameras, animation of materials) is approximated or dropped and listed. External PNG
  and M3G references are followed. `make_pack.py` takes a header of several meshes, which
  `<NAME>_MESHES(X)` lists, naming their clips `<mesh>/0`.

- Clearing to a staged frame, in `sr_3d.h`: `sr_3d_clear` takes an image and a z-buffer by name
  (`.image`, `.depth`, in `sr_3d_clear_args_t`) and starts the frame from them instead of the
  colour and far, so that a scene's still part is drawn once and only what moves each frame. The
  depth is copied lazily, as the z-buffer is cleared, and a banded display redraws a band when
  either changes (`sr_3d_z_buffer_t::version`). `sr_3d_clear` is now a macro over
  `sr_3d_clear_with_args`.
- Drawing depth alone, in `sr_3d.h`: `sr_3d_draw_mesh`, `sr_3d_draw_sprites`, the
  `sr_3d_prepare_*` calls and `sr_3d_draw_triangle_list` take a NULL backbuffer with a z-buffer,
  and write the depth that drawing into a backbuffer would, with no colour and no light needed:
  depth kept to start later frames from.
- Picking sprites, in `sr_3d.h`: `sr_3d_pick_sprite` meets a sprite as a camera draws it,
  scaled or unscaled under either projection, and only where it draws a pixel, so a ray through
  a pixmap's chroma key or a bitmap's clear bits goes on to what is behind. Its hit's `t` is the
  sprite's depth, so one `sr_3d_hit_t` picks meshes and sprites alike, and `sr_3d_hit_t::texel`
  gives the frame's texel drawn there. `sr_3d_hit_texcoords` gives a mesh's texture coordinates
  at a hit, in the material that the mesh was drawn with. The test app's sprites scene selects a
  sprite at a press.
- Fonts in asset packs, in `sr_assets.h`: `SR_ASSETS_TYPE_FONT` gives an `sr_font_t`, its
  glyphs read in place and a pixmap or bitmap font's image a texture of the pack, and
  `sr_assets_write` writes fonts. `sr_glyph_t`'s layout is now part of the pack format.
  `tools/assets/make_pack.py` packs font headers as well as mesh headers, with
  `<PREFIX>_FONT_<NAME>` ids. Ruin Dash loads its fonts from `resources/ruin_dash_fonts.srpack`
  (19 KB), with the OFL beside it, rather than compiling them in.
- Thick outlines, in `sr_backbuffer.h`: `sr_draw_rect`, `sr_draw_circle`,
  `sr_draw_rect_rounded` and `sr_draw_arc` take an optional thickness by name after the colour
  (`sr_draw_circle(bb, flags, x, y, w, h, color, .thickness = 3)`), in from the shape's edge.
  Each draws one shape, antialiased with `SR_DRAW_ANTIALIAS` without seams; without it, the
  pixels whose centres are in the same band. The four are macros over `sr_draw_rect_with_args`,
  `sr_draw_circle_with_args`, `sr_draw_rect_rounded_with_args` and `sr_draw_arc_with_args`,
  which take `sr_draw_outline_args_t`: calls without a thickness are unchanged, but code that
  takes one of the four's address calls the `_with_args` function instead.
- `NK_BACKBUFFER_ANTIALIAS`, in `nuklear_backbuffer.h`: built as 1, the Nuklear renderer
  antialiases the edges of circles, rounded rects and arcs, filled or outlined at any thickness
  (`SR_DRAW_ANTIALIAS`). 0 by default, which draws as before. Thick lines, polygons, triangles
  and curves, and a thick arc's radii, stay aliased. The check driver's `nkantialias`
  configuration builds it.
- Probes, in `sr_backbuffer.h`: `SR_PROBE_BEGIN(name)` and `SR_PROBE_END(name)` around a part of
  a function count the ticks between them (`SR_PROBE_TICKS()`: CCOUNT's cycles on the ESP32) in
  `-DSR_PROBES=1` builds and are nothing otherwise. A `return` or `break` between them ends the
  probe there, and threads can run one at once, losing no counts. `sr_probe(i)` lists the probes that have run
  and `sr_probes_reset()` zeroes them. The perf suite logs each probe that ran under each entry
  (`perf: probe ...`), beside `perf_op`, its own probe around each call it times.
- Picking, in `sr_3d.h`: `sr_3d_camera_ray()` makes the ray through a point of a camera's
  viewport, perspective or orthographic, along which `t` is the depth from the camera, and
  `sr_3d_pick_mesh()` meets it with a mesh placed by its model transform, posed if animated,
  where the mesh is drawn (its culling). The hit (`sr_3d_hit_t`) gives the submesh, triangle,
  vertices and their weights, the point and normal in the world, and `t`, which also bounds
  the search, so picking meshes in turn finds the nearest. No inverse transform, no allocation.
  `test_3d_scene` selects a crate on a tap, drags the character along the floor and, on space
  or a long press, ray-traces itself by picking, a few milliseconds of rays a frame;
  `animated_crate` picks its crate; the perf suite ray-traces `test_3d_scene` (picks a second).
- Draw flags, given in the clip mask argument: `SR_DRAW_ANTIALIAS` antialiases a shape's edges,
  taken by `sr_draw_line()` and the outlines made of lines (`sr_draw_triangle()`,
  `sr_draw_polyline()`, `sr_draw_polygon()`, `sr_draw_curve()`, solid where segments join), the
  circles and ellipses, the rounded rects and the arcs, drawn and filled. Their antialiased edges lie on the pixels' outer edges, blended by each pixel's
  distance from the edge, and at a flat or narrow ellipse's tips by its width across the pixel;
  inside they are opaque spans, so the cost is in the edge. `sr_fill_triangle()` and
  `sr_fill_polygon()` take it too: a corner (x, y) is pixel (x, y)'s top-left corner, and each
  pixel is blended by the area of it inside, exactly except where edges cross, so a rect covers
  the same pixels as aliased and a thin stroke keeps its weight. Triangles that share an edge
  each blend it, so a shape built of them shows its seams. Scenes `aa_shapes`, `aa_polygons`
  and `aa_outlines` show them. `SR_ANTIALIAS 0` leaves antialiased drawing out of the build, and the flag is then
  ignored.
- `SR_DRAW_BILINEAR`, a draw flag for `sr_draw_image()` and `sr_draw_sprite()`: a scaled pixmap
  blends its four nearest pixels, dithered under `SR_DITHER`, in 32nds of a pixel on 565 (all
  three channels in one multiply) and 256ths on XRGB8888. Its chroma key blends as the pixels
  behind the image, so a keyed image's outline is smooth, and a sprite never reads outside its
  frame. `test_image_bilinear` shows it; the perf suite times it.
- Asset packs, `lib/sr_assets/`: textures, sprite sheets, sprites, materials, meshes and their
  clips in one file, read in place. `sr_assets_load` checks a pack and makes the library's own
  structs for it in one allocation; `sr_assets_get(assets, type, id)` finds one by the hash of
  its name (`sr_assets_hash`), and `sr_assets_unload` frees them. Assets share what they point
  to, and pixmaps are stored as `SR_PIXEL_RGB565_SWAPPED`, converted at load in other builds.
  `sr_assets_write`, built with `SR_ASSETS_WRITER`, writes packs from the library's structs.
  The test app's `test_3d_assets` draws the same from its structs and from a pack of them.
- Ruin Dash loads its meshes from `resources/ruin_dash.srpack` (89 KB, exported from Unity)
  rather than compiling their headers' data in; `tools/assets/make_pack.py` makes a pack and
  its ids header from generated mesh headers, and `--compare` checks a pack against headers.
- `MeshExporter.cs`: Assets > Export Asset Pack... writes the selected meshes, their clips,
  materials and textures into one asset pack, with a header of their ids and of each mesh's clip
  and bone indices. It also writes the selected sprites, sprite textures and sprite atlases as
  sprite sheets and `sr_3d_sprite_t`s, sharing a texture with the materials that use it. A
  texture's sprites laid out in a grid make one sheet of frames, and every other sprite a sheet of
  its own; an atlas's pages are textures. Sprites must be anchored at their centre or bottom
  centre, and an atlas packed without Tight Packing or Allow Rotation and readable.
- ESP32 boards turn their panel off after 5 minutes without a button press or a touch
  (`IDLE_SECONDS` in `main_esp32.cpp`, 0 for never), so that an AMOLED panel left on one
  picture doesn't burn in, and the board idles with its CPU at 80 MHz, its USB port still
  up. The app gets `APP_EVENT_SUSPENDED`, as a
  desktop's minimised window does. A press turns the panel on and sends
  `APP_EVENT_RESUMED`; the press itself never reaches the app. The test app's perf
  suite keeps the screen on.
- `platform_keep_screen_on(on)` in `platform.h`, for an app that needs the screen with no
  input, such as while a video plays: a board doesn't idle, the Mac and Windows don't sleep the
  display and Linux resets X's screen saver and inhibits the desktop's idle timer (GNOME's, KDE's)
  through `org.freedesktop.ScreenSaver` on D-Bus, with libdbus loaded only where it is installed,
  until it is set back. `platform_set_brightness(level)`,
  0 to 255 or `PLATFORM_BRIGHTNESS_SYSTEM`, sets a board's panel or backlight, and returns false
  on the desktops. `hello_platform` steps the brightness with B (a board's second button) and
  keeps the screen on with K.
- `app_config_t::vsync` paces ESP32 boards too, at 30 frames a second by default
  (`VSYNC_FPS` in `main_esp32.cpp`, up to 60), so the core idles between frames rather than
  drawing flat out. The T-Display-S3-AMOLED starts a frame on its panel's TE signal, every
  second refresh at 30; the other boards don't wire TE and wait on a timer. Apps that set
  `vsync` to false (`orbit_camera`, `animation_viewer`, `animated_crate`) draw flat out on
  boards as before; the test app is paced unless built with `-DDISPLAY_VSYNC=0`.
- Orthographic cameras in `sr_3d.h`, for isometric views and, later, a directional light's shadow
  map: `sr_3d_orthographic_init(projection, width, height, near, far)` sets up a camera that sees
  a box of width by height world units, as `glOrtho()` does. Its z-buffer holds depth spread
  evenly from the far plane to the near one, as fine at every distance, and what lies beyond the
  far plane is drawn at the farthest depth. Every material is drawn affine under it, which is
  exact there; fog, depth offsets and sprites work as under a perspective camera, sprites with a
  world size keeping it at any distance. The demo's `test_3d_orthographic` shows it.
- `SR_NEVER_TAKEN(condition)` in `sr_backbuffer.h`, beside the other compiler shims: GCC's and
  clang's `__builtin_expect_with_probability` with probability 0, the condition as it is on
  MSVC. Define it to spell it for another compiler.
- `SR_EVEN_ODDS(condition)` beside it: the same with probability 0.5.

- A depth offset in `sr_3d.h`'s materials, as M3G's `CompositingMode.setDepthOffset(factor,
  units)`: `sr_3d_material_t::depth_offset_factor` times a triangle's steepest depth change a
  pixel, plus `depth_offset_units` z-buffer steps, negative towards the camera, so that a decal
  drawn on a surface it lies on doesn't fight it for its pixels. Both 0, the default, is none.
  It is added once a triangle as a mesh is prepared, so pixels cost the same with it or without.
  The demo's `test_3d_depth_offset` shows it.
- A desktop app built with `-DREPORT_SNAPSHOT=1` records itself with `--record FILE
  [--record-seconds N]` (10 by default): every frame it sends, as raw RGB, at 60 frames a second
  of its own clock, which the recording moves on a frame at a time, so that the video plays at
  the app's speed however long the frames took and a run seeded from the clock is the same each
  time. It logs the ffmpeg command line that makes a video of it. `desktop_clock_us` and
  `desktop_clock_fix` (`platform_desktop.h`) keep the platform's own waits on the real clock.
  The README shows Ruin Dash playing itself (`-DRUIN_DASH_AUTOPLAY=1`), recorded so.
- Skinning in `sr_3d.h`. A mesh's `skin` (`sr_3d_skin_t`) puts each vertex on one bone or two
  blended by a weight (`sr_3d_skin_vertex_t`, those on one bone first), with key frames of each
  bone's transform from the mesh at rest to the pose in model space: a uniform scale, a rotation
  and a translation, 16 bytes a bone (`SR_3D_SKIN_BONE_SIZE`, `SR_3D_SKIN_SCALE_SHIFT`,
  `SR_3D_SKIN_ROTATION_SHIFT`). A pose and clips play it, and `sr_3d_skin_bone_transform` gives
  a bone's transform in a pose, to attach something to the bone. `sr_3d_mesh_compute_extents` poses a skin's
  vertices in every frame. A draw takes 108 bytes of scratch a bone. `test_3d_skinning` draws a
  column on three bones.
- `APP_EVENT_ZOOM` (`app_zoom_event_t`): a trackpad's pinch, as a scale to multiply what is shown
  by. macOS takes it from `magnifyWithEvent:`, Linux from XInput 2.4's gestures where the server
  has them (`build.sh` links `libXi` where `libxi-dev` is installed), and Windows from Ctrl with
  the wheel, which is what a precision touchpad's pinch sends, so it is no longer a scroll.
  `orbit_camera` and `animation_viewer` zoom on it, and `hello_platform` logs it.
- `platform_filesystem` gives the size of the file system one of the app's folders is on: its
  total, what is free and what the app may write, so that an app can tell whether a write will
  fit. The desktops ask the system (`statvfs`, `GetDiskFreeSpaceExW`), from the nearest folder
  that exists until the first write makes the data and cache folders. The resources report
  nothing the app may write, and the boards return false until they have files.
  `hello_platform` shows its data's file system.
- Sprites. `sr_sprite_sheet_t` lays an image's frames out as a grid (by default the image is one
  frame), and `sr_draw_sprite` draws a frame at its own size or scaled, flipped with
  `SR_SPRITE_FLIP_X` and `SR_SPRITE_FLIP_Y`, keyed by a pixmap's transparent colour or in a
  bitmap's colour. In `sr_3d.h`, `sr_3d_draw_sprites` and `sr_3d_prepare_sprites` draw billboards
  from the same sheets: each instance of an `sr_3d_sprite_t` stands at a point in the world, faces
  the camera at a size in world units or at its frame's own size, and is depth-tested with the
  meshes, anchored at its centre or its bottom. Into a display's backbuffer they queue with the
  meshes, in order. The test app's `test_3d_sprites` draws a forest, an explosion and labels.
- `platform_file_open`, `platform_file_close` and `platform_file_write` read and write whole
  files, in one of three folders (`platform_files_t`): the app's read-only resources, from
  `apps/<app>/resources/`; its data, kept and backed up; and its cache, which the system may
  delete. An open file's bytes are read in place until it is closed: a platform maps a file
  where it can, so it costs no heap and the system can drop its pages when memory is short,
  and reads a small one into a block from the caller's allocator. A write replaces a file all
  at once. The desktops map files of 64 KB and more, and put the folders where each system's
  rules say. A board maps its resources, packed into a flash partition by every upload, and
  keeps its data and cache in LittleFS; a write there stalls both cores for 15 to 80 ms.
  `hello_platform` counts its launches in a data file.
- `platform_motion` reads a board's or phone's motion sensors: acceleration in g (pointing down
  at rest) and rotation rate in degrees a second, in fixed point along the backbuffer's axes as
  the display is turned, the mean of the samples since the last call with when the newest was
  taken and how many there were. `app_config_t::motion_rate` turns the sensors on (0, the
  default, leaves them off). The Waveshare ESP32-S3-Touch-AMOLED-1.8 reads its QMI8658 (the
  `IMU_QMI8658` driver), learning the gyroscope's bias while it keeps still; the desktops have
  no sensors. The test app's `TEST_MOTION` rolls a ball with them, and `hello_platform` shows
  them.
- `platform_power` says where the device's power comes from (`platform_power_source_t`: its
  battery, external power charging it, external power alone, or unknown) and the battery's
  charge in percent and voltage in mV, where the platform knows them. macOS asks IOKit's power
  sources, Linux `/sys/class/power_supply`, Windows `GetSystemPowerStatus`; a desktop with no
  battery is on external power. The LilyGO T-Display-S3 and T-Display-S3-AMOLED boards read
  their battery's voltage on GPIO 4 (`POWER_ADC`), with no charger status, and the Waveshare
  ESP32-S3-Touch-AMOLED-1.8 asks its AXP2101 (`POWER_AXP2101`); a board reads at most once a
  second. `hello_platform` shows it as a line and a battery in its top right corner.
- `sr_3d` can draw depth alone: a material with `SR_3D_COLOR_WRITE_OFF` tests and writes the
  z-buffer and leaves the backbuffer as it is, unlit and untextured, with the cheapest pixels.
  Drawn first, it makes a depth pre-pass, so that each pixel of what follows is shaded once;
  drawn alone, an occluder. `sr_3d_draw_mesh`'s `.material` and `sr_3d_mesh_instance_t::material`
  draw every submesh of a mesh with one material in place of its own, so a mesh needs no copy
  to be drawn depth only.
- `apps/hello_platform`: the platform services (`platform.h` and `app_event`) shown as text, the
  same on every platform. It lists the last few events and, once a second, the clock, the
  screen's scale, safe area and rotation, the thread count, memory and a job run on every thread
  with `platform_run_parallel`. R or a board's first button turns the display, C copies a line to
  the clipboard, V pastes it and Esc quits. A frame draws only when something has changed.
- `sr_3d` can draw without a z-buffer, saving its 2 bytes a pixel: `sr_3d_draw_mesh`,
  `sr_3d_prepare_mesh`, `sr_3d_prepare_meshes` and `sr_3d_clear` take NULL for it. Every material
  then draws as if its `compositing` turned depth testing and writing off, so meshes drawn later
  cover those drawn before: draw back to front, or a single convex mesh.
- `apps/alien_march`: a fixed shooter in the manner of the arcade classics, a formation that
  marches down on a cannon behind four shields. Its sprites are 1-bit bitmaps made from ASCII
  art, and the shields bitmaps whose bits wear away. The field is scaled to fill the screen's
  safe area, keeping its shape, on any board. Arrow keys and space, a board's two buttons or a
  touch screen play it.
- Fog in `sr_3d.h` (`sr_3d_fog_t`): what is drawn fades into the fog's colour from
  `near_distance` along the view to `far_distance`, given as the optional `.fog` of
  `sr_3d_draw_mesh`, `sr_3d_draw_sprites`, `sr_3d_prepare_sprites` and a mesh instance. A mesh is
  fogged at each vertex, a flat material's triangle at its middle and a sprite at its position;
  textured materials aren't fogged.
- `apps/ruin_dash`: a one-button 3D runner on the skinned character (issue 306). A press
  does what the next obstacle needs: a jump over a fence or a gap,
  a slide under a beam or a high arrow while held, a kick through a target; archers shoot
  across the path from 180 m. The animator blends between its
  clips; relics are sprites, the last one held in the hand through `sr_3d_skin_bone_transform`;
  obstacles and scenery are Kenney's Mini Forest. The path winds through bends of 30 to 90
  degrees. It plays upright on every screen, its camera low behind the runner, turning with
  the bends and looking 20 degrees down the path, the floor meeting the bottom edge just
  behind the runner and the world fading into fog 13 units ahead. The path is lined with plants
  and rocks, trees and camps behind them, drawn as impostors: sprites of their meshes, drawn
  once at start-up at 8 turns. The runner, the obstacles, the arrows and the relics cast a
  shadow straight down, so how far ahead each is reads from where it meets the floor. The best
  distance is kept in the app's data folder on a desktop.
  Built with `-DRUIN_DASH_SEED=N` every run meets the same track, for timing it on a board.
- `app_config_t::orientation`: an app asks for a portrait or landscape display whatever the
  screen's own shape. A board turns its display 90 degrees further than the rotation where
  that gives the other shape, and a desktop exchanges its window's width and height.
- `apps/alien_march_3d`: the same game in 3D, its rules shared with the 2D app through
  `apps/alien_march/game.h`. Its figures are low-poly meshes of cones and boxes, flat lit and
  made as it starts, and animate through key frames: the aliens move their limbs at each step
  of the formation, and each shield's three chunks crumble in stages as their bits wear away.
  The camera picks its pitch and distance to fit the field to any screen, panning with the
  cannon where showing the whole width would make everything small, and the floor reaches past
  the screen's edges so that the frame needs no clear. It runs at 32 fps and up on a Waveshare
  S3 Touch AMOLED V2.
- A banded display skips the bands whose calls are the same as the last frame's: it neither
  draws nor sends them, as the screen shows them already, so a UI that stands still costs only
  its recording. `sr_display_invalidate()` makes the next frame send every band, for a screen
  that lost what it showed. What calls reach through a pointer counts only as it changes what is
  recorded: `sr_backbuffer_t::version`, which every draw into a backbuffer changes (and code
  writing its pixels any other way adds 1 to), for images; the data copied for
  `sr_draw_callback()`. Meshes and sprites that `sr_3d_draw_mesh()` and `sr_3d_draw_sprites()`
  draw into a display skip their bands too once they stand still: from the second frame drawn
  from the same camera, light, meshes, poses, placements, materials, fog and textures' versions.
  Meshes that stand still aren't prepared either, unless something else changes in a band they
  reach. An app that changes a mesh's arrays in place calls `sr_3d_mesh_identify()`. On the
  T-Display-S3-AMOLED touch, `orbit_camera` at rest takes 0.3 ms a frame rather than 26.2.
  Triangle lists an app prepares itself still draw every frame.
- `nk_backbuffer_changed()` tells whether a Nuklear frame draws anything other than the last
  (its commands, zeroed with `NK_ZERO_COMMAND_MEMORY`, and its images' versions), so that an app
  can skip drawing and presenting it. The test app does with `-DTEST_NUKLEAR_ALONE=1`: the
  Nuklear demo with no scene behind it. An app may present nothing in `app_frame`: Linux shows
  the last frame again when its window is exposed or laid out anew, as the other platforms do.

- `sr_3d_profile_counters_t::clipped_by_plane`: the triangles each guard band side and the near
  plane cut. `tools/check/regression.sh --counters [scene ...]` prints the 3D counters per scene.
- `THIRD_PARTY_NOTICES.md`: the work of others in the repository (Nuklear, the fonts, two meshes,
  LilyGO's and SensorLib's code in the ESP32 platform layer, the board definitions), each with its
  licence and what a product that includes it has to carry. The library itself needs nothing.

- Ctrl-1 to 4 choose the pixel size on Linux and Windows, as Command-1 to 4 in the View menu do
  on macOS: the window is sized for it, or a maximised or full-screen one shows the frame at no
  more than it, as a zoomed window on macOS does. The app doesn't get those keys.

- The desktops report as the ESP32 does, every 2 seconds to the log, with `-DREPORT_FPS=1`
  (`fps:`), `-DREPORT_MEMORY=1` (`memory:`, the app's and the system's, from
  `platform_memory`) and `-DREPORT_STACK=1` (`stack:`, from `platform_stack`, which the desktops
  answer in whole pages: the deepest page each thread's stack has touched).

- Threads for 3D on the backbuffer: `sr_backbuffer_t::run`, set once by the platform (all four
  set it), is what `sr_3d_draw_mesh()`, `sr_3d_prepare_meshes()` and `sr_3d_draw_triangle_list()`
  share their work on. `sr_3d_draw_mesh()` on threads prepares a mesh as `sr_3d_prepare_meshes()`
  does and draws each band's rows on them (`SR_3D_DRAW_MESH_BANDS_PER_THREAD`): `animation_viewer`
  drawing with it on the Waveshare ESP32-S3-Touch-AMOLED-1.8 runs at 39-44 fps, as with a triangle list,
  against 26-30 on one thread. `sr_run_serial()` runs jobs in turn on the calling thread.
- Optional arguments by name (`SR_ARGS`): `sr_3d_draw_mesh()`,
  `sr_3d_prepare_meshes()` and `sr_3d_draw_triangle_list()` are macros over `_with_args()`
  functions whose last positional argument starts a struct of options, so far `.run`.
- Drawing without a screen, documented in `sr_backbuffer.h` and the README: a pixmap of the
  caller's pixels, with `sr_pixmap_create()`, needs no display. Its `pitch` can be set to the
  pixels' stride, for a region of a larger buffer, checked by an assert as rows are drawn. The
  pixmap can also be an `sr_backbuffer_t` of the caller's, on the stack, after
  `sr_scissor_reset()`.
- `apps/animated_crate`: the animator on placements and a light, with no mesh key frames: a
  crate that squashes, hops (raising dust on landing) and spins when tapped, blending back to a
  pulse, and a light that turns round it, warm to cool.
- `sr_3d_linear_interpolate()` in `sr_3d.h`: blends runs of values in a straight line (one for an
  intensity, 3 for a position, a scale or a colour), so that an animator can animate any values
  as it does a mesh, its key frames holding only what is animated. Rotations blend with
  `sr_3d_quaternion_interpolate()`.
- `sr_3d_animator_t` in `sr_3d.h`: plays an animated mesh's clips, with `sr_3d_animator_play()`
  blending into another clip from the start or in step (`SR_3D_PLAY_IN_STEP`) and once or
  looping (`SR_3D_PLAY_ONCE`), `sr_3d_animator_advance()` by each frame's time, returning what
  happened (`SR_3D_ANIMATOR_LOOPED`, `_FINISHED`, `_BLENDED`), `sr_3d_animator_passed()` for
  whether a step went past a time (a footstep), a speed, pause, `sr_3d_animator_seek()`,
  `sr_3d_animator_finished()` and `sr_3d_animator_pose()` for the pose to draw.
  `apps/animation_viewer` uses it.
- `SR_MAY_ALIAS` in `sr_backbuffer.h`, beside the other compiler shims (`SR_NOINLINE`): GCC's
  and clang's `may_alias`, nothing on MSVC. Define it to spell it for another compiler.
- Animated meshes in `sr_3d.h`: key frames of positions and normals, one after another in an
  `sr_3d_mesh_t`'s `positions` and `normals` (the new `frames_count`), and clips of them
  (`sr_3d_animation_clip_t`, the mesh's new `clips` and `clips_count`). A pose
  (`sr_3d_pose_t`) blends two key frames as the mesh is drawn; `sr_3d_animation_pose()` works
  one out from a clip and a time. The test app has a scene of a hand-built animated mesh
  (`test_3d_animation`).
- `MeshExporter.cs` exports `SkinnedMeshRenderer`s, and bakes a model's animation clips (those
  an Animation component on it lists, or all of them) into key frames, with an enum of the clips
  and their names.
- `apps/animation_viewer`: Kenney's Mini Characters character-male-g (CC0) with five of its
  clips, to play, blend between, slow, pause and step through with two buttons or touch.
- `apps/orbit_camera` shows its frames a second at the top right, as `animation_viewer` does,
  and no longer waits for the screen's refresh on a desktop.
- The Waveshare S3 Touch AMOLED boards turn to landscape (90 and 270 degrees, 448x368), which
  their panels can't do themselves: each four rows of a frame go to the panel as a column
  window, several windows at a time in one segmented SPI transfer. Landscape runs the test app
  at 68 fps on the V2 and 49 on the V1, whose panel needs 40 MHz for it, against 83 in
  portrait.
- `platform_set_rotation` turns the display while an app runs, on every platform, with an
  `APP_EVENT_RESIZED` when its size changes; a desktop turns its window. An app that will
  sets `app_config_t::rotatable`, so that a board's display takes the memory its largest shape
  needs from the start (20 KB more on a Waveshare board). The test app's
  `-DTEST_ROTATION_BUTTON=1` turns it by 90 degrees at each press of the first button (the left
  arrow on a desktop).
- `sr_allocator_usage()` tells what an allocator holds: its blocks in use and the most they
  have been, and the size and largest free block of the memory it allocates from. An allocator
  gives it through `sr_allocator_t::usage`, which is NULL in existing initialisers.
  `sr_display_t::pixel_allocator` is the allocator a display's pixels come from, whole-frame or
  banded. Every platform's default allocator and the ESP32's DMA one give their usage, and the
  perf suite and the ESP32's `-DREPORT_MEMORY=1` print it.
- `tools/check/regression.sh --sanitize` runs the regression check built with AddressSanitizer
  and UndefinedBehaviorSanitizer (macOS and Linux; the CI's Linux job runs it), and the check
  covers a triangle list running out of memory: every allocation failing from one on, then the
  next frame drawing what a new list does.
- `sr_3d_clear()` starts a frame of 3D: it clears the backbuffer within its scissor to a colour
  and clears the z-buffer. Into a display's backbuffer it is deferred with the meshes drawn after
  it, so an app can clear and draw its meshes before `sr_display_wait()` and draw 2D over them
  after it. hello_3d_world, animation_viewer, orbit_camera and alien_march_3d draw their frames
  this way, the last three with no triangle list, and lose nothing on the T-Display-S3-AMOLED
  against the same app before the change on the same library (animation_viewer 40-44 fps rather
  than 38-42, orbit_camera 38.5 rather than 36.2); animated_crate keeps the two-step
  triangle-list API to show it.
  On a whole-frame display on threads, each band of the meshes clears its own rows as it draws
  them: the clear cost a frame on the T-Display-S3-AMOLED's two cores 138 us rather than 387.

### Changed

- On a banded display, a mesh or sprite that stands still no longer has its bands drawn and sent again
  because another drawn with it moves: `sr_display_present()` prepares, draws and sends only the bands
  that something changed in. There is no longer a limit to how many groups of meshes, each with its own
  camera or light, can skip their bands. Meshes are prepared during `sr_display_present()` rather than
  `sr_display_wait()`, so fog, like materials and textures, must stay as it is until the frame is presented,
  as its documentation says. A mesh's bands are those that its bounding box covers on the screen, but a
  band that no triangle turns out to be in, now or in the last frame, is skipped too, such as one that
  an animated character's box reaches and its pose doesn't. The pixels are the same. On the V1, Scene
  Raid averages 44 fps rather than 36. A frame in which everything moves takes as long as before, give
  or take 2%. Once every band with meshes in it has changed for 8 frames in a row, those bands are drawn
  for up to 8 more after everything stops.
- The Waveshare boards draw faster in landscape, which their panels can't show by themselves, so each
  band is turned before it is sent. Drawing the next band now overlaps the whole of a band's transfer,
  where it waited for half of it, and turning a band takes a small part of the time. On the V1 the test
  app runs at 36 fps rather than 29 and its 3D scene at 21.5 rather than 18.6. The display takes 22 KB
  less internal RAM.
- `sr_sprite_sheet_frame()` returns the frame's rect and offsets as an `sr_sprite_frame_t`, rather than
  setting four arguments. For the size to place or hit test, call `sr_sprite_sheet_frame_size()`.
- `apps/ruin_dash`'s scenery and `apps/particle_fountain`'s sparks are sheets with a table. Some of their
  pixels take the next texel.
- Blending is faster in `SR_PIXEL_RGB565_SWAPPED` builds, as every ESP32's is: `sr_draw_image()` takes 15
  to 18% less with an alpha pixmap that blends, 3 to 9% less with `SR_DRAW_BILINEAR`, and sprites that
  blend 7 to 12% less. The pixels are the same. `SR_COVERAGE_MASK` changes for this, as a spread colour
  has a new layout in those builds: code that makes one by hand rather than with
  `sr_coverage_spread()` must change. `sr_coverage_spread()` also takes an alpha pixmap's texel, and
  `sr_spread_add_bits()` is `sr_spread_add()` for code that only stores the pixel.
- Lit triangles that blend, by their material or an alpha texture, are faster in `sr_3d.h`: on the ESP32
  filling them takes 3 to 22% less. The pixels are the same.
- Texel edges on near surfaces seen almost edge-on are straight in `sr_3d.h`'s perspective-correct
  materials, where they bent by up to several pixels between corrections. Texture coordinates follow a
  curve where a straight line would be more than an eighth of a pixel out, and runs are as short as that
  needs. `SR_3D_PERSPECTIVE_STEP`, the most pixels between corrections, is 64 by default rather than
  32. The curves take about 120 KB of flash on the ESP32; a step of 8 or less leaves them out.
- Textured materials with perspective correction are up to 20% faster to fill on the ESP32 where they are
  opaque, and up to 14% where they blend.
- Triangles are faster, most of all small ones and those in several bands: an edge is set up only where
  it is drawn, and the rows of a triangle that needs no clipping no longer test for it. The pixels are
  the same.
- Triangle lists drawn on threads, as all that sr_3d draws on a display with threads is, start the band
  with the most triangles first, so that cores wait less for each other at the end of each band of the
  display.
- `ruin_dash` runs at a higher frame rate on the ESP32: its scenery's sprites are trimmed to what they show,
  rather than squares that are mostly empty. Their images hold only that, which takes 0.9 MB less PSRAM.
- Untextured triangles of one colour are faster in triangle lists, and so in all that sr_3d draws, most of
  all large ones and those without depth: they are filled two pixels at a time, and step no colour from
  row to row. The pixels are the same.
- ESP32 boards run with a 64 KB data cache rather than 32 KB, which takes 32 KB of internal RAM. Frames of
  3D are up to 5% faster (`ruin_dash`'s 1.5%), and a Nuklear UI's take as long as before.
  `-DDATA_CACHE_KB=32` in the build flags gives the smaller cache and the RAM back.
- Sprites of pixmaps drawn with `.fog` are faster: a frame of `ruin_dash`, whose scenery is such sprites,
  takes 5% less time on the ESP32. On 565 a sprite fades into the fog in 32 steps, so its pixels can be
  up to 8 of 255 lighter or darker than they were.
- Blending with alpha or transparency rounds each channel to the nearest value, where it rounded down:
  `sr_draw_image()` with alpha pixmaps, `sr_3d.h`'s blended materials and sprites, and
  `sr_spread_scale()`. Many faint layers over each other, such as smoke, no longer turn dark green
  on 565.
- Textures, colours and depth on a triangle that reaches far off the screen, as a beam or a wall that
  passes the camera does, are drawn where they belong: the texture could jump by hundreds of texels
  from one frame to the next. `sr_interpolate_triangle()` and `sr_set_up_triangle()` step attributes
  from the vertex nearest the backbuffer when the top one is more than 1024 pixels away.
- Circles and rounded rects without `SR_DRAW_ANTIALIAS`, filled or outlined, are faster on a banded
  display, most of all those taller than a band, which skip their rows outside it sooner. On the
  ESP32 `sr_fill_circle()` 224 pixels across takes 380 us rather than 540, and `sr_draw_circle()`
  250 rather than 442. The pixels are the same.
- `sr_pixmap_create()` is a macro over `sr_pixmap_create_with_args()`, which takes its optional
  arguments; calls to it stay as they are. `SR_ATTRIBUTES_MAX_SIZE` is 9 by default, and sr_3d.h needs
  at least that.
- Assets > Export Asset Packs With Names, ticked, has Export Asset Pack keep every GameObject as a
  node with its name, tagged or not, where untagged groups were folded away and other untagged nodes
  had no name.
- On threads, a mesh drawn in several parts, as a scene graph draws one with opaque and blended
  submeshes, has its vertices transformed once rather than for each part: `sr_3d_draw_mesh()`,
  deferred, and `sr_3d_prepare_meshes()` find the instances that differ in `.submeshes` alone. On the
  ESP32 a world of 112 crates with a glass half each takes 58.0 ms a frame rather than 77.9. Parts
  drawn with `.materials`, as a scene graph's node with materials of its own is, share that work too:
  with a material of its own for each crate, that world takes 59.9 ms rather than 74.3. The pixels are
  the same.
- `sr_3d_draw_mesh()` and `sr_3d_draw_sprites()` split their rows into bands to suit the number of
  threads, which a platform says beside `sr_display_t::run`: `display->run_threads =
  platform_thread_count();`. `SR_3D_DRAW_MESH_BANDS_PER_THREAD` (2) replaces
  `SR_3D_DRAW_MESH_BANDS` (4 in all). The ESP32 still has 4 bands. On a Mac with 12 threads, where
  most had nothing to draw, the demo's 3D scene drawn a mesh at a time takes 0.40 ms a frame rather
  than 0.68. The pixels are the same.
- `SR_3D_PLAY_IN_STEP` is renamed `SR_3D_PLAY_SYNCED`, and works as before: replace the name where you
  use it.
- The light argument of `sr_3d_draw_mesh()`, `sr_3d_prepare_mesh()` and `sr_3d_prepare_meshes()` is
  an `sr_3d_lighting_t`: pass one that is zeroed but for `lights[0]`, which holds what the light
  did. `sr_3d_mesh_instance_t` has a new field, `lighting`: zero instances before filling them.
- `sr_3d_material_t::ambient` is called `emissive`, which it always was: no light multiplied it.
  `sr_3d_lighting_t::ambient` is the ambient light, which the material's diffuse colour multiplies.
  Packs are unchanged.
- Worlds' ambient, omni, spot and further directional lights, which were stored and ignored, light
  them, so scenes that have any look different.
- `m3g_to_header.py` and `MeshExporter.cs` no longer multiply the scene's ambient light into
  materials, but export it as a light, a Unity scene's sky colour included, and a material's own
  emissive colour as `emissive`. A mesh or prefab exported alone has no ambient light: give it one in
  `sr_3d_lighting_t::ambient` or a node. Packs and headers from before look as they did, but for a
  scene that holds an ambient light too, which then lights twice until it is exported again.
  `m3g_to_header.py` has no `--ambient`, and warns where a material's ambient colour, which is
  dropped, isn't its diffuse.
- `pack_viewer` and `make_pack.py --view` give what has no light of its own a dim ambient light as
  well as a directional one.
- A world's sprites take the scale of their node and its ancestors, animated or not, in
  `sr_3d_world_draw()` and `sr_3d_world_pick()`. Only their position did before, so a sprite under a
  scaled node changes size. Sprites drawn at their frame's pixel size don't change.
- `m3g_to_header.py` leaves the size of a scene's scaled sprites to their nodes, so that it follows
  an animated scale. Convert scenes with such sprites again: those converted before hold the scale
  in the sprite too, and draw it twice. `--flatten`'s output is the same.
- `sr_3d_world_draw()` draws what is opaque in a layer from front to back, rather than in the order
  of its nodes, which is 2 to 5% faster on the ESP32 in the perf suite's worlds. Pixels can change
  where two surfaces are at the same depth. Without a z-buffer the order is as it was. Opaque
  materials and sprites that don't test or write depth, or write no colour, keep the order of their
  nodes too, but are now drawn before the rest of their layer: a sky needs no layer of its own, and
  an overlay does.
- `make_pack.py` runs many times faster: its C is in `tools/assets/make_pack.c`, which
  `tools/build/build.c` builds with the libraries through ccache (its new `objects` command), and
  only the headers' own data compiles each time. Its arguments and output are the same.
- Drawing a scene graph's world costs less on the ESP32: a draw keeps the transforms of nodes that
  haven't moved, finds its light from a list and places nodes with fewer products, the same to the
  bit. A node takes 44 bytes more. `sr_3d_transform_multiply()` is about twice as fast there.
- `sr_3d_draw_mesh()` and `sr_3d_draw_sprites()` into a display's backbuffer with another camera or
  light than the calls before no longer draw what is deferred: calls with any cameras and lights
  are deferred together and prepared at one `sr_display_wait()`. The pixels are the same.
- The Mac apps build without Xcode: `platforms/macos/build.sh` runs `tools/build/build.c`, a
  build program of ours that its first run compiles, and needs only the Command Line Tools. It
  takes the same arguments, and `-j N` or `SR_JOBS` for the compiles at once (by default the
  performance cores less two, all of them on a CI runner). The apps compile with `-Wall -Wextra`
  as well as the warnings Xcode turned on, and build for the Mac's own architecture, not both.
  `SR_SIGN` names the signing identity ("Apple Development" by default, `-` for an ad hoc
  signature, `none`), in place of `XCODEBUILD_SETTINGS`. The Xcode project is gone: a new app
  is a folder in `apps/`, with nothing to add for the Mac.
- Linux apps build with the same program: `platforms/linux/build.sh` takes the same arguments,
  `CC`, `CXX`, `CFLAGS` and `LINUX_XRENDER` as before, and `-j N` or `SR_JOBS` (by default the
  cores less two, all of them on a CI runner, where it used every core). With clang it takes
  the Mac's warnings as well as `-Wall -Wextra`.
- Windows apps build with the same program, several sources at once where `build.bat` compiled
  one at a time: `platforms\windows\build.bat` takes the same arguments, `CC`, `CFLAGS` and
  `BUILD_DIR` as before, and `-j N` or `SR_JOBS` (by default the cores less two, all of them on
  a CI runner). With clang-cl it takes the Mac's warnings as well as `/W4`.
- The desktops' `build.sh` and `run.sh` (`.bat`) print their usage for `-h`, `--help` or `-?`
  (`/?` on Windows), which went to the compiler, and take the configuration and the app in
  either order. An app that isn't one is an error that lists the apps. `run.sh` is
  `build.sh --run`, which starts the app it built: `run.sh hello_2d_world` and
  `run.sh -DTEST_NUKLEAR=1` now open the app built, where they looked in the wrong folder. A
  compiler error that every compile repeats, as a bad flag gives, is printed once.
- `sr_3d_material_t::alpha`, which was reserved and unused, is now `transparency`, the other way
  round: 0, the default, is opaque, so a material that set `.alpha = SR_FIXED_1` drops the line.
  Asset packs are format 3 (`SR_ASSETS_FORMAT_VERSION`), with the material's transparency where
  the alpha was: rebuild packs of format 2. The exporters write 0, opaque. Asset packs are then
  format 4, which adds alpha pixmaps: rebuild packs of format 3, or set the 16-bit version at
  byte 4 to 4, as nothing else changed.

- `sr_fill_polygon` takes 32 bytes of stack rather than 2 KB when it only records the call, as on
  a banded display, and `sr_fill_arc` and `sr_draw_arc_closed` 64 rather than 320 when they
  record or draw an ordinary arc: their edge table and corners are reserved only when drawing
  needs them. `apps/procedural_worlds`' loop task peaks 1.4 KB lower on an ESP32.

- Builds without optimisation (-O0) compile `sr_3d.h` in a fraction of a second rather than half
  a minute: `SR_ALWAYS_INLINE_LARGE` is plain `inline` there, as on cl, so its scanline
  functions test their flags as they draw rather than each taking a whole copy.
- A mesh's keyed diffuse map cuts out its key, in `sr_3d.h`: where a material's `diffuse_map`
  has `sr_backbuffer_type_keyed`, a pixel whose texel is the key draws neither colour nor depth,
  however it is lit or blended, so leaves, fences and railings draw with holes, where the key
  showed. Opaque maps draw as before, by scanline functions of their own. Drawing depth alone
  cuts the key out of the depth too, so a depth pre-pass leaves the holes open;
  `sr_3d_pick_mesh` doesn't read textures.
- Pixmaps are opaque unless keyed: a pixmap's pixels equal to its chroma key are left out only
  with `sr_backbuffer_type_keyed` in its type, and `sr_backbuffer_t::transparent` is renamed
  `key`. `sr_pixmap_create` makes an opaque pixmap, still with `SR_PIXEL_MAGENTA` as its key, so
  a keyed one adds the bit (`image->type |= sr_backbuffer_type_keyed`); an image of the caller's
  that set `.transparent` for nothing drops it. An opaque pixmap drawn 1:1 copies its rows whole,
  and scaled, bilinear or as a 3D sprite tests no key. Asset packs mark keyed textures
  (`SR_ASSETS_FORMAT_VERSION` 2: packs written before load no more), and MeshExporter.cs keys a
  texture with pixels that aren't opaque. The font8x8 pixmap font is keyed. An image drawn must
  not share pixels with the backbuffer it is drawn into, which debug builds assert.

- A mesh with no vertex past the guard band or behind the near plane is culled by its triangles'
  winding on the screen rather than in view space: its smooth triangles are prepared up to 11%
  faster on the ESP32. A triangle all but edge-on can fall on the other side, a pixel's
  difference.
- The test app's `test_3d_teapot` draws its gradient over the whole scissor, filling the
  screen, not just its 480x320 viewport, which left the rest of the frame undrawn.
  `TEST_3D_TEAPOT_FILL` is gone. Its frames and perf timings change; the teapot does not.
- `font8x8_basic`'s row colours are exact in 565, so that it draws the same from an asset pack:
  XRGB8888 builds draw it a shade different; 565 builds are unchanged.
- `MeshExporter.cs` stores textures top row first, as every image in the library is, and turns
  each texture coordinate's v into 1 - v, so a mesh draws as before. `cube.h` and
  `utah_teapot.h` are rewritten so: an image of the app's own on the cube or the teapot (the
  test app's crate) now shows the right way up, and the cube's texels move by a pixel in places.

- The Nuklear renderer 1's thick circles, rounded rects, rects and arcs are one outline call
  each with a thickness, rather than quads between two curves or nested rects: the same band,
  a few pixels different along the curves.
- `sr_fill_arc()` without `SR_DRAW_ANTIALIAS` fills the rows of `sr_fill_circle()`'s circle,
  2 * radius + 1 across, between the angles, rather than a polygon of points along the arc: a
  whole turn is that circle, sectors sharing an angle cover each pixel once, and the edge no
  longer falls short of the circle between points. On the ESP32 `sr_fill_arc 48 240deg` is 65%
  faster (368.03 to 130.36 us). A radius over 16383 is still a polygon.
- `sr_draw_arc()` and `sr_draw_arc_closed()` without `SR_DRAW_ANTIALIAS` draw the pixels of
  `sr_draw_circle()`'s outline that `sr_fill_arc()` fills, rather than a polyline: a whole turn
  is that circle, arcs sharing an angle draw each pixel once, and a closed arc's lines meet its
  ends. On the ESP32 `sr_draw_arc 48 240deg` is 67% faster (190.07 to 62.87 us), but a very
  small arc is slower: `sr_draw_arc 8 90deg` 8.55 to 12.48 us. A radius over 16383 is still a
  polyline.
- One env, `T-Display-S3-AMOLED`, builds for both versions of the LilyGO T-Display-S3-AMOLED
  without touch, replacing `-V1` and `-V2`, which built the same firmware.
- One env, `Waveshare-S3-Touch-AMOLED`, builds for both revisions of the Waveshare
  ESP32-S3-Touch-AMOLED-1.8, replacing `-V1` and `-V2`: at start-up it finds which touch
  controller answers on I2C, the V1's FT3168 or the V2's CST820, and drives the panel to match
  (SH8601 or CO5300, and the V1's 40 MHz for landscape).
- The ESP32 platform uses ESP-IDF's APIs alone, no longer Arduino's (`Serial`, `Wire`,
  `LittleFS`, `millis`, `pinMode` and the rest), so that it can build on plain ESP-IDF; it still
  builds under PlatformIO's Arduino framework. Its I2C devices share one bus
  (`platforms/esp32/lib/i2c_bus`), and boards start with about 12 KB more internal RAM free.
  `tools/check/arduino.sh`, run by `tools/precommit.sh` and CI, fails on any Arduino API under
  `platforms/`, `lib/` or `apps/`.
- A desktop snapshot (`--snap FILE --snap-frame N`) runs on the app's clock as a recording does,
  moved on a 60th of a second a frame, so that an app animated by the clock gives the same frame
  N on every run.
- Affine textured triangles in `sr_3d.h` (`SR_3D_PERSPECTIVE_AFFINE`, and every material under
  an orthographic camera) interpolate their texture coordinates in texels, as perspective-correct
  ones do, not in fractions of the map. A large triangle with a repeated texture no longer
  shows a seam along the edge it shares with its neighbour. Their textured pixels change.
  `sr_3d_mesh_t::texcoords0_scale` times the map's width or height must stay under 2^19.
- `sr_draw_aa_line()` takes a plain `sr_pixel_t`: `sr_aa_pixel_t`, `sr_aa_pixel_initialize()`,
  `sr_pack_aa_pixel_blend()` and `SR_ANTIALIASED_PIXEL_INTENSITY_BITS` and `_LEVELS` go. Its
  pixels blend in 32 steps of coverage rather than 8, with one multiply a pixel on 565 and two on
  8888, and a banded display records it as it does any line rather than copying a 148-byte
  colour. Its partly covered pixels change.
- `sr_3d_perspective_t` is now `sr_3d_projection_t`, which `sr_3d_perspective_init()` and
  `sr_3d_orthographic_init()` both set up, with a `type` of `SR_3D_PROJECTION_PERSPECTIVE` (0) or
  `SR_3D_PROJECTION_ORTHOGRAPHIC`. Code that sets up `sr_3d_camera_t::projection` through
  `sr_3d_perspective_init()` is unchanged.

- `sr_backbuffer_t` holds only what drawing into and from an image needs, and `display`, the
  display whose backbuffer it is or NULL: 40 bytes on the ESP32 rather than 84, 48 on 64-bit
  hosts rather than 144. Its `allocator` and `backbuffer_allocator` go: created backbuffers keep
  them out of sight for `sr_backbuffer_destroy()`, and apps take `display->allocator`. `run`
  moves to `sr_display_t::run` (`display->run = &platform_run_parallel;`), as do the internal
  `recorder`, `deferred` and `presents`; `sr_backbuffer_type_display` goes. An image
  initialised by position, such as a generated font, ends at `transparent`. sr_3d's memory
  comes from the display's allocator, or else the z-buffer's: a mesh drawn without a z-buffer
  into a pixmap that isn't a display's backbuffer draws only once that memory has grown.
- `sr_fill_polygon` and `sr_interpolate_polygon` take any number of points. `SR_MAX_POLY_CORNERS`
  becomes `SR_MAX_POLY_EDGES_PER_ROW`, the most edges that cross any one row, 2 for a convex
  polygon; arcs no longer depend on it. A polygon with more points than that costs a pass over
  its points for each row an edge starts on. Nuklear's filled polygons with more points are
  filled, no longer drawn as their outline. With more than 8 points, `sr_interpolate_polygon` takes its attribute plane from points a third of the
  way round apart, as neighbouring ones gave gradients too far off.
- `MeshExporter.cs` stops with an error, and writes no file, when a material's texture can't be
  exported: not readable or not a `Texture2D`, or, for a material tagged `(Bake Vertex Colors)`,
  missing or on a mesh with no UVs. These exported before as untextured or white meshes, with
  only a warning. Export Meshes lists the meshes it couldn't export in a dialog at the end. A
  material's texture is read from `_BaseMap` (URP) as well as `_MainTex`.
- `sr_3d` lights a flat material with no diffuse and no specular by its ambient alone, without
  working out each triangle's normal. The pixels are unchanged. Ruin Dash's floor is lit so,
  its light worked out once for the level floor.
- `sr_set_up_triangle` returns false for a triangle between two columns or two rows of pixel
  centres, which draws nothing, as for one with no area, so `sr_3d` no longer records it in a
  triangle list. The pixels are unchanged.
- `character_male_g.h` is skinned: 7 bones, every vertex on one, and 47 key frames of the bones
  in place of the vertices' (2.5 MB of source to 150 KB). Its arms' pixels round a little
  differently: a few hundred a frame in `test_3d` and `test_3d_scene`.
- `alien_march_3d`'s figures are skinned, a bone a part, in place of key frames of their
  positions. The jelly's dome pulses rather than squashing, and a shield's chunks shrink as they
  crumble, their feet on the floor, rather than flattening, as a bone's scale is uniform.
- `unity_exporter` exports an animated mesh with a skin in place of key frames of its
  positions: each vertex on its two heaviest bones, renormalised, and the bones' names as an enum.
  A vertex on no bone stays with its renderer, as in M3G's `SkinnedMesh`. Each clip logs how far
  two bones a vertex put it from Unity's own skinning.
- Meshes have lockstep vertices: a strip is `uint16_t` vertex indices, and each vertex is a
  position, a normal and a texture coordinate at the same index in their arrays, which all have
  `sr_3d_mesh_t::vertices_count` entries (in each key frame). `sr_3d_vertex_t`, `positions_count`,
  `normals_count` and `texcoords0_count` are gone. `colors` is a palette of at most 256 colours,
  `colors_count` counts colours, and a triangle's colour is its submesh's `triangle_colors` entry,
  else its vertices' `vertex_colors` entries, else the mesh's one `color`. A colour per triangle
  keeps palette-coloured meshes from splitting their vertices and strips at colour seams: the
  character has 104 strips of 1241 vertices in place of 684 of 2264. The generated meshes are
  converted and `MeshExporter.cs` writes the new layout. The character's new strips move a few
  edge pixels in the scenes that draw it.
- `sr_3d_material_t::depth_mode` is `compositing`, as it holds `SR_3D_COLOR_WRITE_OFF` beside the
  depth flags. `sr_3d_mesh_instance_t` has a `material` field, which callers that set its fields
  one by one must set, NULL for each submesh's own. `SR_3D_SCANLINE_KINDS` is 8.
- `sr_3d_draw_mesh()` into a display's backbuffer defers the mesh: meshes drawn one after another
  with the same z-buffer, camera, light, scissor and threads are prepared together in one
  `sr_3d_prepare_meshes()` run, by `sr_display_wait()` before it waits, and drawn when anything
  else is drawn into the backbuffer, the z-buffer is cleared or the frame is presented. So it can
  be called before `sr_display_wait()`: it writes no pixels until then, and the preparing
  overlaps the last frame being sent. The mesh must stay as it is until the frame is presented,
  as its materials and the z-buffer already must on a banded display. Whole-frame displays on
  one thread defer too, and so take triangle-list memory, and so do the profiling builds,
  preparing on one thread. The pixels are the same, but with `SR_TRIANGLE_RASTERIZER` 0 or 2,
  whose attributes can differ in the last bit: meshes drawn into a display now draw set-up
  triangles, as rasterizer 1 does. On the T-Display-S3-AMOLED, test_3d_scene drawn a mesh at a
  time on both cores takes 36.7 ms a frame rather than 45.7 banded, against 35 for the triangle
  list the app prepares while the last frame is sent. On a whole frame it takes 34.5 ms drawn
  before `sr_display_wait()`, as the list does, rather than 38.9 after it and 48.6 at once. `sr_backbuffer_defer()` is for libraries
  that batch their drawing: every draw call runs what was deferred into its backbuffer first,
  and `sr_display_wait()` asks it to prepare (`sr_deferred_mode_t`).
- Every ESP32 board's display is banded, in 64 rows (`LCD_BAND_ROWS`), the T-Display-S3 and
  T-Display-S3-AMOLED's too, though their whole frame fits in internal RAM: each band is sent
  while the next is drawn, and unchanged bands are skipped. On the T-Display-S3-AMOLED the test
  scene runs at 113 fps rather than 85, the Nuklear demo alone at 412 rather than 125 while only
  its frame rate changes, and the full-screen 3D scene at 28 rather than 30. `-DLCD_BAND_ROWS=0`
  gives a whole frame again.
- The perf suite runs whole on a banded display, as every ESP32 board's is: each result is
  recording and replaying into every band, sending nothing, with each part in brackets.
- The Noto fonts come in sizes whose strokes all have one width: Sans and Sans Mono at 8pt (1
  pixel) and 13pt (2 pixels), Serif at 7pt (1 pixel) and 12pt (2 pixels), all made by
  `tools/fonts/make_fonts.py` from today's Noto. They replace Sans 9pt, Sans Mono 9pt and 12pt
  and Serif 9pt, where stems took 2 pixels and bars 1 (Sans 9pt mixed 1 and 2 in its stems). The
  examples' text is Sans 8pt, a pixel shorter than before.

- An untextured material's diffuse and specular colours times the light's must stay under 128 a
  channel, as a textured material's diffuse already had to (asserted). Its lighting is worked out
  in 32 bits, as a textured material's is, and rounds the same way: up to 0.3% of a lit frame's
  pixels are one step of their colour darker.

- The licence is zlib in place of MIT: a product built with the library no longer has to carry its
  notice. `sr_backbuffer.h`, `sr_3d.h` and `nuklear_backbuffer.h` and `.c` carry the licence text
  and an SPDX line themselves. 0.9.0 and earlier stay MIT.

- The fonts in `apps/content/fonts` are all under licences that let a product include them, each
  credited in its file: Noto Sans Mono (9 and 12pt) and Noto Serif (9pt) in place of GNU
  FreeFont's FreeMono and FreeSerif (GPLv3), Noto Sans for FreeSans, and `font8x8_basic` (public
  domain) for the GeeBeeYay pixmap font. Org_01 and Picopixel are gone. `sr_3d.h`'s debug overlays
  draw with font8x8's glyphs in place of ProggyClean's. `tools/fonts/make_fonts.py` makes them.

- Linux and Windows present a frame on a thread of their own, from the other of two frame
  buffers, while the app draws the next: with vsync off, Windows frames take 7% less time (GDI's
  scaling), Linux's 1.5% (MIT-SHM's server already read the frame on its own time).
- Linux with vsync shows each frame at the display's vblank through the X Present extension,
  at the display's own rate, where it was paced by a 60 Hz timer; the timer stays for servers
  without Present, or a build with `-DLINUX_PRESENT=0`.
- The desktops convert a frame's 565 pixels to 32-bit ones on the platform's threads, where it
  was done on the app's alone: at 720x1280 with vsync off, the conversion takes 70 µs a frame in
  place of 235 on an M3 Pro, and 88 in place of 392 on Linux with 16 threads.
- `sr_3d_prepare_meshes()` and `sr_3d_draw_triangle_list()` no longer take `run`: they use the
  backbuffer's threads, or `.run = ...` by name; `.run = &sr_run_serial` for the calling thread,
  where `NULL` was passed. In C++, calling them needs C++20.
- `sr_3d_draw_mesh()` into a banded display's backbuffer transforms, lights and sets up a mesh
  once, as preparing a triangle list does, rather than again in every band it reaches. Only the
  z-buffer, materials and textures need to stay as they are until the frame is presented, not
  the mesh. The pixels are the same, except under the experimental `SR_TRIANGLE_RASTERIZER` 0 and
  2, where a banded display's meshes now draw as triangle lists do, with rasteriser 1.
- The demo's 3D scene is recoloured to suit Kenney's character, in the style of his own sets:
  flat colours with soft gradients, lavender-grey stone with lighter caps, orange crates, a muted
  tiled floor and charcoal above the walls. Its geometry, textures' sizes and materials are as
  they were, so its timings compare with earlier ones.
- The pixel formats are named for what they hold, in common usage: `SR_PIXEL_XRGB8888` (32 bits,
  the top byte 0), `SR_PIXEL_RGB565` and `SR_PIXEL_RGB565_SWAPPED` (the default, for SPI
  panels). `SR_PIXEL_888`, `SR_PIXEL_565` and `SR_PIXEL_565_SWAP16` are still accepted.
- A material without a texture is drawn `SR_3D_PERSPECTIVE_AFFINE` whatever its `perspective`:
  correcting colours alone cost a division along every span for a difference hardly seen. Its
  pixels change slightly where it was corrected, the default.
- The meshes in `apps/content/meshes` are single headers, as the fonts are: an app includes
  `cube.h` and defines `CUBE_IMPLEMENTATION` in one file, rather than building `cube.c` and
  declaring `cube_mesh()` itself. `MeshExporter.cs` writes them.
- A mesh's header declares the mesh as a constant, `cube_mesh`, not a function that returns it, so
  that constant data such as a prefab's can point at it: write `&cube_mesh` for `cube_mesh()`.
  `m3g_to_header.py`'s meshes and sprites, `<sprite>_sprite`, are the same. Headers exported before
  need exporting again.
- A font's header declares the font as a constant of the same name, not a function that returns
  it, so that constant data can point at it: write `&noto_sans_regular_8pt_7b` for
  `noto_sans_regular_8pt_7b()`.
- `sr_3d_draw_mesh()` and `sr_3d_prepare_mesh()` take a pose after the mesh, `NULL` for a mesh
  that isn't animated, and `sr_3d_mesh_instance_t` has a `pose`, zeroed for one.
- `sr_3d_mesh_t` stores positions in 16 bits a coordinate and normals in 8: `positions` is
  `int16_t`, scaled by the new `positions_range_log2` (32768 stands for 2 to its power) and
  offset by the new `positions_center`; `normals` is `int8_t`, from -127 to 127. Positions take
  half the memory they did and normals a quarter, and lit meshes no longer decode their normals.
  The bounding box is `positions_extents` either side of `positions_center`, in place of
  `bounds_centre` and `bounds_extents`, and `sr_3d_mesh_compute_bounds` is
  `sr_3d_mesh_compute_extents`. `SR_3D_FLOAT_TO_POSITION`, `SR_3D_FIXED_TO_POSITION`,
  `SR_3D_FLOAT_TO_NORMAL` and `SR_3D_FIXED_TO_NORMAL` pack meshes built as the program runs;
  `MeshExporter.cs` writes the new layout. Lit meshes' pixels change slightly with the 8-bit
  normals.
- The test app's 3D scenes draw Kenney's character-male-g (CC0), standing in the first key frame
  of its idle, in place of the previous character model.
- A span's last perspective run is corrected at its own last pixel, not the one after the span,
  which could be past the horizon and threw the run's texture far off.
- Perspective correction gives a texture coordinate in texels, to 1/4096 of a texel rather than
  of the map, and steps it so between corrections: a step rounded to 1/4096 of the map bent texel
  edges on a near surface by up to 14 pixels every `SR_3D_PERSPECTIVE_STEP` pixels. Texel edges
  in the 3D scenes move by a pixel here and there.

### Removed

- `sr_3d_world_t::drawn_light`: `sr_3d_world_lighting()` gives the lights in its place.
- `sr_draw_aa_line()`: `sr_draw_line()` with `SR_DRAW_ANTIALIAS` draws the same pixels.
- Key frames of a mesh's positions and normals (`sr_3d_mesh_t::frames_count`): an animated mesh
  has a skin, and its positions and normals are the mesh at rest. `test_3d_animation` goes with
  them; `test_3d_skinning` draws its column on bones.
- `SR_TRIANGLE_RASTERIZER`: triangles always take their attributes from the attribute plane, as
  the default rasteriser 1 did and set-up triangles always have. Rasterisers 0 (edge stepping)
  and 2 (through `sr_interpolate_polygon()`) are gone: 0 was slower and 2 slower for small
  triangles. The pixels are the default's.

### Fixed

- `MeshExporter.cs` exports sprite atlases. It refused every one as not packed. It needs Unity's Sprite Atlas
  V2, and refuses an atlas's variant, and an atlas while Unity's packer is off, which gave an empty pack. A
  sprite that a prefab shows exports from its own texture when an atlas packs it, rather than from the wrong
  part of the atlas's page.
- On macOS an app gets the mouse's moves only while they are over its window and the window has the focus. It
  got every move on the screen, behind other windows too, so that one drawing only after an event, such as
  `pack_viewer`, kept drawing. A click or scroll in a window without the focus sends its place as a move first.
- Perspective-correct textures stay in place far from the camera and on large triangles. Each
  triangle's 1/z, colours and texture coordinates are interpolated with as much precision as fits
  them, and corrected with a more precise reciprocal. With a 1024-texel texture 500 units away,
  texels were up to 116 from their places, differently in each triangle, which showed as seams on a
  sky and moved with the camera. A material's depth offset no longer shifts its texture. A triangle
  that corrects perspective takes 12 bytes more in a triangle list.
- A vertex can have `SR_ATTRIBUTES_MAX_SIZE` attributes, as documented, rather than one fewer.
- Ruin Dash's autoplay (`-DRUIN_DASH_AUTOPLAY=1`) clears every obstacle at any speed. Past about 850 units it
  could run into a beam or high arrows before it pressed.
- A Nuklear window that is still active when the mouse moves to another no longer takes the wheel from
  it: turning the wheel in the same frame scrolled the window left behind, or nothing. So a scroll of
  `pack_viewer`'s inspector straight after a click in the hierarchy was lost, and the next click
  landed on something else.
- `MeshExporter.cs` no longer cuts out the texels of an opaque material's texture whose alpha isn't 255,
  such as a gloss map's, nor those of a texture whose Alpha Source is None but whose format has alpha.
- Linux: an app built with `libxi-dev` installed quit as it started, with an X error, on X servers with
  XInput 2.4, whose trackpad pinches it asked for in a way that they refuse.
- What an animation holds rather than blends (visibility, picking, sprites' frames and stepped
  channels) no longer jumps to the next key frame as `sr_3d_world_node_play()` starts a blend past half
  way to it: it stays as it was until the blend ends. `sr_3d_animator_t::stepped_frame` is the key
  frame to hold, for callers with key-frame data of their own.
- `m3g_to_header.py`: an animation that jumps, as where a loop's end isn't its start, jumps where
  M3G's does. It took up to 16 ms to slide there, or kept its old value until after the jump.
- `MeshExporter.cs` exports an object held on a bone, such as a sword in a hand, as a node on that
  bone wherever the skin is in the hierarchy. When the skin came after the skeleton inside one plain
  group, or was itself under a bone, the object was exported as a node under the animated root
  instead. Export such packs again.
- On macOS, `--snap` and `--record` no longer wait for the screen to refresh, so they finish while
  it is asleep or locked, or the app is hidden, rather than wait for ever.
- `MeshExporter.cs` exports big scenes in minutes rather than hours. Stripping cost about the cube of
  a submesh's triangles; one past 1600 is now stripped from a few starts each strip, linearly,
  within half a percent of the bytes, and smaller ones strip as before, about ten times faster.
  An export reads each texture once rather than once a mesh. It lists every texture it can't read
  before it starts and offers to turn on their Read/Write, rather than stopping at each as it
  reaches it, and an asset pack's export shows each mesh and can be cancelled.
- On a banded display, clearing a z-buffer between two passes of a frame, with
  `sr_3d_z_buffer_clear()` or a second full `sr_3d_clear()`, to far or to a staged `.depth`, draws
  what a pixmap does. The z-buffer was cleared before the first pass was drawn, so the second was
  tested against its depth.
- An image, texture, sprite image or staged depth (`sr_3d_clear`'s `.depth`) created where a
  destroyed one was in memory is no longer taken for it when their versions match, which left the
  old pixels in a banded display's skipped bands, or had `nk_backbuffer_changed()` say that nothing
  changed. `sr_backbuffer_t` and `sr_3d_z_buffer_t` have a `serial` at their end for it, internal.
- A texture of an asset pack loaded where an unloaded pack was in memory, as between levels, is no
  longer taken for the old pack's, which left the old pixels on a banded display.
- Meshes drawn in a row whose omni and spot lights differ, into a display's backbuffer, are each lit
  by their own when they are drawn after `sr_display_wait()`, or without it, rather than all by the
  first one's.
- Text in a font of an asset pack loaded where an unloaded pack was in memory is drawn again on a
  banded display, which could keep the old font's glyphs. `nk_backbuffer_changed()` notices such a
  font too, and an `nk_user_font` given another font. `sr_font_t` has a `serial` at its end for
  it, internal.
- A banded display created where a destroyed one was in memory skips the bands of meshes that stand
  still from their second frame, as any other does, rather than sometimes from their fourth.
- A desktop snapshot or recording of an app that draws only when something changes, such as
  `hello_platform`, no longer waits forever for a frame that never comes: after 600 calls of
  `app_frame` with nothing sent, a snapshot quits without its file and says so, and a recording
  ends with the frames it has.
- A mesh drawn with a specular `.material` in place of its submeshes' materials, which have no
  specular, is lit with a half vector of unit length. Its highlight was too large and too bright,
  washing out most of the surface facing the light.
- `sr_draw_circle()`, `sr_fill_circle()` and `sr_fill_arc()` without `SR_DRAW_ANTIALIAS` draw
  the right outline and rows at any size. From a radius of about 800, or an ellipse of similar
  size, their walk overflowed 32 bits and drew the wrong pixels.
- Arcs, polylines and polygons given `SR_DRAW_ANTIALIAS` drew antialiased lines when the scissor
  clipped them and aliased ones otherwise; they now antialias every line.
- macOS and Windows no longer send `APP_EVENT_FOCUSED` before `app_init`: the window takes the
  focus as it is made, and the app now hears of it once `app_init` has returned, as on Linux.
- A textured material's lit colour no longer overflows when modulating a texel by it. It
  wrapped where the lighting passed about 8 times white (4 with specular), which drew streaks
  of the wrong colour, often near where the near plane cuts a perspective-correct surface. The
  lit colour is now held at that bound at the ends of each span. A light several times white
  still saturates every texel bright enough, but a very dark texel may come out darker than
  the light alone would make it. `test_3d_edge_cases` draws two over-lit cubes.

- A triangle list whose allocator has run out no longer asks it again for every triangle: once
  a mesh's triangles or band entries fail to grow, the prepare of that mesh keeps what fits and
  drops the rest without calling the allocator for more.

- `nk_backbuffer_changed` no longer finds a change between identical frames with a tree tab
  open: Nuklear left the tab title's text background uninitialised (fixed in the vendored
  `nuklear.h`). Nothing drawn changes.

- Threads can create backbuffers at once: each still gets a version of its own, where two could
  share one and a banded display then skip a band it should redraw. `SR_ATOMIC_INCREMENT32`
  joins the compiler shims.

- The Waveshare boards in landscape no longer hang once an app has taken all their internal
  RAM. The SPI driver needs a little of it for each transfer, and now takes it from a small heap
  of its own that `malloc` can't use. A transfer that still can't be sent is logged and dropped.
  The ESP32's allocator also puts small blocks in internal RAM only while 16 KB stay free, and
  the rest in PSRAM. The test app uses the platform's allocator, as the other apps do, rather
  than its own.

- On macOS, a pixel size that doesn't fit the screen sizes the window for the largest that
  does, as on Linux and Windows, rather than overflowing it.

- On the ESP32 boards with a CST816 (the T-Display-S3-AMOLED's touch version, the Waveshare V2's
  CST820), a tap that touches and lifts between two frames is no longer lost: it arrives as
  `APP_EVENT_TOUCH_DOWN` and `APP_EVENT_TOUCH_UP` in the same frame, where the controller reported
  it as a tap. A tap the controller recognises after a frame has seen the finger lift is not
  taken for another.

- `Waveshare-S3-Touch-AMOLED-V2` works: its CO5300 panel turned 180 degrees (the test app's
  default there) no longer shows the picture mirrored, with touch flipped top to bottom.

- A textured material lit by a light brighter than about 127 no longer overflows. N.L is held to
  1: a normal stored in 8 bits can be a little longer than 1, and N.L with it, up to 0.6% past 1.
  A few pixels lit almost head on change by one step of their colour.

- `sr_3d.h` compiles with `SR_3D_DEBUG_STRIPS`, `SR_3D_DEBUG_VERTICES` or `SR_3D_DEBUG_CLIP`,
  which warned of an unused variable.

- Triangle lists check the sizes of the blocks they allocate. A size that would wrap leaves a
  list's memory as it was, as running out of memory does. Such a size used to allocate too small a
  block. A segment holds at most 4 GiB of triangles, as its offsets are 32-bit.

- `sr_3d_animator_advance` no longer loses steps shorter than 1/4096 s: what each step leaves
  below that carries into the next. A speed under 1 with fast frames, such as the animation
  viewer's 1/4 speed with vsync off, all but stopped the clip.

## [0.9.0] - 2026-11-30

The first versioned release. Earlier history is in git.

### Added

**`sr_backbuffer.h`: 2D drawing**

- Pixmaps in `SR_PIXEL_888`, `SR_PIXEL_565` or `SR_PIXEL_565_SWAP16` (the default, for SPI
  panels), and 1-bit bitmaps, in memory the library allocates or the caller's own, which can be
  in program memory. Each backbuffer has a scissor that clips what is drawn.
- Pixels, lines, antialiased lines, horizontal and vertical lines, rects (outlined, filled,
  rounded, or filled with a gradient between four corner colours, blended where they aren't
  opaque), circles and ellipses, arcs and sectors,
  triangles, polygons and polylines, and Bezier curves.
- Images scaled to a rect by nearest pixel, with a pixmap's chroma key, or a bitmap's set bits in
  a colour.
- Text in proportional fonts whose glyphs are in a bitmap or a pixmap, Latin-1, clipped to a
  box, and text measurement.
- Triangles and polygons whose vertices carry up to `SR_ATTRIBUTES_MAX_SIZE` attributes,
  interpolated by a scanline function: the library's do colour gradients and premultiplied
  alpha, and the caller's can do anything else. `SR_TRIANGLE_RASTERIZER` picks one of three
  rasterisers, which draw the same pixels.
- Ordered dithering of gradients and blends into 565 (`SR_DITHER`, on by default).
- `sr_draw_callback()`, a caller's function drawn in order with the other calls.
- Displays (`sr_display_t`): a backbuffer the size of the screen, sent whole or a band of rows at
  a time for a screen whose frame doesn't fit in RAM. A banded display records the frame's calls
  and replays them into each band. Sending overlaps drawing the next frame. Displays resize
  between frames, growing their buffers by doubling, and can be turned in steps of 90 degrees.
- 20.12 fixed point, sine and cosine from tables, a reciprocal square root, pixel packing and
  unpacking, and the allocator (`sr_allocator_t`) and parallel job (`sr_run_parallel_t`) types
  everything takes. Nothing is allocated per frame, except as a banded display's recording
  grows, and a failed allocation leaves nothing allocated.

**`sr_3d.h`: 3D meshes**

- Meshes of triangle strips indexing shared positions, normals, texture coordinates and vertex
  colours, in submeshes of one material each, which can stay in program memory.
- Materials: Blinn-Phong lighting from one coloured directional light, smooth or flat; a
  diffuse texture, modulated or replacing the colour, clamped or repeating in each direction;
  perspective-correct or affine; back, front or no culling; depth test and write each on or off.
- Transforms, a look-at, quaternions to combine and blend rotations, and placements (a position,
  rotation and scale) to make a transform from.
- A perspective camera, clipping against the near plane, and culling by bounding box.
- A z-buffer of 1/z (`SR_3D_DEPTH_BITS` fraction bits), cleared lazily.
- `sr_3d_draw_mesh()`, or triangle lists that prepare meshes on several threads while the
  backbuffer is busy and draw them in bands of rows on several threads, with the same pixels for
  any number of bands or threads. Both work on banded displays.
- Profiling and debugging builds: counters, stopping after a stage, and strips, vertices and
  clipping drawn over the picture.

**`nuklear_backbuffer.h`: a Nuklear backend**

- Draws a Nuklear context's commands through `sr_backbuffer.h`, with `sr_font_t` fonts. One
  renderer draws every outline a pixel wide; the default builds thicker strokes from filled
  shapes. `NK_BACKBUFFER_BLEND` blends partly transparent rects.

**Version macros:** `SR_BACKBUFFER_VERSION` and its major, minor and patch parts.

**Platforms, apps and tools**

- ESP32-S3 boards (LilyGO T-Display-S3 and T-Display-S3-AMOLED, Waveshare S3 Touch AMOLED)
  through PlatformIO and Arduino, with touch where the board has it. Desktop harnesses for macOS
  (AppKit), Linux (Xlib) and Windows (Win32 and GDI).
- The test app (`apps/demo`): 2D and 3D scenes, the Nuklear demo and a performance suite. Three
  examples: `hello_2d_world`, `hello_3d_world` and `orbit_camera`. Fonts and meshes they share,
  and the Unity scripts that export meshes.
- Regression tests that hash every scene's frames in every configuration against golden hashes,
  the same on clang, gcc, clang-cl and cl, with coverage and a check of the ESP32 build's pixel
  loops. A local CI that runs them on every platform, and runs the performance suite on boards.

[Unreleased]: https://github.com/m1k0s/sr_backbuffer/compare/v0.9.0...HEAD
[0.9.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v0.9.0
