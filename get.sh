#!/bin/sh
# sh get.sh   Fetch what building needs into your own home folder. No password, nothing system-wide.
#   ~/blood-0.0.30              the Blood release, checked against its SHA-256
#   ~/.local/share/orng/clang-16 or clang-18   only on Debian or Ubuntu without clang and lld: the system's own packages, unpacked
# Downloads wait in ~/.orng-part until they are whole. A run that broke off is continued there by the next one.
# build.sh finds both by itself. To undo, delete those two folders and ~/.orng-part.
set -eu
# Keep get.sh usable on its own. tests/setup/run.py checks this block
# against compiler.sh, the helper distributed with a new project.
# Shared by get.sh and tools.sh. Look for a matching tool set without
# changing any system links. An explicit compiler choice wins.
orng_mac_compiler() {
    if ! version_text=$("${BLOOD_CC:-clang}" --version); then
        echo "Cannot read the compiler version from ${BLOOD_CC:-clang}." >&2
        return 1
    fi
    banner=$(printf '%s\n' "$version_text" | head -n 1)
    case "$banner" in
        *"Apple clang version "*) required=17 ;;
        *"clang version "*) required=18 ;;
        *) echo "Cannot identify Clang: $banner" >&2; return 1 ;;
    esac
    major=$("${BLOOD_CC:-clang}" -dumpversion) || return 1
    if ! test "${major%%.*}" -ge "$required" 2>/dev/null; then
        echo "Blood on Apple silicon needs Apple Clang 17 or newer, or upstream Clang 18 or newer. Found: $banner" >&2
        return 1
    fi
}

orng_llvm_works() {
    command -v ld.lld >/dev/null && { command -v llvm-ar || command -v ar; } >/dev/null || return 1
    banner=$("${BLOOD_CC:-clang}" --version 2>/dev/null) || return 1
    case "$banner" in *"clang version "*) ;; *) return 1 ;; esac
    major=$("${BLOOD_CC:-clang}" -dumpversion 2>/dev/null) || return 1
    test "${major%%.*}" -ge "$minimum" 2>/dev/null
}

orng_linux_compiler() {
    minimum=16
    if test "$(uname -m)" = aarch64; then minimum=18; fi
    saved_path=$PATH
    if test -n "${BLOOD_CC:-}"; then
        # Resolve a bare command before looking for sibling LLVM tools.
        # Keep the selected filename, including a driver symlink.
        chosen=$(command -v "$BLOOD_CC") || return 1
        resolved=$(readlink -f "$chosen") || return 1
        BLOOD_CC=$chosen
        export BLOOD_CC
        PATH="$(dirname "$resolved"):$(dirname "$chosen"):$saved_path"
        if orng_llvm_works; then return 0; fi
        PATH=$saved_path
        return 1
    fi
    if orng_llvm_works; then return 0; fi
    # Debian's clang-N and ld.lld-N point here. Prefer a working system
    # install, then the current local install, then a compatible older one.
    for candidate in /usr/lib/llvm-*/bin "$HOME/.local/share/orng/clang-$minimum"/usr/lib/llvm-*/bin "$HOME/.local/share/orng/clang"/usr/lib/llvm-*/bin; do
        test -d "$candidate" || continue
        PATH="$candidate:$saved_path"
        if orng_llvm_works; then return 0; fi
    done
    PATH=$saved_path
    return 1
}

minimum=16
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) part=macos-arm64; sum=302e8fa1c7cdf15822870f8c4577eb7fd1f4796f06beedba6f545f2ac55007ed ;;
    Linux-x86_64) part=linux-x86_64; sum=634709a5df3dcea0b6922ad6d48c426cfe92987f1457c4a13e678ab4915cf1ab ;;
    Linux-aarch64) minimum=18; part=linux-arm64; sum=db755c912a1de54152ba1cb7bebcc0cf7266356416df4f29e650df3bae96a387 ;;
    MINGW*|MSYS*|CYGWIN*) echo "On Windows follow WINDOWS.md in the ORNG repository, then run build.cmd." >&2; exit 2 ;;
    *) echo "ORNG builds on Apple silicon Macs, on Linux and on Windows x64, not here. See ROADMAP.md." >&2; exit 2 ;;
