#!/bin/sh
# Called by the Mac bundler only when the maker requested a page.
set -eu
source_dir=$1
contents=$2
tag=$3
mode=$4
mkdir -p "$contents/Resources/web" "$contents/Frameworks"
for asset in index.html main.css main.js; do
    file="$source_dir/$asset"
    if ! test -f "$file" || test -L "$file"; then echo "Expected a regular $file" >&2; exit 2; fi
    cp "$file" "$contents/Resources/web/"
done
cp pkg/web/bridge.js "$contents/Resources/web/"
dest="$contents/Frameworks/owb.dylib"
set -- -arch "$(uname -m)"
if test "$mode" = universal; then set -- -arch arm64 -arch x86_64; fi
digest=$(cat pkg/web/mac.m "$contents/Resources/web/"* | shasum -a 256 | cut -c1-16)
"${BLOOD_CC:-clang}" -dynamiclib -fobjc-arc -O2 -Wall -Wextra -Werror -fvisibility=hidden "$@" -mmacosx-version-min=13.0 \
    -DPage=OwbPage_"${tag}_$digest" -install_name @loader_path/owb.dylib \
    pkg/web/mac.m -framework WebKit -framework AppKit -o "$dest"
codesign --force --sign - "$dest"
