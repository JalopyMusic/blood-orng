# Sourced by build.sh and the example scripts. Finds Blood and the Mac SDK.
export BLOOD_TOOLCHAIN=local BLOOD_TOOLCHAIN_AUTO=0 RAYON_NUM_THREADS=4
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64|Linux-x86_64|Linux-aarch64) ;;
    *) echo "Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64." >&2; exit 2 ;;
esac
# blood may be a link to the real one, as in ~/.local/bin. Its other files lie beside the real one.
link=$(command -v blood || true)
if test -L "$link"; then PATH="$(dirname "$(readlink -f "$link")"):$PATH"; export PATH; fi
# A whole release on PATH comes first. If one of its files is missing there, the one from get.sh counts.
parts="std-store LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt"
whole=yes
blood --version 2>/dev/null | grep -q '^blood 0\.0\.30 ' || whole=
for part in $parts; do test -r "$(dirname "$(command -v blood || echo ./none)")/$part" || whole=; done
if test -z "$whole" && test -x "$HOME/blood-0.0.30/blood"; then
    export PATH="$HOME/blood-0.0.30:$PATH"
fi
. ./compiler.sh
tool=$(command -v blood || true)
if ! test -x "$tool" || ! "$tool" --version | grep '^blood 0\.0\.30 '; then
    echo "Blood 0.0.30 is missing. Run sh get.sh here. It needs no password. Or put its unpacked folder on PATH." >&2
    exit 2
fi
for part in $parts; do
    if ! test -r "$(dirname "$tool")/$part"; then
        echo "Missing $part beside blood. Use the full release directory on PATH." >&2
        exit 2
    fi
done
if test "$(uname -s)" = Linux; then
    export BLOOD_CPU=generic  # The tests run the same code as the plug-in.
    if ! orng_linux_compiler; then
        echo "Need Clang $minimum or later on this processor." >&2
        echo "For a working Clang, LLD and ar, check BLOOD_CC or run sh get.sh here." >&2
        exit 2
    fi
fi
if test "$(uname -s)" = Darwin; then
    orng_mac_compiler || exit 2
    export MACOSX_DEPLOYMENT_TARGET=15.0
    if test -z "${SDKROOT:-}"; then
        # Standalone tools can select an SDK newer than their linker.
        developer=${DEVELOPER_DIR:-$(xcode-select -p)}
        if test "$developer" = /Library/Developer/CommandLineTools && test -d "$developer/SDKs/MacOSX.sdk"; then
            SDKROOT="$developer/SDKs/MacOSX.sdk"
        else
            SDKROOT=$(xcrun --sdk macosx --show-sdk-path)
        fi
        export SDKROOT
    fi
fi
out="$PWD/build"
if test -L "$out"; then
    echo "Use a local build directory, not a symbolic link." >&2
    exit 2
fi
mkdir -p "$out"
