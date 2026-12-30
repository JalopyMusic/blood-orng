"""Exercise the Glint, Duet and Plane editors in a hidden host, without a DAW."""
import ctypes as c
from ctypes import wintypes
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import struct
import sys
from uuid import UUID

c.windll.kernel32.SetErrorMode(0x8007)
if not __debug__:
    sys.exit("Run with assertions enabled.")
P, I, F, D = c.c_void_p, c.c_int32, c.c_float, c.c_double
U, G, K = c.windll.user32, c.windll.gdi32, c.windll.kernel32
for fn in (U.CreateWindowExW, U.GetWindow, G.CreateCompatibleDC, G.CreateDIBSection, G.SelectObject):
    fn.restype = P
Rect = I * 4


def call(obj, slot, result=I, args=(), *values):
    table = c.cast(obj, c.POINTER(c.POINTER(P)))[0]
    return c.WINFUNCTYPE(result, P, *args)(table[slot])(obj, *values)


class Interface:
    def __init__(self, *methods):
        query = lambda obj, iid, out: -2147467262
        self.refs = 1
        self.functions = [c.WINFUNCTYPE(I, P, *args)(fn) for args, fn in (
            ((P, P), query), ((), lambda obj: self.ref(1)), ((), lambda obj: self.ref(-1)), *methods)]
        self.table = (P * len(self.functions))(*(c.cast(f, P) for f in self.functions))
        self.obj = c.pointer(c.cast(self.table, P))

    def ref(self, n):
        self.refs += n
        return self.refs


def compare(child, width, height, paint, *values):
    rect = Rect()
    assert U.GetClientRect(child, c.byref(rect)) and list(rect) == [0, 0, width, height]
    dc = P(G.CreateCompatibleDC(None))
    info = struct.pack("<IiiHH24x", 40, width, -height, 1, 32)
    bits = P()
    dib = P(G.CreateDIBSection(dc, info, 0, c.byref(bits), None, 0))
    assert dib and bits
    old = P(G.SelectObject(dc, dib))
    U.SendMessageW(child, 0x318, dc, 4)  # WM_PRINTCLIENT
    G.GdiFlush()
    direct = (c.c_uint32 * (width * height))()
    assert paint(direct, len(direct), width, height, *values)
    assert c.string_at(bits, c.sizeof(direct)) == bytes(direct), "child pixels differ from Blood"
    G.SelectObject(dc, old)
    G.DeleteObject(dib)
    G.DeleteDC(dc)


def load(bundle):
    root = bundle / "Contents"
    plugin = c.WinDLL(str(root / "x86_64-win" / bundle.name))
    plugin.InitDll.restype = plugin.ExitDll.restype = c.c_bool
    assert plugin.InitDll()
    plugin.GetPluginFactory.restype = P
    factory = plugin.GetPluginFactory()
    info, ctrl = c.create_string_buffer(116), P()
    ids = {
        "duet": ("ecb586533c71599982755440704f7a0e", "34f3c33ed30768f6d754e7c63152d6f3"),
        "glint": ("656f72e29e444c068dae7d3cb55a1edb", "7e3cfa5728354d96bec1dab618728aad"),
        "plane": ("710e5b9c42d84f1a936b2ec45807af31", "b42986e01d7345fc8a50d73b6e9214c8"),
    }[bundle.stem]
    for index, class_id in enumerate(ids):
        assert call(factory, 5, I, (I, P), index, info) == 0
        assert info.raw[:16] == UUID(class_id).bytes_le, info.raw[:16].hex()
    iid = UUID("dcd7bbe3-7742-448d-a874-aacc979c759e").bytes_le
    assert call(factory, 6, I, (P, P, P), info, iid, c.byref(ctrl)) == 0
    return plugin, factory, ctrl


