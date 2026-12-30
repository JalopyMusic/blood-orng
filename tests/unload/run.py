"""Check the ORNG starter's lifetime on a host-owned thread, without a DAW."""

import ctypes as c
import os
import sys
from pathlib import Path

ptr = c.c_void_p
windows = sys.platform == "win32"
if windows:
    kernel = c.WinDLL("kernel32", use_last_error=True)
    kernel.SetErrorMode(0x8007)
    kernel.LoadLibraryExW.argtypes = [c.c_wchar_p, ptr, c.c_uint32]
    kernel.LoadLibraryExW.restype = ptr
    kernel.GetProcAddress.argtypes = [ptr, c.c_char_p]
    kernel.GetProcAddress.restype = ptr
    kernel.FreeLibrary.argtypes = [ptr]
    kernel.GetModuleHandleW.argtypes = [c.c_wchar_p]
    kernel.GetModuleHandleW.restype = ptr
    worker = c.WINFUNCTYPE(c.c_uint32, ptr)
    kernel.CreateThread.argtypes = [ptr, c.c_size_t, worker, ptr, c.c_uint32, ptr]
    kernel.CreateThread.restype = ptr
    kernel.WaitForSingleObject.argtypes = [ptr, c.c_uint32]
    kernel.CloseHandle.argtypes = [ptr]
else:
    lib = c.CDLL(None)
    worker = c.CFUNCTYPE(ptr, ptr)
    lib.pthread_create.argtypes = [c.POINTER(ptr), ptr, worker, ptr]
    lib.pthread_join.argtypes = [ptr, ptr]
    lib.dlopen.argtypes = [c.c_char_p, c.c_int]
    lib.dlopen.restype = ptr
    lib.dlsym.argtypes = [ptr, c.c_char_p]
    lib.dlsym.restype = ptr
    lib.dlclose.argtypes = [ptr]
    lib.dladdr.argtypes = [ptr, ptr]
mac = sys.platform == "darwin"


def method(obj, slot, *args):
    # Factory and Controller layout from pkg/vst3/edge/abi.h.
    table = c.cast(obj, c.POINTER(c.POINTER(ptr)))[0]
    return c.CFUNCTYPE(c.c_int32, ptr, *args)(table[slot])


def exercise(factory):
    # GetPluginFactory runs describe only once. Formatting reaches Blood on
    # every thread, even when the loader reuses an already initialized image.
    info = c.create_string_buffer(16 + 4 + 32 + 64)
    iid = bytes.fromhex("dcd7bbe37742448da874aacc979c759e")
    if windows:
        import uuid
        iid = uuid.UUID(bytes=iid).bytes_le
    obj = ptr()
    if method(factory, 4)(factory) != 2 or method(factory, 5, c.c_int, ptr)(factory, 1, info):
        raise ValueError("missing controller class")
    if method(factory, 6, ptr, ptr, ptr)(factory, info, iid, c.byref(obj)) or not obj:
        raise ValueError("could not create controller")
    try:
        if method(obj, 3, ptr)(obj, None):
            raise ValueError("initialize failed")
        try:
            text = (c.c_uint16 * 128)()
            if method(obj, 10, c.c_uint32, c.c_double, ptr)(obj, 100, 0.625, text) or not text[0]:
                raise ValueError("parameter formatting failed")
        finally:
            if method(obj, 4)(obj):
                raise ValueError("terminate failed")
    finally:
        method(obj, 2)(obj)


def scan_windows(bundle):
    contents = bundle / "Contents"
    handle = kernel.LoadLibraryExW(str(contents / "x86_64-win/dualgain.vst3"), None, 0x900)
    if not handle:
        raise c.WinError(c.get_last_error())
    try:
        def call(name, result):
            address = kernel.GetProcAddress(handle, name)
            if not address:
                raise ValueError(f"missing {name}")
            return c.WINFUNCTYPE(result)(address)()
        if not call(b"InitDll", c.c_bool):
            raise ValueError("InitDll failed")
        try:
            factory = call(b"GetPluginFactory", ptr)
            if not factory:
                raise ValueError("missing factory")
            try:
                exercise(factory)
            finally:
                method(factory, 2)(factory)
        finally:
            if not call(b"ExitDll", c.c_bool):
                raise ValueError("ExitDll failed")
    finally:
        if not kernel.FreeLibrary(handle):
            raise c.WinError(c.get_last_error())
    if not kernel.GetModuleHandleW(str(contents / "Resources/engine.dll")):
        os.write(2, b"engine unloaded before thread exit\n")
        os._exit(3)


def scan(path):
    handle = lib.dlopen(os.fsencode(path), os.RTLD_LOCAL | os.RTLD_NOW)
    if not handle:
        raise ValueError(f"cannot load {path}")
    try:
        entry = lib.dlsym(handle, b"bundleEntry" if mac else b"ModuleEntry")
        leave = lib.dlsym(handle, b"bundleExit" if mac else b"ModuleExit")
        address = lib.dlsym(handle, b"GetPluginFactory")
        # On macOS the factory is in a thin bundle that may unload. Blood's
        # thread destructor lives with orng_describe in the engine dylib.
        runtime = lib.dlsym(handle, b"orng_describe") if mac else address
        if not (entry and leave and address and runtime):
            raise ValueError("missing VST3 entry point")
        # ORNG ignores the entry argument. Only use this with the starter.
        if not c.CFUNCTYPE(c.c_bool, ptr)(entry)(None if mac else handle):
            raise ValueError("entry failed")
        try:
            factory = c.CFUNCTYPE(ptr)(address)()
            if not factory:
                raise ValueError("missing factory")
            try:
                exercise(factory)
            finally:
                method(factory, 2)(factory)
        finally:
            if not c.CFUNCTYPE(c.c_bool)(leave)():
                raise ValueError("module exit failed")
    finally:
        if lib.dlclose(handle):
            raise ValueError("dlclose failed")
    # With this Blood version the exit callback is still due. Detect a lost
    # image before returning from the worker would jump into unmapped code.
    if not lib.dladdr(runtime, (ptr * 4)()):
        os.write(2, b"image unloaded before thread exit\n")
        os._exit(3)


def run(bundle):
    if not windows:
        path = bundle / "Contents" / ("MacOS/dualgain" if mac else os.uname().machine + "-linux/dualgain.so")
    errors = []
    visits = 0

    @worker
    def visit(_):
        nonlocal visits
        try:
            if windows:
                scan_windows(bundle)
            else:
                scan(path)
            visits += 1
        except (OSError, ValueError, TypeError, c.ArgumentError) as exc:
            errors.append(exc)
        return 0 if windows else None

    # pthread_join waits for native thread destructors as well as Python.
    for _ in range(1000):
        thread = ptr()
        if windows:
            thread = kernel.CreateThread(None, 0, visit, None, 0, None)
            if not thread or kernel.WaitForSingleObject(thread, 30000) or not kernel.CloseHandle(thread):
                raise RuntimeError("Windows thread create or join failed")
        elif lib.pthread_create(c.byref(thread), None, visit, None) or lib.pthread_join(thread, None):
            raise RuntimeError("pthread create or join failed")
        if errors:
            raise errors[0]
    if visits != 1000:
        raise RuntimeError("missing worker callback")
    print("1000 scans, controller calls, closes and thread exits. Image stayed mapped.")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(strict=True))
