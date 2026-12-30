"""Exercise exactly the cases in answers.txt in separate Windows host processes."""
import difflib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

here = Path(__file__).resolve().parent
root = here.parents[1]
work = Path(sys.argv[1]).resolve()
kit = work / "kit"
bundle = work / "rude.vst3"
driver = work / "rude.exe"
module = bundle / "Contents/x86_64-win/rude.vst3"
module.parent.mkdir(parents=True)
shutil.copytree(root / "pkg/vst3/host", kit / "pkg/vst3/host")
shutil.copytree(here / "driver", kit / "rude")
(kit / "workspace.blood").write_text(
    'Workspace { members: ["pkg/vst3/host", "rude"], toolchain: "0.0.28" }\n', encoding="ascii")
subprocess.run(["clang.exe", "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-shared",
                "-D_CRT_SECURE_NO_WARNINGS", "-I", root / "pkg/vst3/edge", here / "guest.c",
                "-o", module], check=True, cwd=work)
subprocess.run(["blood.exe", "pkg", "lock", "--offline"], cwd=kit, check=True)
subprocess.run(["blood.exe", "build", "rude.main", "--offline", "--release", "--frozen",
                "--db", work / "db", "-o", driver], cwd=kit, check=True)
expected = (here / "answers.txt").read_text(encoding="utf-8")
cases = re.findall(r"^== ([-\w]+)$", expected, flags=re.M)
if not cases:
    sys.exit("No cases in answers.txt")
answers = []
for name in cases:
    mode = "notes" if name.startswith("notes") else "effect"
    result = subprocess.run([driver, bundle, mode], env=dict(os.environ, RUDE=name),
                            capture_output=True, text=True, encoding="utf-8", timeout=30)
    if result.stderr:
        print(name, result.stderr, file=sys.stderr)
    answers.append(f"== {name}\n{result.stdout}exit {result.returncode}\n")
actual = "".join(answers)
if actual != expected:
    diff = difflib.unified_diff(expected.splitlines(), actual.splitlines(), lineterm="")
    (work / "diff.txt").write_text("\n".join(diff), encoding="utf-8")
    sys.exit(f"Host answers changed. See {work / 'diff.txt'}")
print(f"rude: {len(cases)} cases, every answer as expected")
