#!/bin/sh
# sh tests/window/run.sh NEW_FOLDER   Check the native window of examples/glint.
# Apple silicon, with Command Line Tools. About a minute. Nothing appears on screen.
set -eu
sdk=$(cd "$(dirname "$0")/../.." && pwd)
case "${1:-}" in /*) work=$1 ;; *) echo "Give an absolute path to a new folder" >&2; exit 2 ;; esac
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || { echo "This check needs Apple silicon." >&2; exit 2; }
stop() { echo "STOP: $*" >&2; exit 3; }
cd "$sdk"
. ./tools.sh
mkdir "$work"
GESTURE_CLANG=$(command -v clang)
export GESTURE_CLANG
mkdir "$work/bin" "$work/results"
# bundle.sh finds this clang first. It adds the sanitizers for one extra build
# of the unmodified edge.
cat > "$work/bin/clang" <<'CLANG'
#!/bin/sh
set -eu
case "${GESTURE_BUILD:-}" in
sanitized) exec "$GESTURE_CLANG" -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -fno-omit-frame-pointer -g "$@" ;;
*) exec "$GESTURE_CLANG" "$@" ;;
esac
CLANG
# Faults at the edge's host seam: every call the edge makes on a host object
# goes through VT, and its thread test through pthread_main_np. Both are caught
# at the end of a copied abi.h. No line of the edge is matched or edited, so a
# rewrite of view.h cannot turn a fault into a silent no-op. A fault that never
# fires stops the run below.
mkdir "$work/faulty"
cp -R "$sdk/pkg/vst3/edge" "$sdk/pkg/vst3/host" "$work/faulty/"
cat >> "$work/faulty/host/abi.h" <<'SEAM'
#pragma clang system_header
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>
#define SEAM_REAL(p) (*(const EditHandler *const *)(p))
static I seam_refused;
static int seam(char fault){const char *s=getenv("SEAM_FAULT");return s && *s==fault;}
static int seam_fired(void){return write(2,"seam fault fired\n",17)==17;}
static int seam_handler(void *p){
    void *found=NULL;
    if(SEAM_REAL(p)->query(p,handlerID,&found)!=OK)return 0;
    SEAM_REAL(found)->release(found);
    return 1;
}
static I seam_query(void *p,ID id,void **out){return SEAM_REAL(p)->query(p,id,out);}
static U seam_retain(void *p){
    // r: handler never retained. f: frame never retained.
    if((seam('r') && seam_handler(p)) || (seam('f') && !seam_handler(p))){seam_fired();return 1;}
    return SEAM_REAL(p)->retain(p);
}
static U seam_release(void *p){
    // l: first handler release forgotten.
    static int leaked;
    if(seam('l') && !leaked && seam_handler(p)){leaked=1;seam_fired();return 1;}
    return SEAM_REAL(p)->release(p);
}
static I seam_begin(void *p,U id){return SEAM_REAL(p)->begin(p,id);}
static I seam_perform(void *p,U id,double v){return seam_refused=SEAM_REAL(p)->perform(p,id,v);}
static I seam_end(void *p,U id){
    // e: no end after a refused perform.
    if(seam('e') && seam_refused!=OK){seam_fired();return OK;}
    return SEAM_REAL(p)->end(p,id);
}
static I seam_restart(void *p,I flags){return SEAM_REAL(p)->restart(p,flags);}
static const EditHandler seam_methods={seam_query,seam_retain,seam_release,seam_begin,seam_perform,seam_end,seam_restart};
static const void *seam_table(const char *type,const void *real){
    return !strcmp(type,"EditHandler") || !strcmp(type,"Unknown")?&seam_methods:real;
}
// t: every thread passes for the main thread.
static int seam_main(void){return pthread_main_np() || (seam('t') && seam_fired());}
#undef VT
#define VT(T,p) ((const T *)seam_table(#T,*(const void *const *)(p)))
#define pthread_main_np seam_main
SEAM
# One caller process: variant, case, fault. The result lands in a file, so a
# case that never ran cannot pass for one that did.
cat > "$work/bin/one" <<'ONE'
#!/bin/sh
work=$(cd "$(dirname "$0")/.." && pwd)
IFS=, read -r variant name fault <<LINE
$1
LINE
at="$work/results/$variant.$name.$fault"
caller="$work/caller"
bundle="$work/$variant/glint.vst3"
case $variant in
plain) bundle="$work/plain/stairwell.vst3" ;;
sanitized) caller="$work/caller-sanitized" ;;
seam) SEAM_FAULT=$fault; export SEAM_FAULT; fault= ;;
esac
export ASAN_OPTIONS=abort_on_error=0:exitcode=45:handle_abort=1 UBSAN_OPTIONS=abort_on_error=0:exitcode=45:print_stacktrace=1
rc=0
"$caller" "$bundle" "$name" ${fault:+"$fault"} >"$at.log" 2>&1 || rc=$?
echo "$rc" >"$at.rc"
ONE
chmod +x "$work/bin/clang" "$work/bin/one"
export PATH="$work/bin:$PATH"
for flags in "" "-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g"; do
    # shellcheck disable=SC2086
    clang $flags -std=c11 -Wall -Wextra -Werror "$sdk/tests/window/caller.c" \
        "$sdk/tests/window/child.m" -framework AppKit -framework CoreFoundation \
        -o "$work/caller${flags:+-sanitized}"
done
bundle() { # package, output folder, edge folder, extra build
    GESTURE_BUILD=${4:-} sh "$3/bundle.sh" "$1" "org.example.$1" "$work/$2" >"$work/$2.build.log" 2>&1 || {
        cat "$work/$2.build.log" >&2; stop "building $1 as $2 failed"; }
    codesign --verify --strict "$work/$2/$1.vst3"
}
bundle glint good pkg/vst3/edge
bundle stairwell plain pkg/vst3/edge
bundle glint sanitized pkg/vst3/edge sanitized
bundle glint seam "$work/faulty/edge"
otool -L "$work/sanitized/glint.vst3/Contents/MacOS/glint" | grep -q libclang_rt.asan ||
    stop "the sanitized bundle has no sanitizer, bundle.sh no longer finds clang through PATH"

native="C1-support-size C2-attach-paint C3-worker-retry C4-remove-drag C4-remove-in-perform
    C5-reopen-restore C6-release C6-worker-release C7-fixed-size C8-focus-escape C9-native-right"
host="H-clear-begin H-clear-perform H-clear-end H-replace-begin H-replace-perform H-replace-end
    H-terminate-begin H-terminate-perform H-terminate-end
    H-clear-refuse H-replace-refuse H-terminate-refuse"
value="S-accept S-refuse S-limit"
life="S-reject-begin L-close-begin L-close-perform L-close-end L-close-refuse L-replace L-last-release L-frame
    L-worker-handler L-rollback"
mouse="M-clear-begin M-clear-perform M-clear-end M-clear-drag
    M-replace-begin M-replace-perform M-replace-end M-replace-drag
    M-terminate-begin M-terminate-perform M-terminate-end M-terminate-drag
    M-close-begin M-close-perform M-close-end M-close-drag M-close-refuse"
cases="keys stub-C2 $native $host $value $life $mouse"
{
    echo plain,plain,
    for name in $cases; do echo "good,$name,"; echo "sanitized,$name,"; done
    # A seam without a fault must change nothing.
    for name in keys $life; do echo "seam,$name,"; done
    echo seam,keys,e
    echo seam,L-close-perform,r
    echo seam,L-replace,l
    echo seam,L-frame,f
    echo seam,L-worker-handler,t
    # The caller plays the fault itself where the seam cannot show it.
    echo good,keys,propagate
    echo good,L-rollback,stale
    for name in $host $value $mouse; do echo "good,$name,deaf"; done
} >"$work/cases"
xargs -P 8 -n 1 "$work/bin/one" <"$work/cases" || stop "a case could not be started"
while IFS=, read -r variant name fault; do
    [ -s "$work/results/$variant.$name.$fault.rc" ] || stop "$variant $name $fault never finished"
done <"$work/cases"
result() { cat "$work/results/$1.rc"; }

# Proof that the checks can fail. These come first, a real failure below says
# nothing if its check cannot tell good from bad.
caught() { # variant.case.fault, exit, line that names the reason
    log="$work/results/$1.log"
    fired=yes
    case $1 in seam.*) grep -Fxq 'seam fault fired' "$log" || fired=no ;; esac
    if [ $fired = yes ] && [ "$(result "$1")" = "$2" ] && grep -Eq "$3" "$log"; then
        echo "caught $1: $3"
        return
    fi
    # An edge that already fails the case cannot prove it. It fails below.
    name=${1#*.}
    if [ "$(result "good.${name%.*}.")" != 0 ]; then
        echo "unproved $1: the edge fails this case without a planted fault"
        return
    fi
    cat "$log" >&2
    [ $fired = yes ] ||
        stop "planted fault $1 never fired: the edge no longer reaches the host through VT or pthread_main_np. Move the seam in tests/window/run.sh"
    stop "planted fault $1: exit $(result "$1"), expected $2 with: $3"
}
for name in keys $life; do
    [ "$(result "seam.$name.")" = 0 ] || [ "$(result "good.$name.")" != 0 ] ||
        stop "the seam changes $name without a fault"
done
caught seam.keys.e 42 'rejected perform: expected BPE, got BP'
caught good.keys.propagate 43 'end failure propagated Right: BPEBPE value=0.77'
caught seam.L-close-perform.r 44 'the handler was used after its last reference'
caught seam.L-replace.l 44 'the replaced handler is still held|setting the same handler again changed its count'
caught seam.L-frame.f 44 'the view does not hold its frame'
caught seam.L-worker-handler.t 44 'another thread changed the handler'
caught good.L-rollback.stale 44 'the host still read the refused value during end'
for case in $host; do caught "good.$case.deaf" 44 'another edit reached the handler the host had removed'; done
# Without a native editor these stop earlier and prove nothing yet.
for case in $mouse; do
    [ "$(result "good.$case.")" != 0 ] || caught "good.$case.deaf" 44 "^FAIL $case "
done
caught good.S-accept.deaf 44 'Right did not build on the value the host set in begin'
caught good.S-refuse.deaf 44 'a refused perform did not leave the value the host set in begin'
caught good.S-limit.deaf 44 'Right lowered the limit the host set in begin'

# The unmodified edge. 44 is a named contract failure, 45 a sanitizer report
# with its place, anything else is a broken test or an unexplained crash.
cat "$work/results/plain.plain..log"
[ "$(result plain.plain.)" = 0 ] || stop "Stairwell, which has no window, failed"
failed=0
broken=0
for name in $cases; do
    for variant in good sanitized; do
        log="$work/results/$variant.$name..log"
        rc=$(result "$variant.$name.")
        case $rc in
        0) [ "$variant" = sanitized ] || cat "$log" ;;
        44) failed=$((failed+1)); grep '^FAIL' "$log" | sed "s/^/$variant /" ;;
        45) failed=$((failed+1)); echo "$variant FAIL $name: sanitizer report"
            grep -E 'ERROR|runtime error|^ *#[0-3] ' "$log" | head -8 ;;
        *) broken=$((broken+1)); echo "$variant BROKEN $name: exit $rc"; cat "$log" ;;
        esac
    done
done
echo "Cases: $(echo $cases | wc -w | tr -d ' '), each plain and sanitized. Failed runs: $failed. Broken runs: $broken."
[ "$broken" = 0 ] || exit 1
test "$failed" = 0

# A second host calls back in while the editor opens and closes.
sh "$sdk/tests/window/lifetime.sh" "$work/lifetime"