def threads(bundle):
    """Load on one thread, open on another, let go on a third, close the file, then read the messages."""
    def away(*values):
        with ThreadPoolExecutor(1) as pool:
            return pool.submit(call, *values).result()
    plugin, factory, ctrl = load(bundle)
    assert away(ctrl, 3, I, (P,), None) == 0
    handler = Interface(*[((I,), lambda p, k: 0), ((I, D), lambda p, k, v: 0), ((I,), lambda p, k: 0)])
    assert call(ctrl, 16, I, (P,), handler.obj) == 0, "no handler after loading on another thread"
    view = call(ctrl, 17, P, (P,), b"editor")
    assert view, "no editor after loading on another thread"
    parent = P(U.CreateWindowExW(0, "STATIC", None, 0, 0, 0, 800, 800, None, None, None, None))
    assert call(view, 4, I, (P, P), parent, b"HWND") == 0 and call(view, 5) == 0
    away(view, 2)
    away(ctrl, 2)  # What they still hold goes with the late message.
    call(factory, 2)
    assert U.DestroyWindow(parent) and plugin.ExitDll() and K.FreeLibrary(P(plugin._handle))
    message = wintypes.MSG()
    while U.PeekMessageW(c.byref(message), None, 0, 0, 1):
        U.DispatchMessageW(c.byref(message))
    assert handler.refs == 1, "the host's handler is still held"
    print("other threads: editor opens, late message is safe", flush=True)


def plane(source, view, ctrl, child, edits, zoom):
    """Compare the plug-in's drawing to the child after resizing and moving two controls."""
    assert call(view, 13) == 0
    size = Rect(0, 0, 1, 1)
    assert call(view, 14, I, (P,), c.byref(size)) == 0
    assert list(size) == [0, 0, 320 * zoom, 240 * zoom], list(size)
    w, h = int(640 * zoom), int(420 * zoom)
    for k in (100, 101):
        assert call(ctrl, 15, I, (I, D), k, 0.5) == 0
    source.orng_window_open.restype = P
    look = P(source.orng_window_open(None))
    assert look

    def paint(rgb, n, width, height, x, y):
        values = (D * 3)(x, y, 0)
        return source.orng_window_paint(look, rgb, c.c_size_t(n), width, height, 0, 0, width, height, D(zoom),
                                        c.c_uint64(0), values, c.c_size_t(len(values)), None, c.c_size_t(0))

    def mouse(message, x, y):
        U.SendMessageW(child, message, int(message != 0x202), int(x) | (int(y) << 16))

    compare(child, w, h, paint, 0.5, 0.5)
    edits.clear()
    # Both destinations are whole pixels at all three scales.
    mouse(0x201, w / 2, h / 2)
    mouse(0x200, 3 * w / 4, h / 5)
    mouse(0x202, 3 * w / 4, h / 5)
    for k, value in ((100, 0.75), (101, 0.8)):
        assert [e for e in edits if e[1] == k] == [("begin", k), ("perform", k, value), ("end", k)], edits
    compare(child, w, h, paint, 0.75, 0.8)

    edits.clear()
    mouse(0x201, 3 * w / 4, h / 5)
    mouse(0x200, w / 2, h / 2)
    U.SendMessageW(child, 0x100, 27, 0)  # Escape rolls both edits back.
    mouse(0x202, w / 2, h / 2)
    for k, value in ((100, 0.75), (101, 0.8)):
        assert [e for e in edits if e[1] == k] == [
            ("begin", k), ("perform", k, 0.5), ("perform", k, value), ("end", k)], edits
        assert call(ctrl, 14, D, (I,), k) == value

    # An odd pixel count at 150% or 200% needs fractional points.
    for x, y in ((w + 1, h + 3), (w, h)):
        size = Rect(0, 0, x, y)
        assert call(view, 10, I, (P,), c.byref(size)) == 0
        compare(child, x, y, paint, 0.75, 0.8)
    source.orng_window_close(look)
    print("plane", w, h, "pixels, two controls, Escape and resizing match", flush=True)


