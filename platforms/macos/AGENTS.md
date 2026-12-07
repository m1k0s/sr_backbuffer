# platforms/macos

`src/main_macos.m` (AppKit alone) describes itself at its top: the loop, the `IOSurface`s the
frame goes through, resizing, input. The Xcode project (`backbuffer.xcodeproj`) is kept for its
team and signing; the build scripts call `xcodebuild`.

- A target per app (the test app's is `backbuffer`) takes synchronised folders
  (`project.pbxproj`, repo-relative from the main group): everything in them is built or copied
  into the app unless excepted, so a file in them that isn't code (notes, `.xbm`, `.dox`,
  generated `docs/`) goes in that folder's exceptions, which are per target. Settings are the
  project's; a target sets only its app's header path and bundle identifier. An app's group
  lists `resources` in `explicitFolders`, which copies that folder whole, subfolders kept, to
  `Contents/Resources/resources`.
- The pixel format is the target's `SR_PIXEL` setting, which `build.sh` empties when its flags
  name another.
- Launch the app with `open` (`run.sh` does): a process started from a shell isn't brought
  to the front.
- See a frame with `build/<configuration>/<app>.app/Contents/MacOS/<app> --snap FILE.png
  [--snap-frame N]` from a build with `-DREPORT_SNAPSHOT=1` (`platform_desktop.h`): no screen
  recording permission, and the app quits after; `--record FILE [--record-seconds N]` writes a
  video's frames. For the window itself, `screencapture -l <window id>` (the id from
  `CGWindowListCopyWindowInfo`), not the whole screen, which shows whatever else is open.
- An assert's or crash's backtrace, of the app or the check driver alike, is in the newest
  `~/Library/Logs/DiagnosticReports/<name>-*.ips`; `lldb` in batch mode may print none.
