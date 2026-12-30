#!/bin/sh
# sh get.sh   Fetch what building needs into your own home folder. No password, nothing system-wide.
#   ~/blood-0.0.28              the Blood release, checked against its SHA-256
#   ~/.local/share/orng/clang   only on Debian or Ubuntu without clang and lld: the system's own packages, unpacked
# Downloads wait in ~/.orng-part until they are whole. A run that broke off is continued there by the next one.
# build.sh finds both by itself. To undo, delete those two folders and ~/.orng-part.
set -eu
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) part=macos-arm64; sum=67037f4b13d6e8eacfd9f320dac2a02f9f6fe393263bed06d02ba281db2d9ee1 ;;
    Linux-x86_64) part=linux-x86_64; sum=6722f48ec0407017595c0539682077132385607710f1657e3766884a6483365b ;;
    Linux-aarch64) part=linux-arm64; sum=657610f36a2c0b04148a651f2f1308f58ef304e11f2991a4b7e0ad2207db1bce ;;
    MINGW*|MSYS*|CYGWIN*) echo "On Windows follow WINDOWS.md in the ORNG repository, then run build.cmd." >&2; exit 2 ;;
    *) echo "ORNG builds on Apple silicon Macs, on Linux and on Windows x64, not here. See ROADMAP.md." >&2; exit 2 ;;
esac
for need in curl tar awk; do
    if ! command -v "$need" >/dev/null; then echo "The program $need is missing. Install it with this system's package program." >&2; exit 2; fi
done
kit="$HOME/blood-0.0.28"
wait="$HOME/.orng-part"
mkdir -p "$wait"
whole() { # everything that tools.sh asks for
    "$kit/blood" --version 2>/dev/null | grep -q '^blood 0\.0\.28 ' || return 1
    for file in std-store LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt; do test -r "$kit/$file" || return 1; done
}
if whole; then
    echo "Blood is here already: $kit"
else
    if test -e "$kit"; then echo "$kit exists but is not a whole Blood 0.0.28. Move it away and run this again." >&2; exit 2; fi
    new="$wait/blood-$part"
    mkdir -p "$new"
    echo "Fetching Blood 0.0.28 from its release page on GitHub, about 150 MB, into your home folder ..."
    curl -fsSL --retry 4 "https://github.com/anomalyco/blood/releases/download/v0.0.28/blood-0.0.28-$part.tar.gz" -o "$new/blood.tar.gz"
    if command -v sha256sum >/dev/null; then got=$(sha256sum "$new/blood.tar.gz"); else got=$(shasum -a 256 "$new/blood.tar.gz"); fi
    if test "${got%% *}" != "$sum"; then echo "The download is not the file we expect. It stays unused in $new. Run sh get.sh again, it fetches a new one." >&2; exit 1; fi
    tar xzf "$new/blood.tar.gz" -C "$new"
    chmod -R go-w "$new" # Blood does not read its guide from a folder that others may change
    # The archive itself stays behind in the waiting folder.
    mv "$new/blood.tar.gz" "$wait/blood-0.0.28.tar.gz"
    mv "$new" "$kit"
    echo "Blood 0.0.28 is in $kit"
