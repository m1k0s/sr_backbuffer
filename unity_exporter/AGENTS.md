# unity_exporter

`package/` is a Unity package, read in place by projects (`README.md`: installation, menus):
`Editor/MeshExporter.cs`, `Editor/TriangleStripper.cs` (compiles outside Unity), `Runtime/Fade.cs`
(fades a GameObject's subtree) and the C# bindings (`native/AGENTS.md`). They run in the Unity
project that exports the meshes (`~/Personal-Unity/Crash/`), whose `Packages/manifest.json` names a
checkout's `package/`: another worktree's reaches it only when the user changes that path, so say so
when handing one over and to change it back before the worktree goes.

- Unity writes a `.meta` file beside each new file in `package/`: commit them. `Fade.cs.meta`'s
  GUID is how scenes and prefabs find the component. What Unity shouldn't import goes elsewhere,
  or in a folder named `...~`.
- `check.sh` type-checks the package against each installed Unity, without opening it, then checks
  the pack writer, the live view's library, the bindings and the packs' inspector (`check.sh PNG`
  keeps a drawing). Run it after every change here. Nothing outside Unity reads GameObjects or opens
  windows: test those changes with `run_in_unity.sh` (`-p` copies the user's project), never in the
  user's.
- `Editor/LiveView.cs` (Window > SR > Live View) exports what is open after each edit (`PackOfOpen`)
  and draws it with `native/`'s library, whose functions `NativeView.cs` and `native/check.py`
  repeat. Its packs are the menu's without names, byte for byte. An export mustn't mark the open scene
  as edited, as sampling a clip does, or it would start the next: it samples copies.
  Unity keeps a window's private fields through a script reload, with null strings empty, unless
  they are `[NonSerialized]`.
- A `.srpack`'s inspector lists `PackContents.cs`'s text and shows `PackPicture.cs`'s thumbnail, drawn
  at import. `InspectorCheck.cs` runs both outside Unity: they call nothing of the editor's. A change
  to the drawing raises `PackImporter`'s version, or packs keep their old ones.
- A mesh lives with its users: `apps/content/meshes/` when two or more apps include it, else its
  app's `meshes/` (included as `"meshes/<name>.h"`). Both exports start in the folder holding the
  header; move a header when its users change.
- A mesh's header is named after its prefab and `apps/content/meshes` is on every build's
  include path, so one named like another header (Mini Forest's `platform` as `platform.h`) hides it
  from every build: rename the export (`platform_tile.h`).
- A material's texture is baked into triangle colours only when its name has
  `(Bake Vertex Colors)`; untagged, an untextured export draws white. `(Ignore Vertex Colors)`
  drops a model's unused vertex colours, which Unity's importer can't, and past 256 colours
  refuse to export.
- Textures are exported top row first, as the library's images are, and texcoords' v as
  1 - v (`TopRowFirst`, `TopDownTexCoord`); Unity's own are bottom row first. A sprite's rect
  is converted the same way (`CellOf`).
- A sheet gets a table when its frames have empty edges, an atlas trimmed them, or a pivot isn't at the
  centre or the bottom, where the whole frame is enlarged to put it (`SheetOf`, `TableOf`).
- A texture with Generate Mip Maps on exports with Unity's own levels (`AddMipmaps`), if its size is
  powers of two. `ExportTest.cs`'s textures have none, and `check.sh` can't reach Unity's.
- A material exports its own emissive colour. A scene's sky ambient colour is its environment's last
  node, an ambient light; prefabs, meshes and headers hold none, so the game gives it.
- A material blends, adds, writes depth and culls as its shader's first pass that draws colour
  does (`DrawnPassState`), read from the serialized shader, as Unity has no API for it. That decides
  what its texture's alpha does (`TextureAlpha`): many textures hold a gloss there. Unity leaves
  alpha in a texture whose Alpha Source is None if a platform's override has an alpha format.
- A pack's materials in queues after the opaque ones are raised above its opaque layers
  (`BuildPack`'s `LayerOf`): Transparent-20 is layer -20, but draws after Geometry+10.
- A texture's tiling and offset become `texcoord_scale` and `texcoord_offset` (`TexCoordMove`
  turns v over). A mesh's own texcoords outside 0 to 1 are moved by whole turns and set
  `texcoords0_scale` (`FitTexCoords`). Either sets `texture_wrap` where it passes the texture's
  edges; each mesh has its own copy of a material, so `BuildPack` merges the copies' flags.
- `WritePack` writes a pack (`Packs.cs`, `PacksWindow.cs`) and its ids header: prefabs and models as
  prefabs of nodes, scenes as scenes (`PrefabBuilder`), and sprites. Flattened, each prefab is one
  mesh, as in Ruin Dash's pack. Names are for pack_viewer (`make_pack.py --names`), and draw a few
  pixels differently, as groups that aren't folded away round.
- A node's id is its name's hash only if it is tagged: untagged plain groups are folded away. With
  names, every GameObject is a node with an id (`NamesAll`). Its scope is its layer's bit, so a pick
  misses what Unity's raycasts ignore (layer 2).
- An Animator's clips are sampled on every node under it (`SampleAnimation`) and baked into its
  skins, which loop only as `clip.isLooping` says so both agree; skins' bones aren't nodes
  (`AddOnBone`). Nothing outside Unity samples a clip: `PackCheck.cs` builds an animation by hand,
  and `ExportTest.cs` builds prefabs and a scene in the Unity project, exports them with the menu's
  `PackOf` and renders Unity's view to compare with `--view` (its header has the command).
  The menu makes the same bytes of the same assets, with names ticked: keep it so.
- A pack's meshes are sampled in their nodes' space (`SpaceRoot`); null keeps world space, and the
  flattened and header exports bit for bit. Values must be those that a mesh's header gives the C
  compiler (`FixedOfText`, `TexCoordOfText`, `Pixel565`), and records the `sr_assets_file_*_t`
  structs: `tools/assets/make_pack.py --compare PACK HEADER...` checks an export against the headers
  of the same meshes.
- The sprites that clips give a `SpriteRenderer`, and its own, are the frames of one sheet
  (`SpritesShown`), in one image: the texture they were cut from, else the atlas page they are all
  on (`CellsOf`), else the export is refused. Atlases rest on Unity's editor packing (`SpritesOf`).
  Test a change to either with `ExportTest.BatchAtlas`.
- A clip's curves on materials become channels of the submeshes (`AnimatedMaterials`), read from the
  curves, not from the posed renderers, whose property blocks `SR.Fade` writes too. In Unity
  2022.3: `material._Color.r` reaches every slot whose material has `_Color`; `material[1]._Color.r`
  binds nothing; and once a clip has one component of a property, those without a curve are 0, not
  the material's. An alpha is a transparency only on a material that blends in Unity.
- Skins placed and animated alike share a mesh (`SkinKey`), as a prefab's and its instances' in a scene
  do: whatever else `CreateSimpleMesh` comes to read of a skin goes in the key.
- Lights and cameras are read as `SampleAnimationClip` poses them (`AnimatedComponents`), not from
  their curves, which only tell where they jump. A light that a clip disables is black.
- A particle system never stops an export: `ParticlesOf` maps what `sr_3d_particles_emitter_t` can
  hold and names the rest in `lost`, for one warning a system, and `PackPrefabRecord` brings values
  within what `sr_assets.h` checks. Its texture is read whether or not it is readable (`DrawnPixels`),
  as Unity's own never are, and has the start, material and lifetime's mean colours baked in. A clip's
  curve on its emission reaches it as `EmissionModule.rateOverTime.scalar`.
- A change to the mesh data's layout is made here too, and applied by script to every generated
  file in `apps/*/meshes/` and `apps/*/make_pack_reference/` (headers kept only to check a
  pack against); tell the user, who re-exports. Those files carry hand edits, so
  diff a re-export against the file it replaces.
