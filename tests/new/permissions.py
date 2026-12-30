"""Run on the checked and preview builds of fold. Compare access rules, never change them."""
import ctypes as c
from pathlib import Path
import secrets
import shutil
import sys
from unittest.mock import patch

project = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(project))
import windows

def access(path):
    # DACL_SECURITY_INFORMATION asks Windows only for the access rules.
    read = c.WinDLL("advapi32", use_last_error=True).GetFileSecurityW
    needed = c.c_ulong()
    read(str(path), 4, None, 0, c.byref(needed))
    data = c.create_string_buffer(needed.value)
    if not read(str(path), 4, data, len(data), c.byref(needed)):
        raise c.WinError(c.get_last_error())
    return data.raw[:needed.value]

def check(bundle):
    beside = bundle.parent / secrets.token_hex(6)
    beside.mkdir()
    engine = Path("Contents/Resources/engine.dll")
    (beside / engine).parent.mkdir(parents=True)
    (beside / engine).touch()
    same = [access(bundle / part) == access(beside / part) for part in (Path("."), engine)]
    print(bundle.relative_to(project), "inherited permissions on folder and engine:", *same)
    return all(same)

out = project / "build"
checked = out / "fold.vst3"
preview = out / "preview/fold.vst3"
def scan():
    # Bundles, and the module inside each: a DAW may look for either.
    found = set(out.rglob("*.vst3"))
    module = Path("Contents/x86_64-win") / checked.name
    if found != {checked, checked / module, preview, preview / module}:
        sys.exit(f"Expected one checked plug-in and one preview. Found: {sorted(str(p.relative_to(out)) for p in found)}")

scan()
copy = project / ("locked-" + secrets.token_hex(3)) / checked.name
copy.parent.mkdir()
# Make the first rename report a sharing violation. The second must be real.
move = windows.move
def locked(source, target):
    if source == checked:
        raise c.WinError(32)
    return move(source, target)

with patch.object(windows, "move", locked):
    windows.place(checked, copy)
# A build that stops early, and one whose plug-in was held once, leave nothing to scan.
windows.WORK.clear()
early = windows.staging(out) / checked.name
shutil.copytree(checked, early)
tries = []
def once(source, target):
    tries.append(source)
    if len(tries) == 1:
        raise c.WinError(32)
    return move(source, target)

held = windows.staging(out) / checked.name
shutil.copytree(checked, held)
placed = copy.parent / "again" / checked.name
placed.parent.mkdir()
with patch.object(windows, "move", once):
    windows.place(held, placed)
if not held.is_dir() or not placed.is_dir():
    sys.exit("The held plug-in was not copied into place.")
windows.put_away()
scan()
if not all([check(checked), check(preview), check(copy)]):
    sys.exit("A plug-in lost the access rules of its build folder.")
