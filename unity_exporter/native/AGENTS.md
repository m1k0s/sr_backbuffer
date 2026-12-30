# unity_exporter/native

The libraries that the Unity package loads: the live view's (`sr_view.c`, notes in `../AGENTS.md`)
and the C# bindings' four (`sr_unity.c`): with asserts and without, in XRGB8888 and, for a project that
defines `SR_PIXEL_RGB565`, in RGB565. The bindings' C# is in `../package/Runtime/`, namespace `SR`.
`build.sh` (`build.bat` on Windows) builds them into `../package/`, where git ignores them, and
`package.sh` packs it with them into a `.tgz`. `../check.sh` checks them, the bindings with
`../BindingsCheck.cs`, and `../check_player.sh` runs that in Unity's editor and in players: run it, and
again with `--rgb565`, after a change to how they load or are built.

- All four take `--remote`, for Linux and Windows too (`remote.sh`): CI builds those libraries but runs
  none. `check_player.sh` runs debian's Unity and the VM's, of the same version as the Mac's, in projects
  of its own under `~/unity/` and `C:\unity\`: any other Unity project there is the user's.
- A release's `.tgz` is made by hand, from a checkout of its tag: `package.sh --remote --sign ORGANISATION`,
  with the ID of the user's Unity organisation, which stays out of the repository. Check that very file
  (`check_player.sh --package FILE`) with `--remote` in each version of Unity, with `--rgb565` and with
  `--ios --android --web`. The user attaches it to the release on GitHub. `package.json`'s version is
  `SR_BACKBUFFER_VERSION`, which `make_bindings.py` writes there.
- On iOS, Android and the Web, IL2CPP compiles the bindings' library into the player:
  `sr_unity_source.c` and all that it includes, which `build.sh` joins into one file in
  `../package/Runtime/Source/`. It is one source, so names in our files that are `static` mustn't clash, and
  a new file of the library's goes in `sr_unity_source.c` too. Never put `assert.h` in the package: IL2CPP's
  own C++ would find it. `check_player.sh --ios --android --web` checks those players.
- `plugins/` has the libraries' `.meta` files, which `build.sh` copies beside them: committed in
  `../package/`, Unity would delete them from a checkout that hasn't built the libraries. Which of
  the bindings' four a player gets is up to `PlayerLibraries.cs`: Unity ignores a native plugin's
  define constraints.
- `make_bindings.py` makes `../package/Runtime/Generated/` and `generated/` from the
  library's headers: run it after changing one, comments included, as they are the C#'s docs. A new
  public declaration that its tables don't cover stops it and so `tools/precommit.sh`: say in a
  table what becomes of it in C#. It reads them in both pixel formats: a function that only one declares
  stops it too.
- It goes by the headers' docs: `@param[out]`, `@param[in,out]`, "NULL" where a pointer may be and
  "To read:" or "Internal:" at the start of an object's field's. A wrong method is often a parameter
  documented wrongly.
- `SR.Display` is a whole-frame display on the threads of `platforms/desktop/thread_pool.c`, so
  its 3D is drawn after the call returns. What C# passes by value is copied (`sr_unity_3d.c`, which
  has sr_3d's implementation to reach its queue), and what frees or reads something draws the queue
  first (`sr_unity_draw_queued`): a new pointer that a draw call keeps needs one or the other.
- The threads never call C#, and stop before the library is closed (`sr_unity_free_all`), as
  `dlclose()` would leave them in code that is gone.
- The editor loads a copy of the library on Windows (`LibraryFile.cs`), which locks a loaded file: a
  build couldn't replace it.
- A function that C# finds by name is marked `SR_UNITY_EXPORT` (`system.h`). GCC warns
  (`-Wclobbered`) of a local or parameter that changes in a function that calls `SR_UNITY_SET_JUMP()`.
- No `__thread` variables: macOS never unloads a library that has any, though `dlclose()` returns 0.
  Unity would go on with the old one after a build.
- A failed assert jumps back to the function that Unity called (`assert.h`): an exception in C#. The
  script reload that loads a rebuilt library frees all that C# made with the last.
- In `SR`, names such as `Mesh`, `Vector3` and `Transform` are the library's, so write
  `UnityEngine.Mesh` there. In `SR.Editor` they are Unity's, as each script's `using`s are inside the
  namespace, where C# looks before `SR`: above it, hundreds of errors.
- `new SR.World()` is C#'s empty struct, not a constructor whose parameters are all optional: leave
  one required.
- Outside Unity, `BindingsCheck.cs` can call only what is C# in Unity's assemblies:
  `Matrix4x4.TRS()`, `Texture2D` and `Debug` are C++. It runs on the editor's own Mono, as others may
  be of another processor.
