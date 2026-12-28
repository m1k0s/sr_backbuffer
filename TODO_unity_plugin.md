# A Unity plugin

A design, proposed: a Unity package that draws with the library into a texture, from C#, with the
whole public API bound. Nothing is built yet. A throwaway version of the risky parts was, and its
results are under "What was tried".

## In short

- **Rendering: a video texture.** The library draws on the CPU into its own pixmap. A finishing pass
  copies the frame into a `Texture2D`'s memory, and `Apply()` uploads it. No Unity rendering API is
  used, so it works in every render pipeline.
- **Binding: generated** from the headers by a script that reads clang's syntax tree. It makes two
  layers: `Native`, the C functions as they are, and methods that need no `unsafe`.
- **Data: a pack for what is authored, structs for what is made at run time.** A `.srpack` in
  `Assets/` is an imported asset. A pack isn't the general way across the boundary, as "Data"
  explains.
- **One pixel format at first**, `SR_PIXEL_XRGB8888`, into a `BGRA32` texture.
- **Failed asserts become C# exceptions** in the editor, where they would otherwise close it.

## What the caller writes

```csharp
using Sr;
using UnityEngine;

public class Level : MonoBehaviour
{
    public SrScreen screen;     // owns the texture, and shows it on its object's renderer
    public SrPack pack;         // level.srpack, a file in Assets/

    SrWorld world;
    uint goblin;

    void OnEnable()
    {
        world = new SrWorld(pack.Get<SrScene>("level"));
        goblin = world.Instantiate(pack.Get<SrPrefab>("goblin"), world.root);
        screen.draw += Draw;
    }

    void OnDisable()
    {
        screen.draw -= Draw;    // waits for a draw that is running
        world.Dispose();
    }

    void Update()
    {
        world.Advance(Time.deltaTime);
        world.Node(goblin).value.placement.position.x += 0.5f * Time.deltaTime;
    }

    void Draw(SrBackbuffer backbuffer, SrZBuffer zBuffer)
    {
        world.Draw(backbuffer, zBuffer);
        backbuffer.FillRect(4, 4, 60, 8, Color.red);
        backbuffer.DrawRect(4, 4, 60, 8, Color.white, thickness: 2);
    }
}
```

Without the component, for an editor window, a test or the caller's own timing:

```csharp
using var target = new SrTexture(320, 240);
target.backbuffer.Clear(Color.black);
target.backbuffer.FillCircle(100, 60, 120, 120, Color.yellow);
target.Present();
rawImage.texture = target.texture;
```

## Rendering

`SrTexture` and `SrScreen` split the work as `NSGIF` and `GIFPlayer` do: a plain class that owns the
native side and the texture, and a component that decides when to draw.

```csharp
public sealed class SrTexture : IDisposable
{
    public SrTexture(int width, int height, bool zBuffer = false);
    public SrBackbuffer backbuffer { get; }
    public SrZBuffer zBuffer { get; }
    public Texture2D texture { get; }
    public void Finish();       // any thread: copies the frame into the texture's memory
    public void Apply();        // main thread: uploads it
    public void Present();      // both
    public void Dispose();
}

public sealed class SrScreen : MonoBehaviour
{
    public int width, height;
    public bool zBuffer;
    public bool threaded;       // draws while Unity renders, and shows a frame later
    public FilterMode filterMode;
    public event Action<SrBackbuffer, SrZBuffer> draw;
    public Texture2D texture { get; }
    public Vector2Int PixelAt(Vector2 uv);  // a RaycastHit's textureCoord, for SrWorld.Pick()
}
```

**The finishing pass** is the main departure from NSGIF, which decodes straight into the texture's
memory. Drawing there directly has two faults. The library's first row is the top one and Unity's is
the bottom, and `pitch` is unsigned, so the picture is upside down. An `XRGB8888` pixel's top byte
is 0, so the picture is invisible in a `RawImage` or any material that blends. A copy fixes both, so
any material shows the texture. It also leaves the texture's memory alone while a thread draws.

| Size | Finishing pass, any thread | `Apply()`, main thread |
|---|---|---|
| 320x240 | 7-21 us | 51 us |
| 640x480 | 27-84 us | 115 us |
| 1920x1080 | 0.23-0.63 ms | 0.84 ms |

**Threads.** By default `SrScreen` draws in a late `LateUpdate`, on the main thread, and the frame
shows at once. `threaded` starts the draw there on a thread of the screen's own, and waits for it at
the start of the next frame, before any `FixedUpdate`. Scripts never run beside a draw, so a world
needs no locks. The cost is one frame of latency.

**Alternatives**

