"""python tests/save/windows.py NEW_FOLDER PLUGIN.vst3   The cases of run.sh on Windows. windows.py --check starts it."""
from pathlib import Path
import shutil
import subprocess
import sys

here = Path(__file__).resolve().parent
root = here.parents[1]
work = Path(sys.argv[1]).resolve()
plugin = Path(sys.argv[2]).resolve()
kit = work / "kit"
shutil.copytree(root / "pkg/vst3/host", kit / "pkg/vst3/host")
shutil.copytree(here / "driver", kit / "saves")
(kit / "workspace.blood").write_text(
    'Workspace { members: ["pkg/vst3/host", "saves"], toolchain: "0.0.28" }\n', encoding="ascii")
subprocess.run(["blood.exe", "pkg", "lock", "--offline"], cwd=kit, check=True)
subprocess.run(["blood.exe", "build", "saves.main", "--offline", "--release", "--frozen",
                "--db", work / "db", "-o", work / "saves.exe"], cwd=kit, check=True)
subprocess.run(["clang.exe", "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", here / "keep.c",
                "-o", work / "keep.exe"], check=True, cwd=work)
library = plugin / "Contents/x86_64-win" / plugin.name
bad = 0
for command in ([work / "saves.exe", plugin], [work / "keep.exe", library]):
    bad += subprocess.run(command, timeout=120).returncode != 0
sys.exit(bad)
