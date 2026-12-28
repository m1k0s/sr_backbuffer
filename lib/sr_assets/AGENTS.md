# lib/sr_assets

`sr_assets.h` loads asset packs, and writes them with `SR_ASSETS_WRITER` (tools and tests). The
format is the `sr_assets_file_*_t` structs, in the implementation: internal, not API.
Arrays are read in place; the structs pointing to them are built at load, deliberately
(layout-matched loading was decided against: the pack is read-only and pointer sizes differ).

- Packs written are read by older and newer builds: a type is only ever added to
  `sr_assets_type_t`, a field only at a record's end (the section's `record_size` covers it).
  Anything else raises `SR_ASSETS_FORMAT_VERSION`, and then the loader must still read format 4,
  1.0's, which it refuses as it is: every 1.x loads 1.0's packs. The record sizes are checked at
  compile time.
  Records in arrays of their own (submeshes, a prefab's animations) have no size in the pack, so
  they can't grow: only their reserved bytes are left.
- A struct with no pointers is read in place: `sr_glyph_t`, `sr_sprite_frame_t`, and a prefab's
  nodes, cameras, lights and channels and a scene's fog. Its layout is the format. Keep new ones so, with indices for
  pointers, rather than a record copied field by field.
  A prefab's particles are the exception: their emitter, `sr_3d.h`'s own, points to its sprite.
- A pack is untrusted input: whatever the draw calls follow (array extents, strip and colour
  indices, bones, references between records) is checked at load, which returns NULL rather
  than asserting. A new field the draw calls read gets a check that says why through
  `sr_assets_refuse()`, and a pack that fails it alone in `tools/check/check_assets.c`.
  Counts aren't checked when the block's size is added up: in 64 bits.
- Prefabs and scenes are checked against what `sr_3d_scene.h` asserts, so an assert added there needs
  a check here. It includes that header for its types alone: call none of its functions.
- Pixmaps are `SR_PIXEL_RGB565_SWAPPED` in the pack, alpha pixmaps' colours too, read in place
  in builds of it; others convert at load (`sr_assets_pixel`), and the writer converts back
  (`sr_assets_writer_565`).
  The two must round-trip exactly for 565-exact colours: `check.c`'s `3d_assets_pack` must
  match `3d_assets` in `pixel888` too.
- `MeshExporter.cs` writes the same format, less fonts: change it with the
  structs (`PackCheck.cs` loads its prefabs and scenes).
- `tools/assets/make_pack.py` makes a pack and its ids header from generated mesh, font, prefab and
  scene headers, hand edits kept (Ruin Dash's fonts: the command is in the script's docstring).
  Ruin Dash's meshes' pack is MeshExporter.cs's Export Asset Pack (Flattened)..., which `--compare`
  checks, and scene_raid's its Export Asset Pack... (`app.c` says of what). An app doesn't compile
  the headers' data, so a header changed without rerunning it changes nothing, and no check says
  so: rerun it and commit both outputs. pack_viewer's `anim_test.srpack` is `ExportTest.cs`'s, and its
  `fonts.srpack` is `make_pack.py --names FONTS`'s, of minogram_6x10, font8x8_basic and
  proggy_clean_8pt_7b. The clicks in `tools/check/scripts/pack_viewer.txt` go by what both hold.
  A pack holding an OFL font ships the OFL beside it.
  `--view PACK PNG [IDS]` draws a pack to look at; `--dump PACK [IDS]` lists its prefabs' nodes,
  lights and scopes and its assets as text, to ask whether something is in an export. Headers
  build with the desktop warnings as errors, which checks generated ones. The C is `make_pack.c`;
  `make_pack.py` generates only the tables of the headers' assets that it links with.
- `tools/assets/m3g_to_header.py` turns M3G files into headers of a scene or a prefab, several
  meshes (`<NAME>_MESHES`) and sprites (`<NAME>_SPRITES`) that share their textures, materials and
  sheets, which make_pack.py packs: the writer shares one only between assets pointing at the
  same struct. `--flatten` writes meshes alone, in the root's space. `check_m3g.py` checks its choices
  (blending, sprites, nodes' placements and shears, names, the background).
- After changing `m3g_to_header.py`, `tools/assets/convert_corpus.py` converts the M3G corpus with
  it and with master's, in parallel, and says what changed in which files; again with
  `-- --flatten` when changing what both share. Don't write another loop for it: it caches both.
