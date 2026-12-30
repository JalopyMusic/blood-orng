"""python3 tests/native/run.py   How much of what ships is Blood. Fails when C grows without a reason."""
import pathlib
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parents[2]
allowed = {}
for line in (root / "tests/native/reasons.txt").read_text(encoding="utf-8").splitlines():
    if line.strip() and not line.startswith("#"):
        path, most, why = line.split(None, 2)
        allowed[path] = int(most)
try:
    listed = subprocess.run(["git", "-C", root, "ls-files", "-co", "--exclude-standard", "-z"], check=True, capture_output=True).stdout
    names = [n for n in listed.decode().split("\0") if n]
except (OSError, subprocess.CalledProcessError):
    names = []
if not names:
    # A downloaded archive, perhaps inside a folder that another repository ignores. Everything counts except what the scripts built.
    names = [p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file() and p.relative_to(root).parts[0] not in ("build", ".git")]
native = {".c", ".h", ".m", ".mm", ".cc", ".cpp", ".cxx", ".hpp", ".hh", ".s", ".S", ".asm", ".swift", ".rs", ".zig"}
blood = other = 0
bad = []
for name in sorted(set(names)):
    path = root / name
    # Tests may use C: a plug-in's opponent should not share its language.
    if name.split("/")[0] in ("tests", "check", "checks") or not path.is_file():
        continue
    if path.suffix != ".blood" and path.suffix not in native:
        continue
    lines = sum(1 for x in path.read_text(encoding="utf-8", errors="replace").splitlines() if x.strip())
    if path.suffix == ".blood":
        # A test beside its library is no product either.
        if not path.stem.endswith("tests"):
            blood += lines
        continue
    other += lines
    print(f"{lines:5} lines  {name}")
    if name not in allowed:
        bad.append(f"{name} is new. Write it in Blood, or give the reason in tests/native/reasons.txt.")
    elif lines > allowed[name]:
        bad.append(f"{name} grew from {allowed[name]} to {lines} lines. Write that part in Blood, or give the reason in tests/native/reasons.txt.")
bad += [f"{name} is gone. Take its line out of tests/native/reasons.txt." for name in allowed if not (root / name).is_file()]
print(f"{100 * blood / (blood + other):.1f} percent Blood: {blood} lines, and {other} lines of C and Objective-C. Shell and Python tools and tests are not counted.")
print("\n".join(bad))
sys.exit(1 if bad else 0)
