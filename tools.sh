# Sourced by build.sh and the example scripts. Finds Blood and the Mac SDK.
export BLOOD_TOOLCHAIN=local BLOOD_TOOLCHAIN_AUTO=0 RAYON_NUM_THREADS=4
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64|Linux-x86_64|Linux-aarch64) ;;
    *) echo "Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64." >&2; exit 2 ;;
esac
tool=$(command -v blood || true)
if ! test -x "$tool" || ! "$tool" --version | grep '^blood 0\.0\.28 '; then
    echo "Put the unpacked Blood 0.0.28 directory on PATH." >&2
    exit 2
fi
for part in std-store LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt; do
    if ! test -r "$(dirname "$tool")/$part"; then
        echo "Missing $part beside blood. Use the full release directory on PATH." >&2
        exit 2
    fi
done
if test "$(uname -s)" = Linux; then
    export BLOOD_CPU=generic  # The tests run the same code as the plug-in.
    for part in clang ld.lld; do
        if ! command -v "$part" >/dev/null; then
            echo "Cannot find $part. Install Clang 16 or newer and LLD, on Ubuntu 24.04 or newer with: sudo apt install clang lld" >&2
            exit 2
        fi
    done
    version=$(clang -dumpversion)
    if test "${version%%.*}" -lt 16; then
        echo "This is Clang $version. Blood needs 16 or newer." >&2
        exit 2
    fi
fi
if test "$(uname -s)" = Darwin; then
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
