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