esac
for need in curl tar awk; do
    if ! command -v "$need" >/dev/null; then echo "The program $need is missing. Install it with this system's package program." >&2; exit 2; fi
done
kit="$HOME/blood-0.0.30"
wait="$HOME/.orng-part"
mkdir -p "$wait"
whole() { # everything that tools.sh asks for
    "$kit/blood" --version 2>/dev/null | grep -q '^blood 0\.0\.30 ' || return 1
    for file in std-store LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt; do test -r "$kit/$file" || return 1; done
}
if whole; then
    echo "Blood is here already: $kit"
else
    if test -e "$kit"; then echo "$kit exists but is not a whole Blood 0.0.30. Move it away and run this again." >&2; exit 2; fi
    new="$wait/blood-$part"
    mkdir -p "$new"
    echo "Fetching Blood 0.0.30 from its release page on GitHub, about 150 MB and 250 MB unpacked, into your home folder ..."
    curl -fsSL --retry 4 "https://github.com/anomalyco/blood/releases/download/v0.0.30/blood-0.0.30-$part.tar.gz" -o "$new/blood.tar.gz"
    if command -v sha256sum >/dev/null; then got=$(sha256sum "$new/blood.tar.gz"); else got=$(shasum -a 256 "$new/blood.tar.gz"); fi
    if test "${got%% *}" != "$sum"; then echo "The download is not the file we expect. It stays unused in $new. Run sh get.sh again, it fetches a new one." >&2; exit 1; fi
    tar xzf "$new/blood.tar.gz" -C "$new"
    chmod -R go-w "$new" # Blood does not read its guide from a folder that others may change
    (cd "$new" && rm ./blood.tar.gz) # unpacked and checked, nobody needs it again
    mv "$new" "$kit"
    echo "Blood 0.0.30 is in $kit"
