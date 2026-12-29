# unity_exporter/native

The two libraries that the Unity package loads (`build.sh`): the live view's (`sr_view.c`, notes in
`../AGENTS.md`) and the C# bindings' (`sr_unity.c`), whose C# is in `../package/Runtime/`, namespace
`SR`. `../check.sh` checks both, the bindings with `../BindingsCheck.cs`.

- `make_bindings.py` makes `../package/Runtime/Generated/` and `generated/exports.c` from the
  library's headers: run it after changing one, comments included, as they are the C#'s docs. A new
  public declaration that its tables don't cover stops it and so `tools/precommit.sh`: say in a
  table what becomes of it in C#.
- It goes by the headers' docs: `@param[out]`, `@param[in,out]`, "NULL" where a pointer may be and
  "To read:" or "Internal:" at the start of an object's field's. A wrong method is often a parameter
  documented wrongly.
- No `__thread` variables: macOS never unloads a library that has any, though `dlclose()` returns 0.
  Unity would go on with the old one after a build.
- A failed assert jumps back to the function that Unity called (`assert.h`): an exception in C#. The
  script reload that loads a rebuilt library frees all that C# made with the last.
- In `SR`, names such as `Mesh`, `Vector3` and `Transform` are the library's, so write
  `UnityEngine.Mesh` there. That is why the exporter is in `SrBackbuffer.Editor`, not `SR.Editor`.
- `new SR.World()` is C#'s empty struct, not a constructor whose parameters are all optional: leave
  one required.
- Outside Unity, `BindingsCheck.cs` can call only what is C# in Unity's assemblies:
  `Matrix4x4.TRS()`, `Texture2D` and `Debug` are C++. It runs on the editor's own Mono, as others may
  be of another processor.
