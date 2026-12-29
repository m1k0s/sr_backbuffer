#!/usr/bin/env python3
"""Checks the live view's library, which native/build.sh made, against make_pack.py --view:

  unity_exporter/native/check.py PACK VIEW [SECONDS]

Draws PACK's first scene through its own camera, SECONDS into its animations, as VIEW, the PNG that
make_pack.py --view PACK VIEW --time SECONDS made, does: every pixel must be the same. Then checks what the
library says of a pack that is damaged, and that a failed assert comes back as text."""
import ctypes, os, struct, sys, zlib

# Where make_pack.c draws the first scene on its sheet (MARGIN, and heading in its view()), and the
# steps that it plays it in.
LEFT, TOP, WIDTH, HEIGHT = 8, 8 + 2 * 21, 992, 661
STEP = 4096 // 32
# The bits of a colour that 565 holds: the live view fills the others in, make_pack.c leaves them 0.
RED_BLUE, GREEN = bytes(v & 0xf8 for v in range(256)), bytes(v & 0xfc for v in range(256))


class Camera(ctypes.Structure):
    _fields_ = [("rotation", ctypes.c_int32 * 9), ("position", ctypes.c_int32 * 3), ("fovy", ctypes.c_int32),
                ("height", ctypes.c_int32), ("near", ctypes.c_int32), ("far", ctypes.c_int32), ("fog", ctypes.c_int32)]


def read_png(path):
    """(width, RGB rows from the top) of a PNG that tools/check/compare.py wrote."""
    with open(path, "rb") as f:
        data = f.read()
    at, body = 8, b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        if kind == b"IHDR":
            width, height = struct.unpack(">II", data[at + 8:at + 16])
        elif kind == b"IDAT":
            body += data[at + 8:at + 8 + size]
        at += size + 12
    rows, stride = zlib.decompress(body), width * 3 + 1
    return width, [rows[y * stride + 1:(y + 1) * stride] for y in range(height)]


def library():
    """The library, with its functions' types."""
    name = "libsr_view.dylib" if sys.platform == "darwin" else "libsr_view.so"
    lib = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "package", "Native~", name))
    view, text = ctypes.c_void_p, ctypes.c_char_p
    for name, result, arguments in (("create", view, []), ("destroy", None, [view]), ("load", text, [view, ctypes.c_char_p, ctypes.c_uint32]),
                                    ("has_camera", ctypes.c_bool, [view]), ("restart", text, [view]), ("advance", text, [view, ctypes.c_int32]),
                                    ("draw", text, [view, ctypes.c_int32, ctypes.c_int32, ctypes.POINTER(Camera), ctypes.c_void_p])):
        function = getattr(lib, "sr_view_" + name)
        function.restype, function.argtypes = result, arguments
    return lib


def expect(what, value, wanted):
    if value != wanted:
        sys.exit(f"native/check.py: {what}: {value}, not {wanted}")


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        pack = f.read()
    seconds = int(round(float(sys.argv[3]) * 4096)) if len(sys.argv) == 4 else 0
    lib = library()
    view = lib.sr_view_create()
    pixels = (ctypes.c_uint8 * (WIDTH * HEIGHT * 4))()

    expect("drawing nothing", lib.sr_view_draw(view, WIDTH, HEIGHT, None, pixels), b"nothing is loaded")
    expect("the pack", lib.sr_view_load(view, pack, len(pack)), None)
    expect("its camera", lib.sr_view_has_camera(view), True)
    for at in range(0, seconds, STEP):
        expect("playing it", lib.sr_view_advance(view, min(STEP, seconds - at)), None)
    # A pack that is refused leaves the last one.
    refused = lib.sr_view_load(view, b"no pack here" * 4, 48)
    if not refused:
        sys.exit("native/check.py: a damaged pack was loaded")
    expect("drawing it", lib.sr_view_draw(view, WIDTH, HEIGHT, None, pixels), None)

    width, sheet = read_png(sys.argv[2])
    drawn = bytes(pixels)
    wrong = 0
    for y in range(HEIGHT):
        bottom_first = (HEIGHT - 1 - y) * WIDTH * 4
        row = drawn[bottom_first:bottom_first + WIDTH * 4]
        rgb = bytearray(WIDTH * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = row[2::4].translate(RED_BLUE), row[1::4].translate(GREEN), row[0::4].translate(RED_BLUE)
        expected = sheet[TOP + y][LEFT * 3:(LEFT + WIDTH) * 3]
        if rgb != expected:
            wrong += sum(rgb[x:x + 3] != expected[x:x + 3] for x in range(0, WIDTH * 3, 3))
        if row[3::4] != b"\xff" * WIDTH:
            sys.exit(f"native/check.py: row {y} isn't opaque")
    expect("pixels unlike make_pack.py --view's", wrong, 0)

    # A near plane that sr_3d.h asserts against, then a camera that it takes.
    camera = Camera((4096, 0, 0, 0, 4096, 0, 0, 0, 4096), (0, 0, 0), 60 * 4096, 0, 0, 100 * 4096)
    failed = lib.sr_view_draw(view, WIDTH, HEIGHT, ctypes.byref(camera), pixels)
    if not failed or b"assertion failed: near" not in failed:
        sys.exit(f"native/check.py: a near plane of 0 gave {failed}")
    camera.near = 4096
    expect("drawing after a failed assert", lib.sr_view_draw(view, WIDTH, HEIGHT, ctypes.byref(camera), pixels), None)
    camera.fovy, camera.height = 0, 4 * 4096
    expect("an orthographic camera", lib.sr_view_draw(view, 536, 240, ctypes.byref(camera), pixels), None)
    expect("the pack again", lib.sr_view_load(view, pack, len(pack)), None)
    expect("restarting", lib.sr_view_restart(view), None)
    expect("drawing it again", lib.sr_view_draw(view, WIDTH, HEIGHT, None, pixels), None)
    lib.sr_view_destroy(view)
    print(f"the live view draws the same {WIDTH} x {HEIGHT} pixels; refused: {refused.decode()}; caught: {failed.decode()}")


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    main()
