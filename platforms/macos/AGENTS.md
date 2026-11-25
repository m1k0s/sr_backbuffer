# platforms/macos

`src/main_macos.m` (AppKit alone) describes itself at its top: the loop, the `IOSurface`s the
frame goes through, resizing, input. The Xcode project (`backbuffer.xcodeproj`) is kept for its
team and signing; the build scripts call `xcodebuild`.

- The target takes synchronised folders (`project.pbxproj`, repo-relative from the main group):
  everything in them is built or copied into the app unless excepted, so a file in them that
  isn't code (notes, `.xbm`, `.dox`, generated `docs/`) goes in that folder's exceptions.
- The pixel format is the target's `SR_PIXEL` setting, which `build.sh` empties when its flags
  name another.
- Launch the app with `open` (`run.sh` does): a process started from a shell isn't brought
  to the front.
- Capture the app's window alone with `screencapture -l <window id>` (the id from
  `CGWindowListCopyWindowInfo`), not the whole screen, which shows whatever else is open.
