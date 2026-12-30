"""python3 tests/new/run.py   Makes one project from each base new.py offers and builds it, as a beginner does.
In a temporary folder, because new.py makes no project inside the kit.
The kit's own build cannot show that new.py forgot a file."""
import pathlib, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
# Windows can hold a file a moment longer. Python 3.9 on a Mac does not know the option yet.
late = {"ignore_cleanup_errors": True} if sys.platform == "win32" else {}
room = tempfile.TemporaryDirectory(prefix="orng-new-", **late)
folder = pathlib.Path(room.name).resolve()
# With .\, because windows.py keeps Windows from finding programs in the current folder by name alone.
build = ["cmd.exe", "/c", ".\\build.cmd"] if sys.platform == "win32" else ["sh", "build.sh"]
# The sound test in a new project belongs to the gain effect. The echo brings other sound.
for name, more, test in (("plain", [], ["--test"]), ("echo", ["--from", "stairwell"], [])):
    project = folder / name
    subprocess.run([sys.executable, "-I", root / "new.py", project, "My " + name.title(), "Example Audio",
                    "com.example." + name, *more], check=True)
    if subprocess.run([*build, *test], cwd=project).returncode:
        sys.exit(f"A new project does not build: new.py {' '.join(more)}")
    if not (project / "build" / (name + ".vst3")).is_dir():
        sys.exit(f"{name}.vst3 is missing after a build that said yes.")
print("New projects build, save and reopen.")
