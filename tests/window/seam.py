"""python3 seam.py WORKSPACE   Give a copy of the kit five faults to choose from while it runs.

They sit where the edge meets the host: holding and letting go of host objects,
the question for the main thread, and the end of an edit. SEAM_FAULT picks one,
and each says so when it happens. A place that is no longer there stops this
script, and a fault that never happens stops run.sh.
"""
from pathlib import Path
import sys

root = Path(sys.argv[1])


def change(name, *pairs):
    path = root / name
    text = path.read_text()
    for old, new in pairs:
        if text.count(old) != 1:
            sys.exit(f"seam.py: expected one place in {name} with: {old}")
        text = text.replace(old, new)
    path.write_text(text)


change("pkg/native/package.blood", ('"calloc", ', '"calloc", "getenv", "setenv", "write", '))
change(
    "pkg/native/native.blood",
    ("pub extern service Native {\n", """pub extern service Native {
    fn getenv(name: std.ffi.CStr) -> u64 = "getenv"
    fn setenv(name: std.ffi.CStr, value: std.ffi.CStr, over: i32) -> i32 = "setenv"
    fn say(to: i32, text: std.ffi.CStr, n: u64) -> i64 = "write"
"""),
    ("pub fn hold(object: u64) needs { std.Unsafe, Native } {", """fn seam(fault: u8) -> bool needs { std.Unsafe, Native } {
    let s = Native.getenv(c"SEAM_FAULT")
    s != 0 && get<u8>(s) == fault
}
fn fired() -> bool needs { Native } { Native.say(2, c"seam fault fired\\n", 17) == 17 }
fn is_handler(object: u64) -> bool needs { std.Unsafe, Native } {
    let found = 0u64
    let id: [u8; 16] = b"\\x93\\xa0\\xbe\\xa3\\x0b\\xd0\\x45\\xdb\\x8e\\x89\\x0b\\x0c\\xc1\\xe4\\x6a\\xc6"
    if Native.query(method(object, 0), object, id, mut found) != 0 { return false }
    let _ = Native.hold(method(found, 2), found)
    true
}
/// e: no end after a refused perform.
pub fn skip_end(accepted: bool) -> bool needs { std.Unsafe, Native } { !accepted && seam(101) && fired() }
// r: handler never held. f: frame never held.
pub fn hold(object: u64) needs { std.Unsafe, Native } {
    if object != 0 && ((seam(114) && is_handler(object)) || (seam(102) && !is_handler(object))) { let _ = fired(); return }
"""),
    ("pub fn let_go(object: u64) needs { std.Unsafe, Native } {", """// l: the first handler is never let go.
pub fn let_go(object: u64) needs { std.Unsafe, Native } {
    if object != 0 && seam(108) && Native.getenv(c"SEAM_LEAKED") == 0 && is_handler(object) {
        let _ = Native.setenv(c"SEAM_LEAKED", c"1", 1)
        let _ = fired()
        return
    }
"""),
    # t: every thread passes for the main thread.
    ("pub fn on_main() -> bool needs { Native } {", """pub fn on_main() -> bool needs { std.Unsafe, Native } {
    if Native.is_main() == 0 && seam(116) { return fired() }
"""),
)
change(
    "pkg/vst3/edge/view.blood",
    ("let _ = orng.native.Native.edit(orng.native.method(h, END_EDIT), h, id)",
     "if !orng.native.skip_end(ok) { let _ = orng.native.Native.edit(orng.native.method(h, END_EDIT), h, id) }"),
)
