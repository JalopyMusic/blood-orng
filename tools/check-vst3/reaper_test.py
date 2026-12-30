"""Two independent launches using a private resource directory and dummy audio."""

import array
import hashlib
import math
import os
import shutil
import struct
import subprocess
import sys
import wave
from pathlib import Path


def frames(path):
    data = path.read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("expected WAV")
    chunks = {}
    pos = 12
    while pos + 8 <= len(data):
        tag, size = struct.unpack_from("<4sI", data, pos)
        pos += 8
        if pos + size > len(data):
            raise ValueError("truncated WAV")
        chunks[tag] = data[pos : pos + size]
        pos += size + size % 2
    fmt = chunks.get(b"fmt ", b"")
    if len(fmt) < 16 or struct.unpack_from("<HHI", fmt) != (3, 2, 48000) or fmt[14:16] != b"\x20\0":
        raise ValueError("expected stereo float32, 48 kHz")
    pcm = chunks.get(b"data", b"")
    if len(pcm) != 144000 * 8:
        raise ValueError("expected 144000 frames")
    values = array.array("f", pcm)
    if not all(map(math.isfinite, values)) or not any(values):
        raise ValueError("nonfinite or silent WAV")
    return pcm


def run(executable, bundle, folder, cid, kind, param):
    # Copy only the bundle under test. Check both its loaded path and class in Lua.
    root = folder.resolve()
    vst = root / "vst"
    if any(c in str(root) for c in ";\n\r"):
        raise ValueError("choose an output directory without semicolons or line breaks")
    vst.mkdir()
    plugin = vst / bundle.name
    shutil.copytree(bundle, plugin, symlinks=True)
    scripts = root / "Scripts"
    scripts.mkdir()
    shutil.copyfile(Path(__file__).with_name("reaper.lua"), scripts / "__startup.lua")
    with wave.open(str(root / "input.wav"), "wb") as w:
        w.setparams((2, 2, 48000, 0, "NONE", "NONE"))
        w.writeframes(
            b"".join(
                struct.pack("<hh", 8192 if i % 218 < 109 else -8192, -4096 if i % 146 < 73 else 4096)
                for i in range(144000)
            )
        )
    (root / "blank.rpp").write_text('<REAPER_PROJECT 0.1 "7.86" 0\n>\n')
    cfg = root / "reaper.ini"
    cfg.write_text(f"""[audioconfig]
mode=2
dummy_srate=48000
dummy_blocksize=512
[reaper]
linux_audio_mode=2
linux_audio_srate=48000
linux_audio_bsize=512
linux_audio_bufs=2
linux_audio_nch_in=0
linux_audio_nch_out=2
coreaudioindevnew=<none>
coreaudiooutdevnew=<none>
coreaudiobs=512
coreaudiosrate=48000
midiins=0
midiouts=0
loadlastproj=0
newprojdo=0
verchk=0
audiocloseinactive=0
renderclosewhendone=4
vstpath={vst}
vstpath64={vst}
vstpath_arm64={vst}
wnd_w=940
wnd_h=660
wnd_x=10
wnd_y=32
""")
    env = dict(
        os.environ,
        CHECK_DIR=str(root),
        CHECK_CID=cid,
        CHECK_KIND=kind,
        CHECK_PARAM=str(param),
        CHECK_BUNDLE=str(plugin),
    )
    if sys.platform == "linux":
        home = root / "home"
        home.mkdir()
        env.update(HOME=str(home), PULSE_SERVER="unix:" + str(root / "no-audio"))
    log = root / "session.log"
    for phase in ["save", "reopen"]:
        with (root / (phase + ".log")).open("wb") as output, log.open("a") as audit:
            cmd = [str(executable), "-newinst", "-cfgfile", str(cfg), "-nosplash", "-new"]
            proc = subprocess.Popen(
                cmd, env=dict(env, CHECK_PHASE=phase), stdout=output, stderr=subprocess.STDOUT
            )
            print(phase, proc.pid, file=audit, flush=True)
            try:
                rc = proc.wait(timeout=75)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
            print("exit", rc, file=audit)
        trace = root / (phase + ".txt")
        lines = trace.read_text().splitlines() if trace.exists() else []
        if rc or not lines or lines[-1] != "complete":
            raise ValueError(phase + " failed: " + (lines[-1] if lines else "no REAPER trace"))
    renders = {}
    for project in ["knob", "automation"]:
        a = frames(root / ("save-" + project + ".wav"))
        b = frames(root / ("reopen-" + project + ".wav"))
        if a != b:
            raise ValueError(project + " changed on reopen")
        renders[project] = hashlib.sha256(a).hexdigest()
    if renders["knob"] == renders["automation"]:
        raise ValueError("no sample difference between automation and static control")
    return renders
