"""Build and reopen a Windows VST3. Run build.cmd from a local checkout."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import filecmp
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "build"
EDGE = ROOT / "pkg/vst3/edge"
STARTER = "dualgain"
ENV = os.environ


def run(*command, cwd=ROOT):
    print("+", *command, flush=True)
    subprocess.run(command, cwd=cwd, check=True)


def setup():
    if sys.platform != "win32" or sys.maxsize < 2**32 or sys.version_info < (3, 10):
        sys.exit("Run build.cmd on Windows x64 with 64-bit Python 3.10 or newer.")
    ENV.update(BLOOD_TOOLCHAIN="local", BLOOD_TOOLCHAIN_AUTO="0", BLOOD_CPU="generic",
               BLOOD_CC="clang.exe", BLOOD_JOBS="4", RAYON_NUM_THREADS="4", BLOOD_TEST_TIMEOUT_MS="120000",
               NoDefaultCurrentDirectoryInExePath="1")
    exe = shutil.which("blood.exe")
    if not exe or not subprocess.check_output([exe, "--version"]).startswith(b"blood 0.0.28 "):
        sys.exit("Extract Blood 0.0.28 for Windows x86_64 and put its bin folder first on PATH. "
                 "See https://github.com/JalopyMusic/blood-orng/blob/main/WINDOWS.md")
    dist = Path(exe).resolve().parent.parent
    for leaf in ("share/blood/std-store", "LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt"):
        if not (dist / leaf).exists():
            sys.exit(f"Missing {leaf} in {dist}. Extract the whole Blood archive.")
    if ENV.get("VSCMD_ARG_TGT_ARCH") != "x64" or not shutil.which("cl.exe"):
        vswhere = Path(ENV["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath",
            "-utf8"]).decode("utf-8-sig").strip() if vswhere.is_file() else ""
        if not vs:
            sys.exit("Install Visual Studio Build Tools with Desktop development with C++ and Windows 11 SDK.")
        # Read only the child process environment. Leave the user's shell unchanged.
        ENV["ORNG_DEV"] = str(Path(vs) / "Common7/Tools/VsDevCmd.bat")
        ENV["PATH"] += os.pathsep + str(vswhere.parent)
        cmd = 'call "%ORNG_DEV%" -no_logo -arch=x64 -host_arch=x64 >nul && set'
        result = subprocess.check_output(f'"{ENV["COMSPEC"]}" /d /u /c {cmd}')
        for line in result.decode("utf-16le").splitlines():
            key, sep, value = line.partition("=")
            if key and sep:
                ENV[key] = value
    if not ENV.get("WindowsSdkDir") or not shutil.which("cl.exe"):
        sys.exit("Add the Windows SDK and MSVC x64 tools in Visual Studio Installer.")
    if not shutil.which("clang.exe"):
        bundled = Path(ENV["VSINSTALLDIR"]) / "VC/Tools/Llvm/x64/bin"
        ENV["PATH"] = str(bundled) + os.pathsep + ENV["PATH"]
    if not shutil.which("clang.exe") or not shutil.which("lld-link.exe"):
        sys.exit("Install LLVM x64 with Clang and LLD and put its bin directory on PATH.")
    run("blood.exe", "--version")
    run("clang.exe", "--version")
    return dist


def build(stage, name, target, *options):
    run("blood.exe", "build", name, "--offline", "--frozen", "--db", stage / (name + "-db"),
        *options, "-o", target)


def bundle(stage, dist, name):
    work = stage / name
    work.mkdir()
    dll = work / "engine.dll"
    header = work / "native.h"
    build(work, name, dll, "--release", "--target", "windows-x64", "--emit", "cdylib",
          "--emit-header", header)
    # Keep Blood's types and signatures. Resolve the callbacks only at InitDll.
    symbols = []
    def callback(match):
        result, symbol, args = match.groups()
        symbols.append(symbol)
        return f"static {result} (*{symbol}){args}"
    declarations = re.sub(r"^extern (\w+) (orng_\w+)(\(.*\);)$", callback,
                          header.read_text(encoding="utf-8"), flags=re.M)
    header.write_text(declarations, encoding="utf-8")
    (work / "symbols.h").write_text("".join(f"ORNG_BIND({s});\n" for s in symbols), encoding="ascii")
    required = {"orng_describe", "orng_packet", "orng_controls", "orng_text"}
    flags = []
    if "orng_open" in symbols:
        required.update(("orng_clear", "orng_close", "orng_process_held"))
        flags.append("-DORNG_MEMORY=1")
    else:
        required.add("orng_process_many")
    if "orng_tail" in symbols:
        flags.append("-DORNG_TAIL=1")
    if "orng_gesture" in symbols:
        required.update(("orng_editor_size", "orng_paint"))
        flags.append("-DORNG_GESTURE=1")
    if missing := required.difference(symbols):
        sys.exit(f"{name} needs these Blood exports: {', '.join(sorted(missing))}")
    package = stage / (name + ".vst3")
    binary = package / "Contents/x86_64-win"
    resources = package / "Contents/Resources"
    notices = resources / "Licenses"
    binary.mkdir(parents=True)
    (notices / "Blood").mkdir(parents=True)
    for path in ("LICENSE", "STEINBERG-LICENSE.txt"):
        shutil.copyfile(ROOT / path, notices / path)
    for path in ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt"):
        shutil.copyfile(dist / path, notices / "Blood" / path)
    shutil.copyfile(dll, resources / dll.name)
    run("clang.exe", "-std=c11", "-O2", "-shared", "-D_CRT_SECURE_NO_WARNINGS", *flags,
        "-I", work, EDGE / "export.c",
        "-luser32", "-lgdi32", "-lcomctl32", "-Wl,/implib:edge.lib",
        "-o", binary / package.name, cwd=work)
    return package


def move(source, target):
    # A scanner or the last host process can still hold a file after close.
    for delay in (0.05, 0.1, 0.2, 0.4, 0.8, 1.6, 2.0):
        try:
            return source.rename(target)
        except OSError as error:
            if getattr(error, "winerror", None) not in (5, 32, 33):
                raise
            time.sleep(delay)
    return source.rename(target)


def place(source, target):
    # The host can leave the new bundle readable but locked against renaming.
    # In that case finish a second copy out of sight, then rename it in one go.
    try:
        move(source, target)
    except OSError as error:
        if getattr(error, "winerror", None) not in (5, 32, 33) or not source.is_dir() or target.exists():
            raise
        copy = Path(tempfile.mkdtemp(dir=source.parent))
        shutil.copytree(source, copy, dirs_exist_ok=True)
        move(copy, target)


def promote(path, folder=OUT):
    dest = folder / path.name
    previous = path.parent / ("previous-" + path.name)
    if dest.exists():
        move(dest, previous)
    try:
        place(path, dest)
    except OSError:
        if previous.exists() and not dest.exists():
            move(previous, dest)
        raise
    print("Built", dest)


def listen(stage, dist):
    folder = stage / "listen"
    folder.mkdir()
    glint, echo = [bundle(stage, dist, name) for name in ("glint", "stairwell")]
    play = stage / "play.exe"
    build(stage, "listen.main", play, "--release")
    for step in ("save", "open"):
        run(play, step, glint, echo, folder)
    if not filecmp.cmp(folder / "save.wav", folder / "open.wav", shallow=False):
        sys.exit("The saved and reopened audio differ.")
    for plug in (glint, echo):
        place(plug, folder / plug.name)
    promote(folder)
    print("Two processes, two block sizes, identical audio. Play build\\listen\\open.wav.")
    print("Add the build\\listen folder to your DAW's VST3 scan paths. Rescan and play Glint with MIDI.")


def starter(stage, dist, sound):
    plug = bundle(stage, dist, STARTER)
    recall = stage / "recall.exe"
    build(stage, "recall.main", recall)
    state = stage / "settings.bin"
    for step in ("save", "open"):
        run(recall, step, plug, state)
    print("Reopened at 96 kHz. Controls and saved bytes match.")
    # Sounds and picture belong to one build. They leave before the next one takes its place.
    if (OUT / "hear").exists():
        move(OUT / "hear", stage / "previous-hear")
    promote(plug)
    if sound:
        run(recall, "sound", OUT / plug.name, state)
        print("Stereo samples and bypass fade match check/sound.blood.")


def hear(stage):
    # The same listening as hear.sh: a short piece through the plug-in, two sounds and a picture.
    folder = stage / "hear"
    folder.mkdir()
    play = stage / "play-hear.exe"
    build(stage, "hear.main", play, "--release")
    code = subprocess.run([play, OUT / (STARTER + ".vst3"), folder]).returncode
    if code:
        sys.exit(f"Listening to the plug-in failed (exit {code}).")
    promote(folder)
    print("Play build\\hear\\1-before.wav and 2-after.wav, or sound.wav of an instrument. picture.png shows what changed.")
    print("Nothing was opened. AGENTS.md says how to finish with your person.")


def checks(stage):
    run("blood.exe", "lint", "--frozen", "--db", stage / "lint-db")
    run("blood.exe", "test", "--engine", "native", "--offline", "--frozen", "--db", stage / "test-db")
    run(sys.executable, "-I", "tests/unload/run.py", OUT / "dualgain.vst3")
    run(sys.executable, "-I", "tests/save/windows.py", stage / "save", OUT / "dualgain.vst3")
    run(sys.executable, "-I", "tests/new/run.py")
    game = stage / "game.exe"
    build(stage, "gameinput.main", game)
    run(sys.executable, "-I", "examples/gameinput/check.py", game)
    def check(path):
        exe = stage / (path.name + ".exe")
        build(stage, path.name + ".main", exe, "--release")
        words = {"host": ["plan", "48000", "128", "1000", "64"], "midiplay": [stage / "midiplay.mid"]}
        run(exe, *words.get(path.name, []))
        if path.name == "fmcarry" and not subprocess.run([exe, "late"]).returncode:
            sys.exit("fmcarry missed a late note.")
    programs = sorted(path for path in (ROOT / "checks").iterdir() if path.is_dir())
    with ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(check, programs))
    # The programs in sounds need one download, Blood's audio package. GitHub's machines (CI) run them, at home you decide.
    if os.environ.get("CI") == "true":
        run(sys.executable, "-I", "sounds/run.py")
    else:
        print("Not run, because it needs one download: sounds/run.py")
    print(f"All Windows checks passed, including {len(programs)} small programs.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--test", action="store_true", help="test the starter's exact samples")
    group.add_argument("--build-only", action="store_true", help="skip the recall check and write to build/preview")
    parser.set_defaults(listen=False, check=False)
    if (ROOT / "examples/listen").is_dir():
        group.add_argument("--listen", action="store_true", help="build Glint and Stairwell and render audio")
        group.add_argument("--check", action="store_true", help="run all workspace checks")
    args = parser.parse_args()
    dist = setup()
    if OUT.resolve() != OUT:
        sys.exit("Use a local build directory, not a junction or symbolic link.")
    OUT.mkdir(exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix="run.", dir=OUT))
    if args.build_only:
        preview = OUT / "preview"
        if preview.resolve() != preview:
            sys.exit("Use a local preview directory, not a junction or symbolic link.")
        preview.mkdir(exist_ok=True)
        made = bundle(stage, dist, STARTER)
        # A copy of it keeps this mark.
        (made / "Contents/Resources/NOT-CHECKED.txt").write_text(
            "Built with --build-only. Nobody checked that its controls survive saving.\n", encoding="ascii")
        promote(made, preview)
        print("Built without the recall check.")
        if (OUT / made.name).exists():
            print(OUT / made.name, "is still the last checked one.")
        print("Nobody has heard or seen this quick build. Before you answer your person, run build.cmd without --build-only.")
        return
    run("blood.exe", "check", "--offline", "--frozen", "--db", stage / "check-db")
    if args.check:
        run(sys.executable, "-I", "tests/native/run.py")
        run(sys.executable, "-I", "tests/rude/windows.py", stage / "rude")
    if not args.listen:
        starter(stage, dist, args.test or args.check)
        hear(stage)
    if args.listen or args.check:
        listen(stage, dist)
    if args.check:
        checks(stage)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(f"Failed ({error.returncode}): {error.cmd[0]}. See the first error above.")
    except OSError as error:
        sys.exit(f"{error}\nUse a short, writable local folder. Close any DAW using the previous build.")