fi
ask="Install Clang $minimum or newer with matching LLD, LLVM and C development files. Debian 12 arm64 can use clang-19, lld-19 and llvm-19."
works() { # Can it build a small C program? Linux arm64 needs clang 18, x86_64 needs 16.
    orng_llvm_works || return 1
    try="$wait/try"
    mkdir -p "$try"
    printf '#include <math.h>\n#include <stdio.h>\nint main(void) { return printf("%%f", sin(0.0)) < 0; }\n' > "$try/a.c"
    "${BLOOD_CC:-clang}" -fuse-ld=lld "$try/a.c" -o "$try/a" -lm 2>"$try/log" || { head -3 "$try/log" >&2; return 1; }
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
        # Insert the literal home directory even if it contains & or #.
        ORNG_LIBS="$libs" awk -v old="/usr/lib/$kind/libc_nonshared.a" '
            (at=index($0,old)) { $0=substr($0,1,at-1) "\"" ENVIRON["ORNG_LIBS"] "/libc_nonshared.a\"" substr($0,at+length(old)) }
            { print }
        ' "$libs/libc.so" > "$libs/libc.new"
        mv "$libs/libc.new" "$libs/libc.so"
        for link in "$libs"/*.so; do
            if test -L "$link" && ! test -e "$link"; then ln -sf "/lib/$kind/$(basename "$(readlink "$link")")" "$link"; fi
        done
    fi
}
if test "$(uname -s)" = Linux; then
    home="$HOME/.local/share/orng/clang-$minimum"
    if ! orng_linux_compiler; then
        if test -n "${BLOOD_CC:-}"; then
            echo "BLOOD_CC=$BLOOD_CC needs Clang $minimum or later with LLD and ar. Check that choice or unset BLOOD_CC and try again." >&2
            exit 2
        fi
        if test -e "$home"; then
            echo "$home has no working Clang $minimum with LLD. Move it aside and try again." >&2
            exit 2
        fi
        if ! command -v apt-get >/dev/null || ! command -v dpkg-deb >/dev/null; then
            echo "clang $minimum or newer and lld are missing. Install them with this system's package program." >&2
            exit 2
        fi
        echo "Fetching clang and lld into your home folder. Space depends on the packages and package lists this system needs."
        fetch() {
            plan=
            query_error=
            for n in 19 18 20 21 22 23 17 16; do
                test "$n" -ge "$minimum" || continue
                # Include the compiler even if only LLD was missing. A partial
                # local directory must work on the next shell's PATH too.
                if ! LC_ALL=C apt-get install -s --reinstall --no-install-recommends "clang-$n" "lld-$n" "llvm-$n" libc6-dev >"$wait/plan.txt" 2>"$wait/query.txt"; then
                    # A missing version is expected. Preserve the first other
                    # failure, and never download from a failed partial plan.
                    if test -z "$query_error"; then
                        query_error=$(awk '
                            /^E: Unable to locate package / || /^E: Package .* has no installation candidate/ { missing=1; next }
                            /^E:/ { print; found=1; exit }
                            NR==1 { first=$0 }
                            END { if (!found && !missing) print (first ? first : "apt-get install -s failed") }
                        ' "$wait/query.txt")
                    fi
                    continue
                fi
                plan=$(grep '^Inst ' "$wait/plan.txt" || true)
                test -z "$plan" || break
            done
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
            if ! apt-get update >"$wait/update.txt" 2>&1; then
                echo "Could not refresh package lists. See $wait/update.txt and run sh get.sh again." >&2
                { grep -m 1 '^E:' "$wait/update.txt" || head -1 "$wait/update.txt"; } | cut -c1-160 >&2
                exit 1
            fi
            if ! fetch; then
                if test -z "$list" && test -n "$query_error"; then
                    printf 'Could not query the package lists. %s\n' "$query_error" >&2
                    exit 1
                fi
                if test -z "$known$list"; then echo "This system offers no clang package. $ask" >&2; exit 2; fi
                grep -h -m 1 '^E:' "$new/log.txt" "$wait/update.txt" 2>/dev/null | head -1 | cut -c1-160 >&2 || true
                echo "The package server did not give us all files. Nothing is installed. What came waits in $new. Run sh get.sh again in some minutes, it goes on from there. If it still fails: $ask" >&2
                exit 1
            fi
        fi
        for deb in "$new"/*.deb; do dpkg-deb -x "$deb" "$new/root"; done
        mkdir -p "$(dirname "$home")"
        set_aside() {
            trap '' HUP INT TERM
            # Only move the folder we just installed, even if mv failed.
            if test -d "$new/root" || ! test -d "$home"; then return; fi
            failed=$(mktemp -d "$wait/not-working.XXXXXX")
            mv "$home" "$failed/clang"
            echo "The compiler did not finish setup. It is unused in $failed/clang. $ask" >&2
        }
        # dash does not run its exit trap on an unhandled signal.
        trap set_aside EXIT
        trap 'exit 129' HUP
        trap 'exit 130' INT
        trap 'exit 143' TERM
        mv "$new/root" "$home"
        for own in "$home"/usr/lib/llvm-*/bin; do PATH="$own:$PATH"; done
        settle
        works || exit 2
        trap - EXIT HUP INT TERM
        echo "clang and lld are in $home"
    elif ! works; then echo "The C compiler here cannot build a small program. $ask" >&2; exit 2; fi
elif ! xcode-select -p >/dev/null 2>&1; then
    echo "Apple's Command Line Tools are missing. Ask your person to run xcode-select --install and click Install." >&2
    exit 2
else
    orng_mac_compiler || exit 2
fi
echo "Next: sh build.sh finds both. To use the blood command yourself: export PATH=\"$kit:\$PATH\""
