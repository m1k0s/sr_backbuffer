# platforms/macos

`src/main_macos.m` (AppKit alone) describes itself at its top: the loop, the `IOSurface`s the
frame goes through, resizing, input. The Xcode project (`backbuffer.xcodeproj`) is kept for its
team and signing; the build scripts call `xcodebuild`.

- Every source file, shared ones included, must be in the Xcode target (`project.pbxproj`, paths
  repo-relative from the main group), or the Mac build won't see it.
- Launch the app with `open` (`run_debug.sh` does): a process started from a shell isn't brought
  to the front.
- Capture the app's window alone with `screencapture -l <window id>` (the id from
  `CGWindowListCopyWindowInfo`), not the whole screen, which shows whatever else is open.
