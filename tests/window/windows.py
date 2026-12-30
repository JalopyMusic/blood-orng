"""Exercise the Windows Glint editor in a hidden host, without a DAW."""
from concurrent.futures import ThreadPoolExecutor
import ctypes as c
from ctypes import wintypes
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


def compare(child, width, height, paint, value):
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
    assert paint(direct, len(direct), width, height, value)
    assert c.string_at(bits, c.sizeof(direct)) == bytes(direct), "child pixels differ from Blood"
    G.SelectObject(dc, old)
    G.DeleteObject(dib)
    G.DeleteDC(dc)


def load(bundle):
    plugin = c.WinDLL(str(bundle / "Contents/x86_64-win/glint.vst3"))
    plugin.InitDll.restype = plugin.ExitDll.restype = c.c_bool
    assert plugin.InitDll()
    plugin.GetPluginFactory.restype = P
    factory = plugin.GetPluginFactory()
    info, ctrl = c.create_string_buffer(116), P()
    assert call(factory, 5, I, (I, P), 1, info) == 0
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


def check(bundle):
    root = bundle / "Contents"
    plugin, factory, ctrl = load(bundle)
    paint = c.WinDLL(str(root / "Resources/engine.dll")).orng_paint
    paint.argtypes = [P, c.c_size_t, I, I, D]
    scale = P()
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
    frame = Interface(((P, P), lambda p, v, r: call(v, 10, I, (P,), r)))
    assert call(view, 12, I, (P,), frame.obj) == 0
    parent = P(U.CreateWindowExW(0, "STATIC", None, 0, 0, 0, 800, 800, None, None, None, None))
    assert parent and call(view, 4, I, (P, P), parent, b"HWND") == 0
    child = P(U.GetWindow(parent, 5))  # GW_CHILD
    assert child
    for zoom in (1, 1.5, 2):
        assert call(scale, 3, I, (F,), zoom) == 0
        w, h = int(320 * zoom), int(344 * zoom)
        rect = Rect()
        assert call(view, 9, I, (P,), c.byref(rect)) == 0 and list(rect) == [0, 0, w, h]
        assert call(ctrl, 15, I, (I, D), 100, 0.5) == 0
        compare(child, w, h, paint, 0.5)
        edits.clear()
        for msg, y in ((0x201, 152), (0x200, 102), (0x202, 102)):
            U.SendMessageW(child, msg, int(msg != 0x202), int(160 * zoom) | (int(y * zoom) << 16))
        assert edits == [("begin", 100), ("perform", 100, 0.75), ("end", 100)], edits
        compare(child, w, h, paint, 0.75)
        print(w, h, "pixels and drag match", flush=True)
    assert call(view, 5) == 0 and not U.GetWindow(parent, 5)
    assert call(view, 12, I, (P,), None) == 0
    call(scale, 2)
    assert call(view, 2) == 0
    assert call(ctrl, 4) == 0 and call(ctrl, 2) == 0
    assert handler.refs == frame.refs == 1
    call(factory, 2)
    assert U.DestroyWindow(parent) and plugin.ExitDll()


if __name__ == "__main__":
    glint = Path(sys.argv[1]).resolve(strict=True)
    threads(glint)
    check(glint)
