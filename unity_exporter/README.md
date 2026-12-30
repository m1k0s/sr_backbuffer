# The Unity package

`package/` is a Unity package (Unity 2022.3 or later) that exports models, prefabs, sprites and
scenes for `sr_3d.h`, `sr_3d_scene.h` and `sr_assets.h`, shows the open scene as a board would
draw it and lets C# scripts draw with the library. A project has it from one file that holds all of
it, or reads it from a checkout of this repository.

## Installing it

Download `com.steliaros.sr_backbuffer.unity-<version>.tgz` from the
[latest release](https://github.com/m1k0s/sr_backbuffer/releases/latest) (1.0.0 is older than the
package and has none). In Unity, open Window > Package Manager, choose + > Add package from
tarball... and pick the file. The project goes on reading it from where it is, so keep it with the
project, such as in its `Packages` folder. It has the libraries of macOS, Windows and Linux, and the
source that iOS, Android and Web players are built with. To update, add the newer release's file in
the same way.

The package has the library's version: 1.2.0 of the package draws with sr_backbuffer 1.2.0 and
exports packs for it. The C# API is new and may still change in a minor version.

### From a checkout

To change the library or the exporter, or to use what no release has yet, have the project read the
package from a checkout. Choose + > Add package from disk... and pick
`unity_exporter/package/package.json`. Or, with the project closed, add a line to the dependencies
in its `Packages/manifest.json`, with an absolute path or one from the `Packages` folder:

```json
"com.steliaros.sr_backbuffer.unity": "file:/path/to/sr_backbuffer/unity_exporter/package",
```

To use another checkout's exporter, change the path.

Its libraries aren't in the checkout: the live view's Build It button builds them, or
`unity_exporter/native/build.sh`. `unity_exporter/native/package.sh` packs a `.tgz` such as a
release's, with the libraries of the system that it runs on, a Mac or Linux, alone.

### From copied scripts

A project that holds copies of the scripts (`MeshExporter.cs`, `TriangleStripper.cs`,
`ExportTest.cs`, `PackCheck.cs`, `ExporterSync/` and `SrFade.cs`) must lose them and their `.meta`
files first. Scenes and prefabs that use `SrFade` keep it: it is the package's `SR.Fade`, which has
the same GUID. A script that names it needs the new name.

## The menus

All of them are under SR. Assets > SR is in the Project window's right-click menu too, and
GameObject > SR in the Hierarchy's.

| Menu | What it does |
|---|---|
| Assets > SR > Export Pack... | Opens the Packs window with the selected prefabs, models, scenes and sprites as a new pack. |
| Assets > SR > Export Pack Again | Exports the last pack again, with its own settings into the same file, with no dialog. |
| Assets > SR > Export Meshes... | Writes each selected prefab and model as a C header, for `sr_3d_draw_mesh()`. |
| GameObject > SR > Export Mesh... | Writes the selected GameObject as a header. |
| Window > SR > Live View | Shows the open scene as a board would draw it (below). |
| Window > SR > Packs | Shows the packs exported from the project, to change and to export again. |

Any of them can have a key of your own: Edit > Shortcuts (on a Mac, Unity > Shortcuts), under Main Menu.

## The Packs window

Export writes the pack that is shown (`.srpack`) and a header of its ids. The menu at the top chooses
among the packs exported from the project, each of which keeps its own settings:

| Setting | What it is |
|---|---|
| File | Where the pack goes. A new pack asks when it is first exported. |
| Assets | What it is made of. Drag more onto the list from the Project window. |
| Each prefab as one mesh | For a game without a scene graph. Scenes are left out. |
| Keep names | The pack holds its names too, which `pack_viewer` shows and a game doesn't need, and every GameObject as a node. |

Remove takes a pack off the list and leaves its files. The list is yours, not the project's: it is in
the project's `UserSettings` folder, as the files may be in your own checkout of a game.

The first export after Unity loads its scripts can take seconds, as it strips each mesh; later ones
strip only what has changed.

## A pack in the project

Select a `.srpack` file in the Project window, and the Inspector lists what is in it: scenes, prefabs,
meshes, sprites, sprite sheets, textures, materials, animation clips and fonts, each with its nodes,
triangles, size or length. Triangles are those of the strips, and a scene's or a prefab's are what
all its nodes draw. A pack that was exported without names gets them from its ids header
(`raid_assets.h` beside `raid.srpack`), and without that file shows ids.

The file's icon, and the Inspector's preview, is a picture of the pack as the library draws it: its
first scene through the scene's camera, or else up to nine of its prefabs, meshes, sprite sheets,
fonts or textures. It is drawn as Unity imports the pack and kept in the project's `Library` folder, so
nothing is added to `Assets`. Both need the library, as the live view does: once it is built or
rebuilt, Unity imports the packs again by itself.

## The live view

Window > SR > Live View shows the open scene as the library draws it, in RGB565 at a board's size, and
follows each edit: something moved, added, deleted or undone, a light, a material, a texture. The
scene needn't be saved. It draws what a pack without names does. In Prefab Mode it shows the prefab,
lit as `pack_viewer` lights one. Dock it beside the Scene view, whose camera it looks through until
you choose the scene's own.

It needs a library that the window's Build It button builds, or `unity_exporter/native/build.sh`
(`build.bat` on Windows). A package that came as a `.tgz` has it. After a change to the library in
`lib/`, build it again: an open window loads the new one at once.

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

## Drawing with the library in C#

The namespace `SR` is the whole library in C#: `SR.Backbuffer` for 2D, `SR.ZBuffer`, `SR.Mesh` and
`SR.Camera` for 3D, `SR.World` for the scene graph and `SR.Assets` for asset packs. It runs in the
editor, in Edit Mode and Play Mode, and in players, with Mono or IL2CPP, on:

