#!/bin/sh
# Build the game loop and compare every note it sends with a second model written in Python.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
work=$(mktemp -d "$out/gameinput.XXXXXX")
blood build gameinput.main --offline --frozen --db "$work/db" -o "$work/game"
python3 -I examples/gameinput/check.py "$work/game"