| | For | Against |
|---|---|---|
| **`Texture2D` and `Apply()`** (chosen) | No native graphics code. Every platform and pipeline. | `Apply()` is on the main thread. |
| `IssuePluginCustomTextureUpdateV2` | Uploads from the render thread. | Saves at most 51 us of the main thread at 320x240. I found no list of the graphics APIs it supports. Fits behind `SrTexture` later. |
| Writing the GPU's texture through D3D, Metal, Vulkan and GLES | No CPU copy in Unity. | Code for each API, for the same upload. |
| A component that draws Unity's own GameObjects with the library | Scenes need no export. | Needs meshes and materials converted at run time. It would sit on top of this design, so it can come later. |
| Unity as a fifth platform behind `app.h` | Runs the C apps unchanged. | Not a C# API. |

**What NSGIF does that this doesn't**

- `GCHandle.Alloc(this)` keeps each instance alive, so `~NSGIF()` never runs. Here nothing relies on
  a finaliser: objects are disposed, and those left over are reported.
- `OnDisable` frees the decoder without waiting for its thread. Here the thread is joined first.
- It sets `_MainTex` on `sharedMaterial`, which edits the asset in the editor, and isn't the name in
  every pipeline's shaders. Here it goes in a `MaterialPropertyBlock`, under the name of the
  shader's main texture, or in a `RawImage`.
- It loads from `StreamingAssets`, which needs a web request on Android. An imported asset doesn't,
  and works with Addressables.

## The binding

`tools/unity/make_bindings.py` (standard library only) runs `clang -Xclang -ast-dump=json` over the
four headers and writes the C# and a small C file. Its output is committed, and a check fails when
it is out of date. A declaration that it can't map is an error, so nothing is missed silently.

| In C | In C# |
|---|---|
| 153 functions | `Native.sr_fill_rect(...)`, public, with C's name and pointers. Then a method by rule: `backbuffer.FillRect(...)`. |
| `sr_3d_draw_mesh(..., .fog = &fog)` | Named optional arguments: `backbuffer.DrawMesh(..., fog: fog)`. |
| 64 structs, 7 enums, about 150 constants | The same layouts, renamed by rule: `sr_3d_camera_t` is `SrCamera`. The rule gives no clashes. |
| `sr_fixed_t` | `SrFixed`: implicit from `float` and `int`, explicit back. |
| `sr_pixel_t` | `SrPixel`: implicit from `Color32` and `Color`. |
| 29 inline functions, which a DLL can't export | The C file exports them, but for `sr_probe_ticks`. Fixed point and pixel packing are also written in C#, for speed. |
| Objects (backbuffer, z-buffer, world, pack, particles, triangle list) | Types with `Dispose()`. The allocator argument goes: it is always the plugin's. |
| A pointer that is kept, such as a mesh | `SrRef<T>`, a pointer that needs no `unsafe`. |
| Doxygen comments | XML documentation, for the IDE. |

- **Displays and banding are in `Native` only.** A banded display keeps pointers until it presents,
  which is longer than the methods' temporaries last, and a texture gains nothing from bands.
- **Text** goes over as Latin-1, encoded on the stack in one place, ready for UTF-8.
- **Nuklear is left out.** Our header has 10 functions, but using them needs `nuklear.h`'s 567, and
  Unity has UI of its own.
- **Structs may grow in a minor release**, so the binding only fits its own release's binary. Both
  sides hold a hash of the layouts, compared at load: the editor keeps an old binary loaded after an
  update until it restarts, which would otherwise corrupt memory.

**Calls are cheap**: 7-18 ns on the editor's Mono and 1-12 ns in an IL2CPP player, for calls that
draw up to 8x8 pixels. A thousand cost under 20 us, so there is no need to batch them into a buffer.

## Data

A pack is right for what is authored, and wrong as the general transport.

| Data | How it crosses |
|---|---|
| Meshes, prefabs, scenes and sprites made in Unity | A pack, exported in the editor as today. An importer makes `level.srpack` an `SrPack` asset, and shows `sr_assets_error_text()` if it is damaged. Loading copies the bytes once and converts the textures from 565; the rest is read in place. |
| Meshes, sprites and prefabs made at run time | The library's structs, filled in C#, their arrays in `NativeArray`s that the caller keeps. No copy. |
| A `Texture2D` at run time | `SrPixmap.From(texture)`: one conversion, keeping 8 bits a channel. |
| Arrays for one call, such as sprite instances | `ReadOnlySpan<T>`, pinned for the call. No copy. |
| World nodes | `world.Node(handle)` is the node itself, by reference. Nodes never move. |

Building a pack to send run-time data would cost more than it saves:

- `sr_assets_write()` takes the library's structs, so C# has to fill them in anyway. With the same
  layouts on both sides, they can be passed as they are.
- It adds an allocation, a copy and a check of everything, for each change.
- It stores textures as 565, which loses colour that this build could show.

`sr_assets_write()` is still bound, for tools that make packs for the boards.

**Axes.** Unity is left-handed and the library right-handed. `SrConvert` mirrors z as
`MeshExporter.cs` does, for positions, rotations and a `UnityEngine.Camera`.