def check(bundle):
    plugin, factory, ctrl = load(bundle)
    name = bundle.stem
    scale = P()
    duet = name == "duet"
    folder = bundle.parent.parent if name == "glint" else bundle.parent
    source = c.WinDLL(str(folder / (name + "-paint.dll")))
    if name != "plane":
        paint = source.orng_paint_many if duet else source.orng_paint
        paint.argtypes = [P, c.c_size_t, I, I] + ([P, c.c_size_t, I] if duet else [D])
    assert call(ctrl, 3, I, (P,), None) == 0
    edits = []

    def event(*values):
        edits.append(values)
        return 0

    handler = Interface(((I,), lambda p, k: event("begin", k)),
                        ((I, D), lambda p, k, v: event("perform", k, v)),
                        ((I,), lambda p, k: event("end", k)))
    assert call(ctrl, 16, I, (P,), handler.obj) == 0
    view = call(ctrl, 17, P, (P,), b"editor")
    assert view and call(view, 3, I, (P,), b"HWND") == 0
    iid = UUID("65ed9690-8ac4-4525-8aad-ef7a72ea703f").bytes_le
    assert call(view, 0, I, (P, P), iid, c.byref(scale)) == 0
    identity = P()
    assert call(scale, 0, I, (P, P), UUID("00000000-0000-0000-c000-000000000046").bytes_le, c.byref(identity)) == 0
    assert identity.value == view
    call(identity, 2)
    for bad in (0, -1, float("nan"), float("inf"), 99):
        assert call(scale, 3, I, (F,), bad) != 0
    refuse = True
    frame = Interface(((P, P), lambda p, v, r: 1 if refuse else call(v, 10, I, (P,), r)))
    assert call(view, 12, I, (P,), frame.obj) == 0
    parent = P(U.CreateWindowExW(0, "STATIC", None, 0, 0, 0, 800, 800, None, None, None, None))
    assert parent and call(view, 4, I, (P, P), parent, b"HWND") == 0
    child = P(U.GetWindow(parent, 5))  # GW_CHILD
    assert child
    assert call(scale, 3, I, (F,), 2) != 0
    refuse = False
    for zoom in (1, 1.5, 2):
        assert call(scale, 3, I, (F,), zoom) == 0
        if name == "plane":
            plane(source, view, ctrl, child, edits, zoom)
            continue
        w, h = [int(z * zoom) for z in ((440, 268) if duet else (320, 344))]
        rect = Rect()
        assert call(view, 9, I, (P,), c.byref(rect)) == 0 and list(rect) == [0, 0, w, h]

        def turn(x, y, index, expected):
            edits.clear()
            for msg, at in ((0x201, y), (0x200, y - 50), (0x202, y - 50)):
                U.SendMessageW(child, msg, int(msg != 0x202), int(x * zoom) | (int(at * zoom) << 16))
            assert edits == [("begin", index), ("perform", index, expected), ("end", index)], edits

        assert call(ctrl, 15, I, (I, D), 100, 0.5) == 0
        if duet:
            assert call(ctrl, 15, I, (I, D), 101, 0.5) == 0
            assert call(ctrl, 15, I, (I, D), 102, 0.0) == 0
            values = (D * 4)(0.5, 0.5, 0.0, 0.0)
            for index, (x, y) in enumerate(((124, 112), (316, 112), (220, 203))):
                values[index] = 1 if index == 2 else 0.75
                turn(x, y, 100 + index, values[index])
                compare(child, w, h, paint, values, len(values), index)
        else:
            compare(child, w, h, paint, 0.5)
            turn(160, 152, 100, 0.75)
            compare(child, w, h, paint, 0.75)
        print(name, w, h, "pixels and gestures match", flush=True)
    assert call(view, 5) == 0 and not U.GetWindow(parent, 5)
    assert call(view, 12, I, (P,), None) == 0
    call(scale, 2)
    assert call(view, 2) == 0
    # The final release can happen on a worker. The child must go away
    # on its own thread, on the next turn of that thread's message loop.
    view = call(ctrl, 17, P, (P,), b"editor")
    assert view and call(view, 4, I, (P, P), parent, b"HWND") == 0
    with ThreadPoolExecutor(max_workers=1) as worker:
        assert worker.submit(call, ctrl, 4).result() != 0
        assert worker.submit(call, view, 2).result() == 0
    assert U.GetWindow(parent, 5)
    msg = wintypes.MSG()
    for _ in range(32):
        if not U.PeekMessageW(c.byref(msg), None, 0x8000, 0x8000, 1):
            break
        U.DispatchMessageW(c.byref(msg))
    assert not U.GetWindow(parent, 5)
    assert call(ctrl, 4) == 0 and call(ctrl, 2) == 0
    print(name, "scale rejection, identity, worker release and teardown passed")
    assert handler.refs == frame.refs == 1
    call(factory, 2)
    assert U.DestroyWindow(parent) and plugin.ExitDll()


if __name__ == "__main__":
    bundle = Path(sys.argv[1]).resolve(strict=True)
    threads(bundle)
    check(bundle)
