"""Acceptance check for a trusted, deterministic, stereo VST3."""

import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import reaper_test

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MAC = sys.platform == "darwin"


def sha(path):
    digest = hashlib.sha256()
    with path.open("rb") as src:
        for block in iter(lambda: src.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def executable(name, default=None):
    value = os.environ.get(name.upper(), name)
    found = shutil.which(value)
    if not found and default and name.upper() not in os.environ:
        found = shutil.which(default)
    return Path(found).resolve() if found else None


def silent_fixture(target):
    # new.py refuses an existing path and generates fresh class IDs. Never
    # edit a caller's bundle or build a second copy with the starter's IDs.
    subprocess.run(
        [sys.executable, ROOT / "new.py", target, "Silent Test", "Example Audio", "com.example.silent"],
        check=True,
    )
    source = target / "starter/main.blood"
    text = source.read_text()
    if text.count("2.0 * p[") != 2:
        raise ValueError("starter gain formula changed, could not plant the silent output")
    source.write_text(text.replace("2.0 * p[", "0.0 * p["))
    subprocess.run(["sh", target / "build.sh"], check=True)
    return target / "build" / (target.name + ".vst3")


def run():
    parser = argparse.ArgumentParser(
        prog="sh check.sh --vst3",
        description="Load trusted native code only. REAPER may open test windows.",
    )
    parser.add_argument("bundle", type=Path, metavar="PATH")
    parser.add_argument(
        "--negative-control",
        action="store_true",
        help="use PATH as a new workspace outside this checkout and build a silent effect there",
    )
    parser.add_argument(
        "--expect-id",
        metavar="PROCESSOR[:CONTROLLER]",
        help="pin the 32-digit hexadecimal class ID(s) from a previous build",
    )
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--no-reaper", action="store_true", help="explicitly skip DAW checks")
    group.add_argument("--require-reaper", action="store_true", help="fail if REAPER is absent")
    args = parser.parse_args()
    bundle = args.bundle.resolve()
    if args.expect_id and not re.fullmatch("[0-9a-fA-F]{32}(:[0-9a-fA-F]{32})?", args.expect_id):
        parser.error("expected 32 hex digits per class ID")
    if (platform.system(), platform.machine()) not in [("Darwin", "arm64"), ("Linux", "x86_64")]:
        parser.error("requires Apple silicon macOS or x86_64 Linux, arm64 Linux is not supported here yet")
    os.environ.update(BLOOD_TOOLCHAIN="local", BLOOD_TOOLCHAIN_AUTO="0")
    if args.negative_control:
        try:
            bundle = silent_fixture(bundle)
        except (OSError, ValueError, subprocess.SubprocessError) as err:
            parser.error("could not build the negative control: " + str(err))
    if not bundle.is_dir() or bundle.suffix.lower() != ".vst3":
        parser.error("provide the path to a .vst3 bundle directory")
    folder = ROOT / "build"
    if folder.is_symlink():
        parser.error("choose a local build directory")
    folder.mkdir(exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="accept-", dir=folder))
    tool = executable("validator")
    pv = executable("pluginval", "/Applications/pluginval.app/Contents/MacOS/pluginval" if MAC else None)
    daw = executable("reaper", "/Applications/REAPER.app/Contents/MacOS/REAPER" if MAC else None)
    system = (
        ("macOS " + platform.mac_ver()[0] if MAC else "Linux " + platform.release())
        + " "
        + platform.machine()
    )
    checks = {}
    report = {"system": system, "bundle": bundle.name, "checks": checks, "tools": {}}
    print(system, bundle.name, flush=True)
    print("Evidence", out, flush=True)

    def record(label, status, detail):
        checks[label] = {"status": status, "detail": detail}
        print(f"{status:5}  {label}  {detail}", flush=True)
        (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")

    def command(name, argv, errors=None):
        logfile = out / (name + ".log")
        with logfile.open("wb") as log:
            result = subprocess.run(argv, stdout=log, stderr=subprocess.STDOUT, timeout=180, check=False)
        text = logfile.read_text(errors="replace")
        if result.returncode:
            message = (errors or {}).get(result.returncode, "exit " + str(result.returncode))
            raise ValueError(f"{message} (see {logfile.name})")
        return text

    def attempt(label, fn):
        try:
            record(label, "PASS", fn())
        except (OSError, ValueError, subprocess.SubprocessError) as err:
            record(label, "FAIL", str(err))

    def probe():
        directory = bundle / "Contents" / ("MacOS" if MAC else "x86_64-linux")
        report["binaries"] = {
            str(f.relative_to(bundle / "Contents")): sha(f)
            for part in (directory, bundle / "Contents/Frameworks")
            for f in sorted(part.rglob("*"))
            if f.is_file()
        }
        build = command("build", ["sh", HERE / "build-probe.sh", out])
        report["blood"] = build.splitlines()[0] if build else ""
        report["tools"]["probe"] = sha(out / "probe")
        errors = {
            3: "expected one audio processor",
            4: "no continuous automatable control",
            5: "silent or nonfinite output",
            6: "value lost on reopen",
            7: "value changed during processing",
        }
        first = None
        for phase in ("save", "open"):
            text = command(phase, [out / "probe", phase, bundle, out / "state.bin"], errors)
            ids = re.findall(
                r"^class ([0-9A-F]{32}) ([0-9A-F]{32}) (instrument|effect)$", text, re.MULTILINE
            )
            knobs = re.findall(r"^parameter (\d+) ([0-9.]+)$", text, re.MULTILINE)
            if len(ids) != 1 or len(knobs) != 1 or "absolute sample sum " not in text:
                raise ValueError("incomplete host output in " + phase + ".log")
            if first and first != (ids, knobs):
                raise ValueError("class or parameter changed across launches")
            first = ids, knobs
            processor, controller, kind = ids[0]
            report.update(processor=processor, controller=controller, kind=kind, parameter=knobs[0][0])
        if args.expect_id:
            expected = args.expect_id.upper().split(":")
            if expected != [processor, controller][: len(expected)]:
                raise ValueError("class ID differs from --expect-id")
        return f"{kind} {processor} / {controller}, parameter {knobs[0][0]} restored"

    def steinberg():
        if not tool:
            raise ValueError("no Steinberg validator on PATH or in VALIDATOR. It comes with their SDK, see What you need in tools/check-vst3/README.md")
        report["tools"]["validator"] = sha(tool)
        text = command("validator", [tool, "-e", bundle])
        counts = re.findall(r"Result:\s*(\d+) tests passed, (\d+) tests failed", text)
        if not counts or any(int(ok) == 0 or int(bad) for ok, bad in counts):
            raise ValueError("no clean extended summary in validator.log")
        ids = re.findall(r"^\s*cid\s*=\s*([\da-fA-F]{32})\s*$", text, re.MULTILINE)
        if "processor" in report and report["processor"] not in [cid.upper() for cid in ids]:
            raise ValueError("processor class not confirmed by validator")
        return counts[-1][0] + " passed, 0 failed"

    def pluginval():
        if not pv:
            raise ValueError("set PLUGINVAL to the pluginval executable")
        report["tools"]["pluginval"] = sha(pv)
        text = command(
            "pluginval",
            [
                pv,
                "--validate",
                bundle,
                "--strictness-level",
                "10",
                "--random-seed",
                "4091",
                "--skip-gui-tests",
            ],
        )
        # 1.0.3 finishes at the last completed test. 1.0.4 appends SUCCESS.
        # Require a clean process exit even when it printed SUCCESS first.
        for field in (
            "Random seed: 0xffb",
            "Strictness level: 10",
            "Num plugins found: 1",
            "Completed tests in pluginval / Fuzz parameters",
        ):
            if field not in text.splitlines():
                raise ValueError("missing " + field + " in pluginval.log")
        if re.search(r"^(?:FAILED|FAILURE|!!!)", text, re.MULTILINE):
            raise ValueError("test failure in pluginval.log")
        if text.strip().splitlines()[-1] not in (
            "SUCCESS",
            "Completed tests in pluginval / Fuzz parameters",
        ):
            raise ValueError("unexpected end of pluginval.log")
        return "level 10, seed 4091, GUI tests skipped"

    def reaper():
        if not daw:
            raise ValueError("set REAPER to the REAPER executable")
        report["tools"]["reaper"] = sha(daw)
        root = out / "session"
        root.mkdir()
        report["pcm_sha256"] = reaper_test.run(
            daw, bundle, root, report["processor"], report["kind"], report["parameter"]
        )
        report["host"] = (root / "save.txt").read_text().splitlines()[0]
        return report["host"] + ", automation and static renders match after restart"

    attempt("ORNG", probe)
    attempt("Steinberg extended", steinberg)
    attempt("pluginval", pluginval)
    if args.no_reaper:
        record("REAPER", "SKIP", "disabled by --no-reaper")
    elif not daw and not args.require_reaper and "REAPER" not in os.environ:
        record("REAPER", "SKIP", "not found")
    elif checks["ORNG"]["status"] != "PASS":
        record("REAPER", "SKIP", "needs a passing ORNG host check")
    else:
        attempt("REAPER", reaper)
    return int(any(x["status"] == "FAIL" for x in checks.values()))


if __name__ == "__main__":
    sys.exit(run())
