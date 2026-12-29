# The Unity package

`package/` is a Unity package (Unity 2022.3 or later) that exports models, prefabs, sprites and
scenes for `sr_3d.h`, `sr_3d_scene.h` and `sr_assets.h`, and shows the open scene as a board would
draw it. A project reads it from this repository's checkout, so nothing is copied.

## Installing it

In Unity, open Window > Package Manager, choose + > Add package from disk..., and pick
`unity_exporter/package/package.json`. Or, with the project closed, add a line to the dependencies
in its `Packages/manifest.json`, with an absolute path or one from the `Packages` folder:

```json
"com.steliaros.sr_backbuffer.unity": "file:/path/to/sr_backbuffer/unity_exporter/package",
```

To use another checkout's exporter, change the path.

A project that holds copies of the scripts (`MeshExporter.cs`, `TriangleStripper.cs`,
`ExportTest.cs`, `PackCheck.cs`, `ExporterSync/` and `SrFade.cs`) must lose them and their `.meta`
files first. Scenes and prefabs that use `SrFade` keep it: it is the package's `SR.Fade`, which has
the same GUID. A script that names it needs the new name.

## The menus

| Menu | What it writes |
|---|---|
| File > Export > Export Mesh | The selected GameObject as a C header, for `sr_3d_draw_mesh()`. |
| Assets > Export Meshes... | Each selected prefab and model as a header. |
| Assets > Export Asset Pack... | The selected prefabs, models, scenes and sprites as one pack (`.srpack`) and a header of its ids. |
| Assets > Export Asset Pack (Flattened)... | The same, with each prefab one mesh, for a game without a scene graph. |
| Assets > Export Asset Pack Again | The last pack again, of the same assets into the same file, with no dialog. |
| Assets > Export Asset Packs With Names | Ticked, packs hold their names too, which `pack_viewer` shows. |

The first export after Unity loads its scripts can take seconds, as it strips each mesh; later ones
strip only what has changed.

## The live view

Window > SR Live View shows the open scene as the library draws it, in RGB565 at a board's size, and
follows each edit: something moved, added, deleted or undone, a light, a material, a texture. The
scene needn't be saved. In Prefab Mode it shows the prefab, lit as `pack_viewer` lights one. Dock it
beside the Scene view, whose camera it looks through until you choose the scene's own.

It needs a Mac, and a library that the window's Build It button builds, or
`unity_exporter/native/build.sh`. After a change to the library in `lib/`, build it again: an open
window loads the new one at once.

| In the toolbar | What it does |
|---|---|
| The screen | Which board's screen it draws for. Portrait, at the bottom of the menu, stands it upright. |
| The camera | Which one it looks through: Scene View Camera, or the scene's own by its name, such as Main Camera. |
| Animate | Plays the animations and particles, which are otherwise held at their start. |
| Refresh | Exports the scene again. Use it after a script has moved something without `Undo`, which Unity doesn't report. |

At the right are the size of the scene's pack and how long its export took. Under the picture is
what the exporter warned of. If it refuses the scene, the window says why, and dims the last picture
until the scene can be exported.

Through the Scene view's camera, the Scene view's fog switch turns the picture's fog on and off too,
and surfaces close to one another can show through each other more than they would in the game:
check those through the scene's own.

The library fogs a mesh at its vertices, not at each pixel as Unity does, so large triangles, such as
a ground's, fade differently from Unity's picture. A board draws them the same: split them, or make
the fog's range longer.

The view waits while Unity is in Play Mode or the Animation window previews a clip. It doesn't show
how fast a board draws the scene: measure that on the board.