## Safety in the editor

- **Asserts.** The library checks its preconditions with `assert`, which would abort the whole
  editor. The editor's binary is built with our own `assert.h`, and a generated guard round each
  function catches a failure (`setjmp`) and returns. The method then throws, with C's message and
  C#'s stack: `sr_fill_rect: assertion failed: backbuffer != NULL ... (sr_backbuffer.h:6404)`. It
  adds 1.4 ns a call. Memory that the failed call had allocated leaks. Players are built with
  `NDEBUG` and no guards.
- **Memory.** All of it comes from one allocator in the plugin, which lists its blocks. Before a
  domain reload, the plugin waits for its threads, reports what wasn't disposed and frees it.
- **Callbacks.** The allocator and the job runner are native, so no native thread ever calls C#,
  which can hang a domain reload. The runner is the desktops' thread pool, moved to a file they
  share. A second screen drawing at the same moment runs its jobs serially.

## Files and builds

```
unity_plugin/
  package.json, README.md
  Runtime/      SrTexture, SrScreen, SrPack, SrFixed, SrPixel, SrRef, SrConvert; Generated/
  Editor/       the .srpack importer
  Native/       sr_unity.c: the four implementations, the allocator, the finishing pass; Generated/
  Samples~/     a scene, a pack
tools/unity/    make_bindings.py, make_package.py
```

| Where it runs | The library is |
|---|---|
| The editor and players on macOS, Windows x64 and Linux x64 | A prebuilt binary, universal on the Mac |
| iOS, Android and Web players | `sr_unity.c`, compiled by Unity under IL2CPP and called through `__Internal` |

- **The prebuilt binaries** take the place of `nsgif-projects`' Xcode, Visual Studio and ndk-build
  projects. `tools/build/build.c` gains a `library` target with the same jobs: a universal library
  on the Mac, a DLL with a generated `.def` on Windows (clang-cl, as cl draws 3D 10-40% slower) and
  an `.so` on Linux. Android needs none, as IL2CPP compiles the source.
- **They aren't committed.** `make_package.py` stages the package with the headers copied in, and a
  release attaches it as a `.tgz` for Unity's package manager. The headers have to be copied because
  a package can't reach outside its folder.
- **Layouts are checked at compile time**, by `static_assert`s that the generator writes for each
  struct. So CI covers them with each compiler, without a C# runtime there.
- **Drawing is checked** by `unity_plugin/check.sh` on the Mac, as `unity_exporter/check.sh` is: a
  pack drawn through C# must match `make_pack.py --view`'s picture.
- **Unity 2022.3 or later.** It has the C# 9 this needs, and is what the exporter's project uses.

## Steps

1. The generator, `sr_unity.c` with guards, and `build.c`'s `library` target, on the Mac.
2. `SrTexture`, `SrScreen`, the methods, the pack importer and a sample, in the Mac's editor.
3. Windows and Linux binaries, then iOS, Android and Web. CI and the package.
4. `threaded`.

Later, each on its own:

- A second binary in `SR_PIXEL_RGB565`, to preview a board's picture in the editor. The finishing
  pass widens it to `BGRA32`, so the texture and materials stay the same.
- The exporter moves into the package, which ends the syncing of its copies. It could then write
  packs with `sr_assets_write()`, in place of its own copy of the format.
- Unity `Mesh`es converted at run time, from the exporter's code.

## To decide

1. **What is it mainly for?** Drawing in Unity games needs only `XRGB8888`, as proposed. If it is
   mainly for previewing the boards, the 565 binary moves into step 2.
2. **Two layers or one?** I propose both, as the generator makes them from the same tree. `Native`
   alone is less to document, but callers need `unsafe` for everything.
3. **Is leaving Nuklear out right?** The same generator could bind it later, as a package of its
   own.
4. **Where does it live?** I propose this repository, as the binding must match the headers'
   release.

## What was tried

On an M3 Pro with Unity 2022.3.62f3, using a throwaway generator of about 100 lines and a scratch
project:

- It bound all 153 functions, 64 structs and 7 enums. All 463 sizes and offsets matched C's, in the
  editor and in a Mac IL2CPP player that compiled the library from source.
- Structs passed and returned by value worked, as did C# callbacks for the allocator and the job
  runner, and a 3D sprite drew the same number of pixels: on the editor's Mono, run from the command
  line, and in the IL2CPP player.
- Read back from the GPU, the texture was upright, opaque and in the right colours.
- `RGB565` textures have no sRGB form in Unity, so their colours would be wrong in a project in
  linear colour space. That is why the texture is always `BGRA32`.
- With guards, a failed assert came back as an error and the next call drew, on the same Mono. The
  exception thrown from it isn't written yet.

Not tried: Windows, Linux, Android, iOS and Web; a domain reload; `threaded`; an assert that fails
in a job on the pool's threads; the rules that make the methods, beyond their names. Times are the
best of several runs.
