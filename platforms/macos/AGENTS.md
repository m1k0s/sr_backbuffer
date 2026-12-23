# platforms/macos

`src/main_macos.m` (AppKit alone) describes itself at its top: the loop, the `IOSurface`s the
frame goes through, resizing, input. `build.sh` runs `tools/build/build.c`
(`tools/build/AGENTS.md`), which needs only the Command Line Tools: no Xcode project.

- The bundle is `build/<configuration>/<app>.app` (the test app's `backbuffer.app`), with the app's
  `resources/` in `Contents/Resources/resources`. The icon is `AppIcon.icns`, which
  `tools/icons/make_icons.py` writes from `Assets.xcassets`: rerun it when those PNGs change.
- Signing: `SR_SIGN` is the identity, "Apple Development" by default (the hardened runtime and
  `get-task-allow`, so a debugger attaches); `-` signs ad hoc where there is no certificate, as
  CI does. Debug with `lldb` or Instruments on the built app.
- Launch the app with `open` (`run.sh` does): a process started from a shell isn't brought
  to the front.
- See a frame with `build/<configuration>/<app>.app/Contents/MacOS/<app> --snap FILE.png
  [--snap-frame N]` from a build with `-DREPORT_SNAPSHOT=1` (`platform_desktop.h`): no screen
  recording permission, and the app quits after. Add `--snap-size WxH` when comparing frames: an
  app that follows the window otherwise takes its size from the display's scale; `--record FILE
  [--record-seconds N]` writes a video's frames, and `--script FILE` (`-` for stdin) gives the app
  clicks, drags and keys and snaps as often as asked. For the window itself, `screencapture -l <window id>` (the id from
  `CGWindowListCopyWindowInfo`), not the whole screen, which shows whatever else is open.
- An assert's or crash's backtrace, of the app or the check driver alike, is in the newest
  `~/Library/Logs/DiagnosticReports/<name>-*.ips`; `lldb` in batch mode may print none.