| System | Processors | |
|---|---|---|
| macOS | Apple's and Intel's | 10.13 or later, or 11 on Apple's |
| Windows | x64 | |
| Linux | x64 | glibc 2.34 or later, as in Ubuntu 22.04 and Debian 12 |
| iOS | ARM64, and the simulator's | IL2CPP |
| Android | ARM64 and ARMv7 | IL2CPP alone: a new project's Scripting Backend may be Mono |
| Web | WebAssembly | IL2CPP, and 3D is drawn on one thread |

It needs a library, which the live view's Build It button builds, or `unity_exporter/native/build.sh`
(on Windows `build.bat`, which needs Visual Studio's C++ build tools and its C++ Clang tools). A
package that came as a `.tgz` has it. A player needs the library of its own system: one for Windows,
built in a Mac's editor from a checkout, needs `sr_unity.dll` (in RGB565, `sr_unity_rgb565.dll`) from a
Windows machine in `package/Runtime/Plugins/`. An iOS, Android or Web player needs none: IL2CPP compiles
the library into it from `package/Runtime/Source/`, where any system's build puts it.

Write the names with `SR.`, not `using SR;`: Unity has a `Mesh`, a `Camera` and a `Color` too.

```csharp
using UnityEngine;

public class Game : MonoBehaviour
{
    public SR.Pack pack;        // Drag a .srpack file onto it.
    public SR.Screen screen;    // On a Quad, or a RawImage.

    private SR.World _world;
    private SR.Node _crate;

    private void OnEnable()
    {
        _world = new SR.World(pack.assets.Get<SR.Scene>(RaidAssets.SCENE_YARD));
        _crate = _world.Instantiate(pack.assets.Get<SR.Prefab>(RaidAssets.PREFAB_CRATE));
        screen.draw += Draw;
    }

    private void OnDisable()
    {
        screen.draw -= Draw;
        _world.Dispose();
    }

    private void Update()
    {
        _crate.placement.position.x += Time.deltaTime;
        _world.Advance(Time.deltaTime);
    }

    private void Draw(SR.Screen screen)
    {
        _world.Draw(screen.backbuffer, screen.zBuffer);
        screen.backbuffer.DrawText("Score 10", 4, 12, SR.Font.BuiltIn, Color.white);
    }
}
```

- **Packs.** A `.srpack` file in the project is an `SR.Pack`. Exported into the project's `Assets`
  folder, `raid.srpack` comes with `raid_assets.cs`, whose `RaidAssets` holds the ids of its
  assets.
- **Screens.** `SR.Screen` shows what `draw` drew, each frame of Play Mode. `SR.Display` is the
  same without the component, to draw when you like. `screen.PixelAt(hit.textureCoord)` gives the
  pixel for `World.Pick()`.
- **Threads.** 3D in an `SR.Screen` or an `SR.Display` is drawn on every processor, or on
  `SR.Threads.count` threads: 1 is the calling one alone, as it always is on the Web. It is queued, then drawn together at the
  next 2D call or in `Present()`, which `SR.Screen` calls after `draw`. Until then, leave the meshes,
  textures and materials that it uses as they are, and the fog that a world's `fog` refers to. Nodes
  can change at once, and `Dispose()` draws what is queued first. An `SR.Backbuffer` made with `new`
  is drawn at once, on the calling thread. Call the library from one thread at a time.
- **Numbers.** `SR.Fixed` is the library's fixed point. Floats and ints turn into one by
  themselves. `(float)x` turns it back. Colours do so too, between Unity's `Color` and
  `SR.Pixel`.
- **Pixels.** They are in `SR_PIXEL_XRGB8888`, which has every colour that Unity's `Color32` has. For a
  board's look, with its RGB565 colours and their dithering, add `SR_PIXEL_RGB565` to Project Settings >
  Player > Scripting Define Symbols. Unity keeps those for each platform, and the editor uses the ones of the
  platform that is active. Nothing else changes in a script, unless it uses `SR.Pixel.bits`, which is
  then a `ushort`, or compares a pixel's `Color32` with the colour that it was drawn in, which has lost its
  low bits: compare it with that colour as an `SR.Pixel`. The packs' thumbnails are in RGB565 then too. A
  symbol given to one build alone (`BuildPlayerOptions.extraScriptingDefines`) isn't enough: the player is
  built without the library that it needs.
- **Coordinates.** Unity's z is away from the viewer and the library's is towards it.
  `SR.Convert.ToSR()` and `SR.Convert.ToUnity()` turn positions, rotations, transforms and cameras.
- **What to dispose of.** Whatever `new` made of `Backbuffer`, `ZBuffer`, `World`, `Particles` and
  `TriangleList`, or `Assets.Load()` loaded: call `Dispose()` on each, once. When Unity reloads the
  scripts, what wasn't disposed of is freed and the Console names it.
- **Mistakes.** A failed assert of the library's is an `SR.AssertException` that says which. Using
  another copy of a handle after its `Dispose()` is an exception too, until 8 MB more has been
  freed. An assert that fails as queued 3D is drawn is thrown by the call that draws it, such as
  `Present()`, and the rest of the queue isn't drawn. The library's asserts are in the editor and in Development Builds. A released player has
  none, so a call that breaks its contract there can do anything, as in C: try a game in one of the
  others first.
- **`SR.Native`** has every C function under its own name, with C's pointers, for what the methods
  leave out, such as displays, probes and scanline functions. It takes `unsafe` code.

A `Ref`, such as `Get()`'s, is an address: it isn't checked and lasts as long as its pack.

After a change to the library in `lib/`, build it again. When Unity next has the focus, it reloads
the scripts and the new library with them. The players' libraries are built with it: a player has
the library as it was when the player was built.
