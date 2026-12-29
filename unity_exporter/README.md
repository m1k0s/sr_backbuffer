# The Unity package

`package/` is a Unity package (Unity 2022.3 or later) that exports models, prefabs, sprites and
scenes for `sr_3d.h`, `sr_3d_scene.h` and `sr_assets.h`. A project reads it from this repository's
checkout, so nothing is copied.

## Installing it

In Unity, open Window > Package Manager, choose + > Add package from disk..., and pick
`unity_exporter/package/package.json`. Or, with the project closed, add a line to the dependencies
in its `Packages/manifest.json`, with an absolute path or one from the `Packages` folder:

```json
"com.sr_backbuffer.unity": "file:/path/to/sr_backbuffer/unity_exporter/package",
```

To use another checkout's exporter, change the path.

A project that holds copies of the scripts (`MeshExporter.cs`, `TriangleStripper.cs`,
`ExportTest.cs`, `PackCheck.cs`, `ExporterSync/` and `SrFade.cs`) must lose them and their `.meta`
files first. Scenes and prefabs that use `SrFade` keep it, as the package's has the same GUID.

## The menus

| Menu | What it writes |
|---|---|
| File > Export > Export Mesh | The selected GameObject as a C header, for `sr_3d_draw_mesh()`. |
| Assets > Export Meshes... | Each selected prefab and model as a header. |
| Assets > Export Asset Pack... | The selected prefabs, models, scenes and sprites as one pack (`.srpack`) and a header of its ids. |
| Assets > Export Asset Pack (Flattened)... | The same, with each prefab one mesh, for a game without a scene graph. |
| Assets > Export Asset Packs With Names | Ticked, packs hold their names too, which `pack_viewer` shows. |

The first export after Unity loads its scripts can take seconds, as it strips each mesh; later ones
strip only what has changed.