fi
ask="Ask your person to run: sudo apt update && sudo apt install clang lld llvm libc6-dev"
works() { # Can it build a small C program? Blood needs clang 16 or newer.
    command -v clang >/dev/null && command -v ld.lld >/dev/null || return 1
    major=$(clang -dumpversion); major=${major%%.*}
    if test "$major" -lt 16; then echo "This system has clang $major. Blood needs 16 or newer, which Ubuntu has from 24.04 on." >&2; return 1; fi
    try="$wait/try"
    mkdir -p "$try"
    printf '#include <math.h>\n#include <stdio.h>\nint main(void) { return printf("%%f", sin(0.0)) < 0; }\n' > "$try/a.c"
    clang -fuse-ld=lld "$try/a.c" -o "$try/a" -lm 2>"$try/log" || { head -3 "$try/log" >&2; return 1; }
}
settle() { # Unpacked in a home folder, clang does not find the parts that came with it. Say where they are.
    for gcc in "$home"/usr/lib/gcc/*/*; do :; done
    kind=$(basename "$(dirname "$gcc")")
    libs="$home/usr/lib/$kind"
    for bin in "$home"/usr/lib/llvm-*/bin; do
        {
            echo "-fuse-ld=lld"
            if test -f "$gcc/crtbeginS.o"; then echo "--gcc-install-dir=\"$gcc\""; fi
            if test -f "$libs/crt1.o"; then
                printf -- '-idirafter "%s"\n' "$home/usr/include" "$home/usr/include/$kind"
                printf -- '-B"%s"\n-L"%s"\n' "$libs" "$libs"
            fi
        } > "$bin/clang.cfg"
    done
    # The C library itself is the system's. Its lists and links have to point there and here.
    if test -f "$libs/libc_nonshared.a"; then
        sed "s# /usr/lib/$kind/libc_nonshared.a# \"$libs/libc_nonshared.a\"#" "$libs/libc.so" > "$libs/libc.new" && mv "$libs/libc.new" "$libs/libc.so"
        for link in "$libs"/*.so; do
            if test -L "$link" && ! test -e "$link"; then ln -sf "/lib/$kind/$(basename "$(readlink "$link")")" "$link"; fi
        done
    fi
}
if test "$(uname -s)" = Linux; then
    home="$HOME/.local/share/orng/clang"
    if ! command -v clang >/dev/null || ! command -v ld.lld >/dev/null || ! { command -v llvm-ar || command -v ar; } >/dev/null; then
        if ! test -d "$home"; then
            if ! command -v apt-get >/dev/null || ! command -v dpkg-deb >/dev/null; then
                echo "clang 16 or newer and lld are missing. Install them with this system's package program." >&2
                exit 2
            fi
            echo "Fetching clang and lld from this system's own package source, about 150 MB, into your home folder ..."
            fetch() {
                plan=$(apt-get install -s --no-install-recommends clang lld llvm libc6-dev 2>/dev/null | grep '^Inst' || true)
                list=$(echo "$plan" | awk '{ print $2 }')
                test -n "$list" || return 1
                # Other versions wait in another folder.
                new="$wait/clang-$(echo "$plan" | cksum | cut -d ' ' -f 1)"
                mkdir -p "$new/root"
                # One word per package, so no quotes.
                # shellcheck disable=SC2086
                (cd "$new" && apt-get -o Acquire::Retries=4 download $list >/dev/null 2>log.txt)
            }
            new="$wait"
            if ! fetch; then
                known=$list
                # Often the system's list of packages is old. A new one fits into the home folder and needs no password.
                echo "Not everything came. Fetching a new list of packages, about 50 MB, and trying once more ..."
                mkdir -p "$wait/lists/partial" "$wait/cache/archives/partial"
                # A settings file, because the path of a home folder may hold spaces.
                printf 'Dir::State::lists "%s/lists";\nDir::Cache "%s/cache";\n' "$wait" "$wait" > "$wait/apt.conf"
                export APT_CONFIG="$wait/apt.conf"
                if ! apt-get update >"$wait/update.txt" 2>&1 || ! fetch; then
                    if test -z "$known$list"; then echo "This system offers no clang package. $ask" >&2; exit 2; fi
                    grep -h -m 1 '^E:' "$new/log.txt" "$wait/update.txt" 2>/dev/null | head -1 | cut -c1-160 >&2 || true
                    echo "The package server did not give us all files. Nothing is installed. What came waits in $new. Run sh get.sh again in some minutes, it goes on from there. If it still fails: $ask" >&2
                    exit 1
                fi
            fi
            for deb in "$new"/*.deb; do dpkg-deb -x "$deb" "$new/root"; done
            mkdir -p "$(dirname "$home")"
            mv "$new/root" "$home"
        fi
        for own in "$home"/usr/lib/llvm-*/bin; do PATH="$own:$PATH"; done
        settle
        echo "clang and lld are in $home"
    fi
    if ! works; then echo "The C compiler here cannot build a small program. $ask" >&2; exit 2; fi
elif ! xcode-select -p >/dev/null 2>&1; then
    echo "Apple's Command Line Tools are missing. Ask your person to run xcode-select --install and click Install." >&2
    exit 2
fi
echo "Next: sh build.sh finds both. To use the blood command yourself: export PATH=\"$kit:\$PATH\""
