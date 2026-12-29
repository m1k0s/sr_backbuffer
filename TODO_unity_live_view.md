# A live view in Unity

A design, proposed: a window in Unity's editor that shows the open scene as the library draws it on
a board, and follows every edit as it is made. Unity stays the general editor, for placing, lighting
and animating. The live view only shows; it edits nothing.

Seeing a change today takes an export through a menu and a save dialog, a rebuild of `pack_viewer`,
as packs are resources copied into the app, and finding the place again with its camera. The export
alone takes about a second.

## What it does

**Window > SR Live View** docks beside the Scene view.

- **It follows edits**: an object dragged, a light or material changed, something added, deleted or
  undone. The scene needn't be saved.
- **It follows the Scene view's camera**, or shows the scene's own camera: a toggle.
- **It draws at a board's size** in `SR_PIXEL_RGB565`, scaled up without smoothing, so it shows the
  board's dithering, per-vertex lighting, fog and draw order. The panels' sizes are presets.
- **It plays the animations**, or holds them at the start: a toggle.
- **It shows the pack's size**, and what the exporter refused or couldn't keep, in the window rather
  than in dialogs. When an export fails, the last picture stays, dimmed.
- In Prefab Mode it shows the prefab, lit as `pack_viewer` lights one.

It can't show speed, which is measured on the boards, or what a game's own code does.

**Assets > Export Asset Pack Again** repeats the last export, with the same assets and file and no
dialog. The window has no save button of its own: a game's pack often holds more than the open
scene, and would be replaced by less.

## How it works

```
a change in the scene -> MeshExporter's PackOf(), in memory -> sr_assets_load() -> a world
the Scene view's camera moves ---------------------------------------------------> redraw
```

The pack is the transport. The exporter makes one already, and drawing it shows the same bytes that
a board would load, so a fault in the exporter shows too.

| Scene | Renderers | Export now | With strips remembered |
|---|---|---|---|
| `arena1` | 70 | 974-1104 ms | 26-28 ms |
| `arena2` | 35 | 925-966 ms | 21-23 ms |
| `anim_test` | 21 | 1193-1277 ms | 47-53 ms |

**The second goes on triangle strips.** `TriangleStripper` tries every start for every strip, on
meshes that haven't changed since the last export. Keeping each submesh's strips, found by a hash of
its triangles, gives byte-identical packs. The first export after Unity starts still takes the
second. This helps the menu's exports too, and is worth having whatever happens to the rest.

**Changes** come from `ObjectChangeEvents.changesPublished`, which reports what the editor's tools
and undo change. Reimported textures and models come from an `AssetPostprocessor`. A script that
moves objects without `Undo` isn't reported, so the window has a Refresh button. If an export takes
over 100 ms, the view waits until the mouse is let go.

**Drawing** takes 0.8 ms at 536x240, with the copy into the texture. The library draws into its own
pixmap. The copy then turns the rows over, as Unity's first row is the bottom one, and widens 565 to
`BGRA32`. Unity's own `RGB565` textures have no sRGB form, so their colours would be wrong in a
project in linear colour space.

**The native side** is one C file with a flat interface, so no struct of the library's crosses into
C# and there is nothing to generate:

```c
sr_view_t* sr_view_create(void);
void sr_view_destroy(sr_view_t* view);
// Copies and loads a pack. If it is refused, keeps the last one and writes why.
bool sr_view_load(sr_view_t* view, const void* pack, uint32_t size, char* error, uint32_t error_size);
void sr_view_advance(sr_view_t* view, sr_fixed_t seconds);
// Draws into BGRA32 pixels, bottom row first. camera is 12 numbers of a transform, then the field of
// view and the planes; NULL for the scene's own.
bool sr_view_draw(sr_view_t* view, int32_t width, int32_t height, const sr_fixed_t* camera,
                  void* pixels, char* error, uint32_t error_size);
```

**Asserts mustn't close Unity.** The file is built with an `assert.h` of its own, which jumps back
out of these functions (`setjmp`) and returns the assertion's text as the error. The view draws on
one thread, so the jump never leaves another thread's stack.

**The exporter** changes in four ways: it remembers strips; `PackOf()` also takes an open scene that
was never saved, or a prefab being edited; textures that aren't readable are listed in the window,
with a button to make them so, rather than asked about in a dialog; and exports for the view log
nothing.

## Where it lives

`unity_exporter/` becomes a local Unity package: a `package.json`, an assembly definition for the
editor and one for `SrFade.cs`. The Unity project's manifest points at the folder in a checkout
(`file:`).

- Nothing is copied into the project any more, so `sync/` goes. Trying another worktree's exporter
  is a change of path in the manifest.
- `SrFade.cs` must keep the GUID in the project's `.meta` file, or prefabs that use it lose it.
- `unity_exporter/native/build.sh` builds the library for the Mac. The binary isn't committed.
  `check.sh` builds it too, and compares a picture with `make_pack.py --view`'s.
- Unity keeps a native library loaded until it restarts, so a change in `lib/` shows after a rebuild
  and a restart.

## Steps

1. The exporter remembers strips.
2. `unity_exporter/` as a package.
3. The live view of a scene, then of a prefab.
4. Export Asset Pack Again.

Later, if wanted:

- Reload the native library when it is rebuilt, without a restart, by loading it with `dlopen`. That
  makes the view follow work on the library itself too.
- Show what a frame costs in triangles and pixels (`SR_3D_PROFILE_COUNTERS`).
- Windows and Linux editors.

## Alternatives

| | For | Against |
|---|---|---|
| **A window in Unity** (chosen) | Follows each edit and the Scene view's camera. | A native library in the editor. |
| `pack_viewer` reloads a pack that changes, and Unity exports on save | The least work. | Changes show only on save, in another window, with another camera. |
| `pack_viewer` grown into an editor | Independent of Unity. | A general editor is far more work, and Unity is one. An editor for one game's levels is another matter, and nothing here stands in its way. |

## C# bindings of the whole API

Not needed for the live view, so left until something needs them, such as a game or a level editor
written in C#. The design is in this file's first version (`git show
ceb8aa22:TODO_unity_plugin.md`): a script generates them from clang's syntax tree. A throwaway one
bound all 153 functions, and every struct's layout matched C's in the editor and in an IL2CPP
player. Nuklear is left out.

## What was tried

In a clone of the exporter's Unity project, in batch mode, on an M3 Pro with Unity 2022.3.62f3:

- The three scenes above, exported in memory, loaded and drawn in 565. `arena1` looks as Unity draws
  it, from its own camera and from a moved one.
- Nine edits made with `Undo`, as the Scene view makes them: five steps of a drag, a light's colour,
  a material's colour, a new object and an undo. Unity reported each one, and each was exported and
  redrawn in 25-30 ms. A move without `Undo` wasn't reported.
- Strips remembered: the packs' bytes were the same as without.
- A failed assert caught and returned as text, outside Unity but on its Mono runtime.

Not tried: the window itself, a mouse dragging in the Scene view, reimported assets, Prefab Mode, a
domain reload and larger scenes. `kenney.unity` doesn't export as it is: the exporter refuses its
clip `emote-yes`, which its models have at different indices.
