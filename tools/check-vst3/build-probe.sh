#!/bin/sh
set -eu
# Keep the caller out of the plug-in's own workspace and lockfile.
stage=$1
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
. ./tools.sh
mkdir "$stage/src"
cp -R pkg/vst3/host tools/check-vst3/probe "$stage/src/"
cp package.lock "$stage/src/"
cd "$stage/src"
echo 'Workspace { members: ["host", "probe"], toolchain: "0.0.30" }' > workspace.blood
blood build acceptance.main --offline --release --frozen --db "$stage/db" -o "$stage/probe"
