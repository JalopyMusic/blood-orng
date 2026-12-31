"""python3 tests/place/run.py   Does the kit build where other people keep things?
Blood reached through a link, as from ~/.local/bin, with no copy in the home folder. And a source nobody may write to,
as from a package store or a checkout of somebody else. Both stopped the build of a plug-in once."""
import filecmp, os, pathlib, shutil, stat, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
windows, mac = sys.platform == "win32", sys.platform == "darwin"
NAMES = ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt")
found = shutil.which("blood")
if not found: sys.exit("Put Blood on PATH first.")
real = pathlib.Path(found).resolve()
beside = real.parent.parent if windows else real.parent # where its licenses lie

def writable(folder, yes):
    """Every file and folder below. A plug-in is built in `build`, so that one stays open."""
    for path in [folder, *folder.rglob("*")]:
        if path.is_symlink() or "build" in path.relative_to(folder).parts: continue
        path.chmod(path.stat().st_mode | stat.S_IWUSR if yes else path.stat().st_mode & ~(stat.S_IWUSR | stat.S_IWGRP | stat.S_IWOTH))

def attempt(what, command, project, env, made):
    done = subprocess.run(command, cwd=project, env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace")
    said = done.stdout + done.stderr
    if done.returncode: return f"{what}: exit {done.returncode}\n{said[-900:]}"
    folders = [p for p in made.rglob("Licenses/Blood") if p.is_dir()]
    if not folders: return f"{what}: no plug-in with licenses in {made}"
    if not all(filecmp.cmp(beside/name, folders[0]/name, shallow=False) for name in NAMES): return f"{what}: these are not Blood's licenses"
    print("ok", what, flush=True)
    return ""

late = {"ignore_cleanup_errors": True} if windows else {}
with tempfile.TemporaryDirectory(prefix="orng-place-", **late) as room:
    room = pathlib.Path(room).resolve()
    project = room / "placed"
    subprocess.run([sys.executable, "-I", root / "new.py", project, "My Placed", "Example Audio", "com.example.placed"], check=True, stdout=subprocess.DEVNULL)
    (project / "build").mkdir()
    direct = dict(os.environ, PATH=str(real.parent) + os.pathsep + os.environ["PATH"])
    bad, ran = [], []
    def every(what, env):
        """The build a person runs, and the two scripts inside it alone, as other build systems call them."""
        if windows:
            bad.append(attempt(what + ", build.cmd", ["cmd.exe", "/c", ".\\build.cmd", "--build-only"], project, env, project / "build/preview"))
            return
        bad.append(attempt(what + ", build.sh", ["sh", "build.sh", "--build-only"], project, env, project / "build/preview"))
        kinds = [("bundle.sh", "pkg/vst3/edge/bundle.sh")] + ([("component.sh", "pkg/au/edge/component.sh")] if mac else [])
        for name, script in kinds:
            made = room / (what.split()[0] + "-" + name)
            bad.append(attempt(f"{what}, {name}", ["sh", script, "placed", "com.example.placed", str(made)], project, env, made))
    # Nothing that has Blood beside it may be found: not on PATH, not in the home folder.
    (room / "bin").mkdir()
    (room / "home").mkdir()
    try:
        (room / "bin" / real.name).symlink_to(real)
    except OSError:
        print("Not run, because this Windows lets nobody make a link: Blood through a link.")
    else:
        # The last one does not count as a place of Blood's: it is a link itself, two steps from the real one.
        (room / "bin2").mkdir()
        (room / "bin2" / real.name).symlink_to(room / "bin" / real.name)
        rest = [p for p in os.environ["PATH"].split(os.pathsep) if p and not (pathlib.Path(p) / real.name).exists()]
        home = {} if windows else {"HOME": str(room / "home")}
        ran.append("with Blood behind a link")
        every("link to Blood", dict(os.environ, PATH=os.pathsep.join([str(room / "bin2"), *rest]), **home))
    writable(project, False)
    ran.append("from a source nobody may write to")
    try:
        every("read-only source", direct)
    finally:
        writable(project, True)
        for left in room.glob("read-only-*"): writable(left, True) # so that the folder can be removed
        writable(project / "build", True)
    bad = [b for b in bad if b]
    if bad: sys.exit("\n".join(bad))
print("The kit builds " + " and ".join(ran) + ".")
