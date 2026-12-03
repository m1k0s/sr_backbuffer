# mesh_3d_unity_exporter

`MeshExporter.cs` (File > Export > Export Mesh) and `TriangleStripper.cs` (no Unity
dependencies, so it can be compiled and tested outside Unity) aren't built here: both are hard
links into the Unity project that exports the meshes (`~/Personal-Unity/Crash/Assets/Editor/`),
so each pair of names is one file.

- Edit them in place. Git replaces a file it checks out, merges or resets rather than writing
  into it, as do editors that save through a new file, and either breaks the link so the copies
  drift apart. After such an operation check the link count (`stat -f %l`, 2 while linked) and
  relink with `ln -f`.
- A change to the mesh data's layout is made here too, and applied by script to every generated
  file in `apps/content/meshes/`; tell the user, who re-exports. Those files carry hand edits, so
  diff a re-export against the file it replaces.
