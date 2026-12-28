#!/usr/bin/env python3
"""Takes a picture of one frame of a trace in Perfetto, as docs/profiling.md shows.

Usage: tools/docs/perfetto_picture.py TRACE
       tools/docs/perfetto_picture.py TRACE OUT --frame N [--height PIXELS]

TRACE is a recording of a board (tools/board.py ENV --trace FILE) or of a desktop app (--trace).
Without OUT, lists the trace's frames: when each begins, how long it took, and the blocks allocated
and freed in it, to choose one from. With OUT, writes a picture of frame N to it: a .png, or a .webp
without loss (which needs cwebp). To make docs/profiling_perfetto.webp again, with a frame in which
sort_triangles allocates, as the guide's text describes:

    tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace ruin_dash.json \\
        --trace-after 10 --flags "-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1"
    tools/docs/perfetto_picture.py ruin_dash.json docs/profiling_perfetto.webp --frame 6

It opens https://ui.perfetto.dev in a headless Chrome with a profile of its own, so it needs the
network; the trace stays in that browser. Set CHROME to a browser that isn't found. The view is set
through Perfetto's own objects (window.app), which can change with any of its releases: look at the
picture before committing it. macOS and Linux. Standard library only.
"""

import argparse
import base64
import json
import os
import select
import shutil
import subprocess
import sys
import tempfile
import time

PERFETTO = "https://ui.perfetto.dev/#!/"
BROWSERS = ["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "google-chrome", "google-chrome-stable",
            "chromium", "chromium-browser"]
WIDTH = 1280            # The page's, in CSS pixels: the picture has twice as many.
PAGE_HEIGHT = 900       # Taller than the picture, which leaves out Perfetto's panel at the bottom.
MARGIN = 0.01           # Of the frame's time, shown on each side of it.
TIMEOUT_SECONDS = 60
# Perfetto gives no sign that it has drawn the tracks.
SETTLE_SECONDS = 3

# Shows only the timeline, from START for DURATION, both in nanoseconds.
SET_VIEW = """(() => {
    const trace = window.app.trace, timeline = trace.timeline, view = timeline.visibleWindow;
    if (trace.sidebar.visible) { trace.sidebar.toggleVisibility(); }
    for (const button of document.querySelectorAll("button"))
    {
        // The notice about cookies.
        if (button.textContent.trim() === "OK") { button.click(); }
    }
    timeline.timestampFormat = "milliseconds";
    const start = new view.start.constructor(trace.traceInfo.start + BigInt(START), 0);
    timeline.setVisibleWindow(new view.constructor(start, DURATION));
    trace.raf.scheduleFullRedraw();
})()"""


def read_frames(path):
    """Returns the trace's frames in order: (begin, end, blocks), times in us from its first event."""
    with open(path) as file:
        events = [event for event in json.load(file)["traceEvents"] if event["ph"] != "M"]
    if not events:
        sys.exit(f"perfetto_picture.py: {path} has no events")
    first = min(event["ts"] for event in events)
    frames, blocks, open_runs = [], [], {}
    for event in events:
        runs = open_runs.setdefault(event["tid"], [])
        if event["ph"] == "B":
            runs.append((event["name"], event["ts"]))
        elif event["ph"] == "E":
            name, begin = runs.pop()
            if name == "frame":
                frames.append((begin - first, event["ts"] - first, []))
        elif event["ph"] == "i":
            where = f" in {runs[-1][0]}" if runs else ""
            blocks.append((event["ts"] - first, f"{event['name']} {event['args']['bytes']}{where}"))
    for time_us, text in blocks:
        for begin, end, inside in frames:
            if begin <= time_us <= end:
                inside.append(text)
    return frames


