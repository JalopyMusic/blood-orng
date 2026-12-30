"""python3 tests/new/run.py   Makes one project from each base new.py offers and builds it, as a beginner does.
In a temporary folder, because new.py makes no project inside the kit.
The kit's own build cannot show that new.py forgot a file."""
import hashlib, pathlib, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
# Windows can hold a file a moment longer. Python 3.9 on a Mac does not know the option yet.
late = {"ignore_cleanup_errors": True} if sys.platform == "win32" else {}
room = tempfile.TemporaryDirectory(prefix="orng-new-", **late)
folder = pathlib.Path(room.name).resolve()
# With .\, because windows.py keeps Windows from finding programs in the current folder by name alone.
build = ["cmd.exe", "/c", ".\\build.cmd"] if sys.platform == "win32" else ["sh", "build.sh"]
# The sound test in a new project belongs to the starter. The echo brings other sound.
for name, more, test in (("plain", [], ["--test"]), ("fold", ["--from", "one-knob"], ["--test"]), ("echo", ["--from", "stairwell"], [])):
    project = folder / name
    subprocess.run([sys.executable, "-I", root / "new.py", project, "My " + name.title(), "Example Audio",
                    "com.example." + name, *more], check=True)
    if subprocess.run([*build, *test], cwd=project).returncode:
        sys.exit(f"A new project does not build: new.py {' '.join(more)}")
    if not (project / "build" / (name + ".vst3")).is_dir():
        sys.exit(f"{name}.vst3 is missing after a build that said yes.")
print("New projects build, save and reopen.")

# After a change of the sound, --build-only builds it and leaves the checked plug-in alone, and the sound test notices.
def sums(bundle):
    return {p.relative_to(bundle).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in bundle.rglob("*") if p.is_file()}

project = folder / "fold"
checked = sums(project / "build/fold.vst3")
main = project / "starter/main.blood"
text = main.read_text(encoding="utf-8")
if text.count("(f.left + f.right) * 0.5") != 1: sys.exit("The line to change is not in the new project.")
main.write_text(text.replace("(f.left + f.right) * 0.5", "(f.left + f.right) * 0.25"), encoding="utf-8")
if subprocess.run([*build, "--build-only"], cwd=project).returncode: sys.exit("The quick build failed.")
if sums(project / "build/fold.vst3") != checked: sys.exit("The quick build changed the checked plug-in.")
preview = sums(project / "build/preview/fold.vst3")
if any(preview.get(p) == h for p, h in checked.items() if p.endswith(("fold.so", "engine.dll", "engine.dylib"))):
    sys.exit("The quick build did not build the change.")
mark = "Contents/Resources/NOT-CHECKED.txt"
if mark not in preview or mark in checked: sys.exit("The quick build has to carry NOT-CHECKED.txt, the checked one must not.")
if sys.platform == "darwin":
    subprocess.run(["codesign", "--verify", "--strict", project / "build/preview/fold.vst3"], check=True)
done = subprocess.run([*build, "--test"], cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
if not done.returncode or "Mix at 25% changed at sample 0" not in done.stdout + done.stderr:
    sys.exit(f"The sound test missed the change, exit {done.returncode}.")
print("The quick build leaves the checked plug-in alone.")
