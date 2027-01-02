"""python tests/save/windows.py NEW_FOLDER DUALGAIN.vst3 [GLINT.vst3 STAIRWELL.vst3]
The cases of run.sh on Windows. windows.py --check starts it."""
import filecmp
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
    'Workspace { members: ["pkg/vst3/host", "saves"], toolchain: "0.0.30" }\n', encoding="ascii")
subprocess.run(["blood.exe", "pkg", "lock", "--offline"], cwd=kit, check=True)
for name in ("saves", "songs"):
    subprocess.run(["blood.exe", "build", name + ".main", "--offline", "--release", "--frozen",
                    "--db", work / "db", "-o", work / (name + ".exe")], cwd=kit, check=True)
subprocess.run(["clang.exe", "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", here / "keep.c",
                "-o", work / "keep.exe"], check=True, cwd=work)
library = plugin / "Contents/x86_64-win" / plugin.name
bad = 0
for command in ([work / "saves.exe", plugin], [work / "keep.exe", library]):
    bad += subprocess.run(command, timeout=120).returncode != 0
# An old song has every value, the bytes and the sound of a new one.
for path in [plugin, *map(Path, sys.argv[3:])]:
    for how in ([], ["bypassed"]):
        name = "-".join([path.stem, *how]) + ".song.hex"
        said = [subprocess.run([work / "songs.exe", step, path.resolve(), song, *how], stdout=subprocess.PIPE,
                               text=True, timeout=120).stdout.strip()
                for step, song in (("open", here / "old" / name), ("save", work / name))]
        good = "sound" in said[0] and said[0] == said[1] and filecmp.cmp(here / "old" / name, work / name, shallow=False)
        print("ok     " if good else "WRONG  ", f"old song {name}: {said[0]}", "" if good else f"a new one: {said[1]}")
        bad += not good
sys.exit(bad)