class Page:
    """A page of a headless Chrome, driven through its DevTools protocol on a pair of pipes."""

    def __init__(self, browser, profile):
        # Chrome reads commands from descriptor 3 and writes replies to 4, each ending in a NUL.
        chrome_in, self.commands = os.pipe()
        self.replies, chrome_out = os.pipe()
        arguments = [browser, "--headless=new", "--remote-debugging-pipe", f"--user-data-dir={profile}",
                     "--no-first-run", "--disable-extensions"]
        self.process = subprocess.Popen(
            ["/bin/sh", "-c", f'exec "$@" 3<&{chrome_in} 4>&{chrome_out}', "sh"] + arguments,
            pass_fds=(chrome_in, chrome_out), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(chrome_in)
        os.close(chrome_out)
        self.buffer, self.last_id, self.session = b"", 0, None
        target = self.send("Target.createTarget", url="about:blank")["targetId"]
        self.session = self.send("Target.attachToTarget", targetId=target, flatten=True)["sessionId"]

    def send(self, method, **params):
        """Runs a command and returns its result. Events that come before it are dropped."""
        self.last_id += 1
        message = {"id": self.last_id, "method": method, "params": params}
        if self.session is not None:
            message["sessionId"] = self.session
        try:
            os.write(self.commands, json.dumps(message).encode() + b"\0")
        except BrokenPipeError:
            sys.exit(f"perfetto_picture.py: Chrome ended before {method}")
        deadline = time.monotonic() + TIMEOUT_SECONDS
        while True:
            while b"\0" not in self.buffer:
                ready, _, _ = select.select([self.replies], [], [], max(0, deadline - time.monotonic()))
                data = os.read(self.replies, 1 << 16) if ready else b""
                if not data:
                    sys.exit(f"perfetto_picture.py: Chrome didn't answer {method}")
                self.buffer += data
            line, self.buffer = self.buffer.split(b"\0", 1)
            reply = json.loads(line)
            if reply.get("id") == self.last_id:
                if "error" in reply:
                    sys.exit(f"perfetto_picture.py: {method}: {reply['error']['message']}")
                return reply["result"]

    def run(self, script):
        """Returns the value of a JavaScript expression in the page."""
        reply = self.send("Runtime.evaluate", expression=script, returnByValue=True)
        if "exceptionDetails" in reply:
            error = reply["exceptionDetails"].get("exception", {}).get("description", "an error")
            sys.exit(f"perfetto_picture.py: Perfetto's page: {error}")
        return reply["result"].get("value")

    def wait_for(self, what, script):
        """Waits until a JavaScript expression is true."""
        deadline = time.monotonic() + TIMEOUT_SECONDS
        while not self.run(script):
            if time.monotonic() > deadline:
                sys.exit(f"perfetto_picture.py: {what} didn't come in {TIMEOUT_SECONDS} s")
            time.sleep(0.2)

    def close(self):
        self.process.terminate()
        self.process.wait()
        os.close(self.commands)
        os.close(self.replies)


def take_picture(browser, trace, begin_us, end_us, height):
    """Returns a PNG of the trace from begin_us to end_us in Perfetto."""
    profile = tempfile.mkdtemp(prefix="perfetto_picture_")
    page = None
    try:
        page = Page(browser, profile)
        page.send("Emulation.setDeviceMetricsOverride", width=WIDTH, height=max(height, PAGE_HEIGHT),
                  deviceScaleFactor=2, mobile=False)
        page.send("Page.navigate", url=PERFETTO)
        page.wait_for("Perfetto", "!!(window.app && document.querySelector('input[type=file]'))")
        time.sleep(SETTLE_SECONDS)
        root = page.send("DOM.getDocument")["root"]["nodeId"]
        field = page.send("DOM.querySelector", nodeId=root, selector="input[type=file]")["nodeId"]
        page.send("DOM.setFileInputFiles", nodeId=field, files=[os.path.abspath(trace)])
        page.wait_for("the trace", "!!window.app.trace && location.hash.includes('/viewer')")
        time.sleep(SETTLE_SECONDS)
        start, duration = round(begin_us * 1000), round((end_us - begin_us) * 1000)
        page.run(SET_VIEW.replace("START", str(start)).replace("DURATION", str(duration)))
        time.sleep(SETTLE_SECONDS)
        clip = {"x": 0, "y": 0, "width": WIDTH, "height": height, "scale": 1}
        return base64.b64decode(page.send("Page.captureScreenshot", format="png", clip=clip)["data"])
    finally:
        if page is not None:
            page.close()
        shutil.rmtree(profile, ignore_errors=True)


def main():
    sys.stdout.reconfigure(line_buffering=True)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("trace")
    parser.add_argument("out", nargs="?", help="the picture, a .png or a .webp; without it, the frames are listed")
    parser.add_argument("--frame", type=int, help="the frame to show, by its number in the list")
    parser.add_argument("--height", type=int, default=428, help="the picture's, half its pixels (428)")
    args = parser.parse_args()

    frames = read_frames(args.trace)
    if args.out is None:
        for number, (begin, end, blocks) in enumerate(frames):
            times = f"at {begin / 1000:8.1f} ms took {(end - begin) / 1000:6.1f} ms"
            print(f"frame {number:3} {times}  {', '.join(blocks)}".rstrip())
        return
    if args.frame is None or not 0 <= args.frame < len(frames):
        parser.error(f"OUT needs --frame, 0 to {len(frames) - 1}")
    webp = args.out.endswith(".webp")
    if not webp and not args.out.endswith(".png"):
        parser.error("OUT is a .png or a .webp")
    if webp and shutil.which("cwebp") is None:
        parser.error("a .webp needs cwebp")
    browser = os.environ.get("CHROME") or next(filter(None, map(shutil.which, BROWSERS)), None)
    if browser is None:
        parser.error("no Chrome found: set CHROME to its path")

    begin, end, _ = frames[args.frame]
    margin = (end - begin) * MARGIN
    picture = take_picture(browser, args.trace, max(0, begin - margin), end + margin, args.height)
    if webp:
        subprocess.run(["cwebp", "-quiet", "-lossless", "-m", "6", "-o", args.out, "--", "-"],
                       input=picture, check=True)
    else:
        with open(args.out, "wb") as file:
            file.write(picture)
    print(f"perfetto_picture.py: wrote {args.out}, frame {args.frame}, {(end - begin) / 1000:.1f} ms")


if __name__ == "__main__":
    main()
