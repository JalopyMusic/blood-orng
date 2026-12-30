#!/usr/bin/env python3
"""python3 tests/doc/stands.py EDGE_FOLDER

Changes a COPY of pkg/vst3/edge for one test: the stop of the controller's
clock calls the plug-in once (a call the edge never makes, which the tape
recorder of tests/doc/tape passes on to the test) when the controller is
out of the clock's block and the stop has not read on. And the clock's
block is filled with ones before it is given back, so that reading it
afterwards shows.

tests/doc/doc.c with DOC_PAUSED=1 then ends a controller on another thread
and turns the loop while that thread stands there. On Windows the clock
ends itself meanwhile and lets go of the block: the stop needs a hold of
its own. On a Mac the system's timer holds the block until the stop ends
it, so there the step passes with and without that hold.
"""
import sys

PLACES = [
    ("fn clock_stop(u: u64) needs { std.Unsafe, orng.native.Native, orng.native.Mac, orng.native.Win } {\n",
     "fn clock_stop(u: u64) needs { std.Unsafe, orng.native.Native, orng.native.Plugin, orng.native.Mac, orng.native.Win } {\n"),
    ("    orng.native.Native.store_8(k + K_UNIT, 0, 5)\n    block_unlock(k)\n",
     "    orng.native.Native.store_8(k + K_UNIT, 0, 5)\n    block_unlock(k)\n    orng.native.Plugin.doc_drop(0)\n"),
    ("    if orng.native.Native.sub_4(k + K_HOLDERS, 1, 5) == 1 { orng.native.Native.free(k) }\n",
     "    if orng.native.Native.sub_4(k + K_HOLDERS, 1, 5) == 1 { let _ = orng.native.Native.fill(k, 255, K_BYTES); orng.native.Native.free(k) }\n"),
]

def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    path = sys.argv[1] + "/clock.blood"
    text = open(path, encoding="utf-8").read()
    for old, new in PLACES:
        if text.count(old) != 1:
            sys.exit("the place for the pause is not in " + path + " any more: " + old.strip()[:60])
        text = text.replace(old, new)
    open(path, "w", encoding="utf-8").write(text)

main()
