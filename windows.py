"""Build and reopen a Windows VST3, or with --clap a CLAP plug-in. Run build.cmd from a local checkout."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import filecmp
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "build"
EDGE = ROOT / "pkg/vst3/edge"
STARTER = "dualgain"
CLAP_ID = "music.jalopy.orng.dualgain"
ENV = os.environ
WORK = []  # the work folders of this build


def run(*command, cwd=ROOT):
    print("+", *command, flush=True)
    subprocess.run(command, cwd=cwd, check=True)


def setup():
    if sys.platform != "win32" or sys.maxsize < 2**32 or sys.version_info < (3, 10):
        sys.exit("Run build.cmd on Windows x64 with 64-bit Python 3.10 or newer.")
    ENV.update(BLOOD_TOOLCHAIN="local", BLOOD_TOOLCHAIN_AUTO="0", BLOOD_CPU="generic",
               BLOOD_CC="clang.exe", BLOOD_JOBS=ENV.get("BLOOD_JOBS", "4"), RAYON_NUM_THREADS=ENV.get("RAYON_NUM_THREADS", "4"),
               BLOOD_TEST_TIMEOUT_MS="120000",
               NoDefaultCurrentDirectoryInExePath="1")
    exe = shutil.which("blood.exe")
    if not exe or not subprocess.check_output([exe, "--version"]).startswith(b"blood 0.0.30 "):
        sys.exit("Extract Blood 0.0.30 for Windows x86_64 and put its bin folder first on PATH. "
                 "See https://github.com/JalopyMusic/blood-orng/blob/main/WINDOWS.md")
    git = shutil.which("git.exe")  # Blood hands git its settings file as NUL. Tried, not judged by the version: 2.55 takes it on x64 and not on ARM.
    if git and subprocess.run([git, "config", "--global", "--list"], env=ENV | {"GIT_CONFIG_GLOBAL": "NUL"}, capture_output=True).returncode:
        print("NOTE: Blood cannot fetch a library with this Git (unable to access 'NUL'). Update Git for Windows to 2.56.0(2) or newer: "
              "https://gitforwindows.org/ Building goes on, it does not need it.", flush=True)
    # The command may be a link. Blood's own files lie beside the real one, so that one goes first.
    dist = Path(exe).resolve().parent.parent
    ENV["PATH"] = str(Path(exe).resolve().parent) + os.pathsep + ENV["PATH"]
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
    def compiler_ready():
        if not shutil.which("clang.exe") or not shutil.which("lld-link.exe"):
            return False
        try:
            major = subprocess.check_output(["clang.exe", "-dumpversion"], text=True).split(".")[0].strip()
        except (OSError, subprocess.CalledProcessError):
            return False
        return major.isdecimal() and int(major) >= 16

    if not compiler_ready() and ENV.get("VSINSTALLDIR"):
        bundled = Path(ENV["VSINSTALLDIR"]) / "VC/Tools/Llvm/x64/bin"
        ENV["PATH"] = str(bundled) + os.pathsep + ENV["PATH"]
    if not compiler_ready():
        sys.exit("Install LLVM x64 with Clang 16 or later and LLD and put its bin directory on PATH.")
    run("blood.exe", "--version")
    run("clang.exe", "--version")
    return dist


def build(stage, name, target, *options, cwd=ROOT):
    run("blood.exe", "build", name, "--offline", "--frozen", "--db", stage / (name + "-db"),
        *options, "-o", target, cwd=cwd)


def wrap(work, name, header, project=ROOT, clap=None):
    # The same one-runtime package as bundle.sh. Only the loader lives
    # outside the Blood image. The header describes this instrument's ABI.
    # With `clap` (identifier, vendor) the package is the one of
    # pkg/clap/edge/plugin.sh instead.
    symbols = set(re.findall(r"^extern \w+ (orng_\w+)\(", header.read_text(encoding="utf-8"), re.M))
    # An instrument that hears everything, see pkg/vst3/edge/instrument.blood.
    inst = "orng_inst_open" in symbols or "orng_inst_process" in symbols
    required = {"orng_describe", "orng_packet", "orng_controls", "orng_text"}
    block = not inst and bool({"orng_wants", "orng_block"} & symbols)
    memory = inst or block or "orng_open" in symbols
    editor = "orng_gesture" in symbols
    tail = "orng_tail" in symbols
    if inst:
        required = {"orng_inst_" + part for part in "describe params text parse plain norm midi tail save load open close reset process".split()}
    elif block:
        # It hears more than its own input: these stand in place of orng_process_held.
        required.update(("orng_wants", "orng_block", "orng_open", "orng_clear", "orng_close"))
    elif memory:
        required.update(("orng_clear", "orng_close", "orng_process_held"))
    else:
        required.add("orng_process_many")
    life = "orng_made" in symbols or "orng_gone" in symbols
    touch = "orng_let_go" in symbols
    meters = "orng_meters" in symbols
    many = editor and "orng_paint_many" in symbols
    part = editor and "orng_paint_region" in symbols
    meter_paint = editor and "orng_paint_meters" in symbols
    tick = editor and "orng_tick" in symbols
    window = {"orng_window_open", "orng_window_close", "orng_window_size", "orng_window_event", "orng_window_paint"}
    own_window = "orng_window_open" in symbols or "orng_window_event" in symbols
    items = "orng_window_items" in symbols or "orng_window_act" in symbols
    if items:
        required.update(window | {"orng_window_items", "orng_window_act"})
    joins = {"orng_join_sound", "orng_join_window"}
    join = bool(joins & symbols)
    if join:
        required.update(joins)
    if life or touch or join:
        required.update(("orng_made", "orng_gone"))
    if own_window:
        required.update(window | {"orng_gesture"})
        many = part = meter_paint = tick = False
    elif editor:
        required.update(("orng_editor_size", "orng_focus" if many else "orng_paint"))
    if part:
        required.add("orng_bounds")
    if tick or meter_paint:
        required.add("orng_paint_region")
    if meter_paint:
        required.add("orng_meters")
    # Data of its own beside the controls: all eleven, and memory to keep it in.
    docs = {"orng_doc_" + part for part in "begin feed end size read hold drop use made back seal".split()}
    doc = bool(docs & symbols)
    if doc:
        required.update(docs)
        if not inst:
            required.add("orng_open")
    # A window that edits that data and steps back: all three, and the eleven.
    steps = {"orng_doc_" + part for part in "edit rows steps".split()}
    edits = bool(steps & symbols)
    if edits:
        required.update(steps | docs)
    if missing := required.difference(symbols):
        sys.exit(f"{name} needs these Blood exports: {', '.join(sorted(missing))}")

    root = work / "src"
    folder = root / "orng_wrap"
    folder.mkdir(parents=True)
    workspace = (project / "workspace.blood").read_text(encoding="utf-8")
    members = re.search(r"members:\s*\[([^]]*)\]", workspace)
    if not members:
        sys.exit("Expected a list of members in workspace.blood")
    for pattern in re.findall(r'"([^"]+)"', members[1]):
        for member in project.glob(pattern):
            if member.is_dir():
                # One member may lie inside another, as pkg/au/edge does in pkg/au.
                # The source may be read-only, this copy is written to: copyfile leaves that mark behind.
                shutil.copytree(member, root / member.relative_to(project), dirs_exist_ok=True, copy_function=shutil.copyfile)
    text = workspace[:members.start(1)] + '"orng_wrap", ' + workspace[members.start(1):]
    (root / "workspace.blood").write_text(text, encoding="utf-8")
    # The version stands once, in the plug-in's own package.blood.
    own = [p for p in root.glob("**/package.blood") if re.search(rf'^ *name: "{name}"', p.read_text(encoding="utf-8"), re.M)]
    version = re.search(r'^ *version: *"(\d+\.\d+\.\d+)"', own[0].read_text(encoding="utf-8") if own else "", re.M)
    if not version:
        sys.exit(f"Write the version of {name} as three numbers, such as 1.0.0, in its package.blood.")
    edge = root / "pkg/vst3/edge/factory.blood"
    line = f'priv const VERSION: [u8] = b"{version[1]}"'
    edge.write_text(re.sub(r"(?m)^priv const VERSION: .*$", line, edge.read_text(encoding="utf-8")), encoding="utf-8")
    shutil.copyfile(project / "package.lock", root / "package.lock")
    # What the plug-in may do, such as read files, the joining package has to allow as well.
    caps = ""
    for path in root.rglob("package.blood"):
        package = path.read_text(encoding="utf-8")
        if re.match(r'\s*Package\s*\{\s*name:\s*"' + re.escape(name) + '"', package):
            found = re.search(r"caps:\s*\[([^\]]*)\]", re.sub(r"Dep\s*\{[^}]*\}", "", package))
            caps = found[1] if found else ""
    if clap:
        if inst:
            sys.exit(f"{name} hears everything through orng_inst_, and the CLAP plug-in does not carry that yet. Build the VST3.")
        if editor or own_window:
            print(f"The window of {name} is not in the CLAP plug-in yet. The host shows its own controls.")
        source = clap_wrap(folder, name, caps, memory, tail, life, doc, join, block, version[1], *clap)
    else:
        (folder / "package.blood").write_text(f"""Package {{
    name: "orng_wrap"
    version: "0.1.0"
    caps: [{caps}]
    deps: [
        Dep {{ name: "{name}", caps: [{caps}], allow_ffi: true }}, Dep {{ name: "orng.native", allow_ffi: true }}
        Dep {{ name: "orng.vst3edge", allow_ffi: true }}
    ]
    ffi: Ffi {{ symbols: ["orng_*", "GetPluginFactory"] }}
}}
""", encoding="utf-8")
        source = f"""namespace orng_wrap
@export("GetPluginFactory") pub fn factory() -> u64 {{
    provide {{ std.Unsafe }} {{ provide {{ orng.native.Native, orng.native.Plugin, orng.vst3edge.Table }} {{
        orng.vst3edge.factory(orng.native.Features {{
            memory: {str(memory).lower()}, tail: {str(tail).lower()}, editor: {str(editor).lower()}
            life: {str(life).lower()}, touch: {str(touch).lower()}, meters: {str(meters).lower()}
            many: {str(many).lower()}, part: {str(part).lower()}, tick: {str(tick).lower()}
            meter_paint: {str(meter_paint).lower()}, doc: {str(doc).lower()}, edits: {str(edits).lower()}, join: {str(join).lower()}, own_window: {str(own_window).lower()}, items: {str(items).lower()}, inst: {str(inst).lower()}, block: {str(block).lower()}, window: c""
        }})
    }} }}
}}
"""
    # All optional callbacks need a link target. The features above say
    # which may actually be called.
    audio = ", ".join(f"_{k}: " + ("f64" if k == "e" else "u64") for k in "abcdefghijklm")
    optional = {
        "orng_describe": "(_out: u64, _n: u64) -> i32 { 0 }",
        "orng_controls": "(_out: u64, _n: u64) -> i32 { 0 }",
        "orng_text": "(_text: u64, _n: u64, _value: u64, _value_n: u64, _call: i32) -> i32 { 0 }",
        "orng_packet": "(_values: u64, _n: u64, _data: u64, _size: u64, _save: i32) -> i32 { 0 }",
        "orng_inst_describe": "(_out: u64, _n: u64) -> i32 { 0 }",
        "orng_inst_params": "(_out: u64, _n: u64) -> i32 { 0 }",
        "orng_inst_wants": "() -> u32 { 0 }",
        "orng_inst_text": "(_control: i32, _value: f64, _text: u64, _n: u64) -> i32 { 0 }",
        "orng_inst_parse": "(_control: i32, _text: u64, _n: u64, _value: u64, _value_n: u64) -> i32 { 0 }",
        "orng_inst_plain": "(_control: i32, _value: f64) -> f64 { 0.0 }",
        "orng_inst_norm": "(_control: i32, _value: f64) -> f64 { 0.0 }",
        "orng_inst_midi": "(_channel: i32, _number: i32) -> i32 { -1 }",
        "orng_inst_tail": "(_values: u64, _n: u64, _rate: f64) -> u32 { 0 }",
        "orng_inst_save": "(_values: u64, _n: u64, _data: u64, _size: u64) -> i32 { 0 }",
        "orng_inst_load": "(_values: u64, _n: u64, _data: u64, _size: u64) -> i32 { 0 }",
        "orng_inst_open": "(_rate: f64) -> u64 { 0 }",
        "orng_inst_close": "(_memory: u64) -> i32 { 0 }",
        "orng_inst_reset": "(_memory: u64) -> i32 { 0 }",
        "orng_inst_process": "(_memory: u64, _io: u64, _io_n: u64, _messages: u64, _messages_n: u64) -> i32 { 0 }",
        "orng_inst_actions": "(_memory: u64, _rows: u64, _rows_n: u64) -> i32 { 0 }",
        "orng_process_many": f"({audio}) -> i32 {{ 0 }}",
        "orng_process_held": f"(_memory: u64, {audio}) -> i32 {{ 0 }}",
        "orng_open": "(_rate: f64) -> u64 { 0 }",
        "orng_clear": "(_memory: u64) { }",
        "orng_close": "(_memory: u64) { }",
        "orng_tail": "(_rate: f64) -> u32 { 0 }",
        "orng_latency": "(_rate: f64) -> u32 { 0 }",
        "orng_wants": "() -> u32 { 0 }",
        "orng_block": f"(_memory: u64, {audio}, _parts: u64, _parts_n: u64) -> i32 {{ 0 }}",
        "orng_gesture": "(_dial: u64, _event: i32, _x: i32, _y: i32, _now: f64) -> u32 { 0 }",
        "orng_editor_size": "(_size: u64, _n: u64) -> i32 { 0 }",
        "orng_made": "(_host: u64, _n: u64) -> u64 { 0 }",
        "orng_gone": "(_made: u64) { }",
        "orng_join_sound": "(_made: u64, _memory: u64) { }",
        "orng_join_window": "(_made: u64, _window: u64) { }",
        "orng_let_go": "(_made: u64, _control: u32, _value: f64) { }",
        "orng_meters": "(_memory: u64, _state: u64, _state_n: u64, _to: u64, _to_n: u64) -> i32 { 0 }",
        "orng_paint_meters": "(_rgb: u64, _n: u64, _w: u32, _h: u32, _l: u32, _t: u32, _r: u32, _b: u32, _now: u64, _values: u64, _values_n: u64, _focus: i32, _meters: u64, _meters_n: u64) -> i32 { 0 }",
        "orng_focus": "(_event: i32, _x: i32, _y: i32, _now: i32) -> i32 { -1 }",
        "orng_paint_many": "(_rgb: u64, _n: u64, _w: u32, _h: u32, _values: u64, _values_n: u64, _focus: i32) -> i32 { 0 }",
        "orng_bounds": "(_index: i32, _points: u64, _n: u64) -> i32 { 0 }",
        "orng_paint_region": "(_rgb: u64, _n: u64, _w: u32, _h: u32, _l: u32, _t: u32, _r: u32, _b: u32, _now: u64, _values: u64, _values_n: u64, _focus: i32) -> i32 { 0 }",
        "orng_tick": "(_now: u64, _points: u64, _n: u64) -> i32 { 0 }",
        "orng_window_open": "(_data: u64) -> u64 { 0 }",
        "orng_window_close": "(_window: u64) { }",
        "orng_window_size": "(_window: u64, _size: u64, _n: u64) -> i32 { 0 }",
        "orng_window_event": "(_window: u64, _event: u64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64, _reply: u64) -> i32 { 0 }",
        "orng_window_paint": "(_window: u64, _rgb: u64, _n: u64, _w: u32, _h: u32, _l: u32, _t: u32, _r: u32, _b: u32, _scale: f64, _now: u64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64) -> i32 { 0 }",
        "orng_window_items": "(_window: u64, _to: u64, _n: u64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64) -> i32 { 0 }",
        "orng_window_act": "(_window: u64, _id: u32, _option: i32, _what: u32, _value: f64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64, _reply: u64) -> i32 { 0 }",
        "orng_paint": "(_rgb: u64, _n: u64, _width: u32, _height: u32, _value: f64) -> i32 { 0 }",
        "orng_doc_begin": "(_size: u64) -> u64 { 0 }",
        "orng_doc_feed": "(_loader: u64, _data: u64, _n: u64) -> i32 { 0 }",
        "orng_doc_end": "(_loader: u64, _keep: i32) -> u64 { 0 }",
        "orng_doc_size": "(_doc: u64) -> u64 { 0 }",
        "orng_doc_read": "(_doc: u64, _offset: u64, _out: u64, _n: u64) -> u64 { 0 }",
        "orng_doc_hold": "(_doc: u64) -> u64 { 0 }",
        "orng_doc_drop": "(_doc: u64) { }",
        "orng_doc_use": "(_memory: u64, _doc: u64) -> u64 { 0 }",
        "orng_doc_made": "(_memory: u64) -> u64 { 0 }",
        "orng_doc_back": "(_memory: u64, _doc: u64) { }",
        "orng_doc_seal": "(_memory: u64) -> u64 { 0 }",
        "orng_doc_edit": "(_doc: u64, _rows: u64, _n: u64) -> u64 { 0 }",
        "orng_doc_rows": "(_memory: u64, _rows: u64, _n: u64) { }",
        "orng_doc_steps": "() -> u32 { 0 }",
    }
    for symbol, body in optional.items():
        if symbol not in symbols:
            source += f'@c_fn("{symbol}") pub fn {symbol}{body}\n'
    (folder / "wrap.blood").write_text(source, encoding="utf-8")
    return root



def clap_wrap(folder, name, caps, memory, tail, life, doc, join, block, version, identifier, vendor):
    # entry.c holds the record a CLAP host looks up by name. Blood compiles it
    # into its own library, so the plug-in is one file. Gives the text of wrap.blood.
    def quoted(text):
        return text.replace("\\", "\\\\").replace('"', '\\"')
    shutil.copyfile(ROOT / "pkg/clap/edge/entry.c", folder / "entry.c")
    (folder / "package.blood").write_text(f"""Package {{
    name: "orng_wrap", version: "0.1.0", caps: [{caps}]
    ffi: Ffi {{ symbols: ["orng_*"], windows: Link {{ c_sources: ["entry.c"] }} }}
    deps: [
        Dep {{ name: "orng.native", allow_ffi: true }}, Dep {{ name: "orng.au", allow_ffi: true }}
        Dep {{ name: "orng.clap.edge", allow_ffi: true }}, Dep {{ name: "{name}", caps: [{caps}], allow_ffi: true }}
    ]
}}
""", encoding="utf-8")
    return f"""namespace orng_wrap
@export("orng_clap_init") pub fn init(ground: u64) -> bool {{
    provide {{ std.Unsafe, orng.native.Native, orng.native.Plugin, orng.clap.edge.Own }} {{
        orng.clap.edge.enter(ground, orng.native.Features {{
            memory: {str(memory).lower()}, tail: {str(tail).lower()}, life: {str(life).lower()}, touch: false, meters: false, editor: false
            many: false, part: false, meter_paint: false, tick: false, doc: {str(doc).lower()}
            edits: false, join: {str(join).lower()}, own_window: false, items: false, inst: false, block: {str(block).lower()}, window: c""
        }}, orng.clap.edge.Words {{ id: c"{identifier}", vendor: c"{quoted(vendor)}", version: c"{version}" }})
    }}
}}
@export("orng_clap_deinit") pub fn deinit(ground: u64) {{
    provide {{ std.Unsafe, orng.native.Native }} {{ orng.clap.edge.leave(ground) }}
}}
@export("orng_clap_factory") pub fn factory(ground: u64, id: u64) -> u64 {{
    provide {{ std.Unsafe, orng.native.Native }} {{ orng.clap.edge.factory(ground, id) }}
}}
"""

def bundle(stage, dist, name, project=ROOT):
    work = stage / name
    work.mkdir()
    header = work / "native.h"
    build(work, name, work / "look.dll", "--dev", "--target", "windows-x64",
          "--emit", "cdylib", "--emit-header", header, cwd=project)
    src = wrap(work, name, header, project)
    run("blood.exe", "pkg", "lock", "--offline", cwd=src)
    dll = work / "engine.dll"
    run("blood.exe", "build", "orng_wrap", "--offline", "--frozen", "--db", work / "wrap-db",
        "--release", "--target", "windows-x64", "--emit", "cdylib", "-o", dll, cwd=src)
    package = stage / (name + ".vst3")
    binary = package / "Contents/x86_64-win"
    resources = package / "Contents/Resources"
    notices = resources / "Licenses"
    binary.mkdir(parents=True)
    (notices / "Blood").mkdir(parents=True)
    for path in ("LICENSE", "STEINBERG-LICENSE.txt"):
        shutil.copyfile(ROOT / path, notices / path)
    # The licenses of the letters in orng.draw go with every copy.
    for path in sorted((ROOT / "pkg/draw").glob("OFL-*.txt")):
        shutil.copyfile(path, notices / path.name)
    for path in ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt"):
        shutil.copyfile(dist / path, notices / "Blood" / path)
    shutil.copyfile(dll, resources / dll.name)
    run("clang.exe", "-std=c11", "-O2", "-shared", EDGE / "windows-loader.c",
        "-Wl,/implib:edge.lib", "-o", binary / package.name, cwd=work)
    if name in ("glint", "duet", "plane") and (ROOT / "tests/window/windows.py").is_file():
        # Keep the plain Blood drawing for the independent window test.
        drawing = stage / (name + "-paint.dll")
        move(work / "look.dll", drawing)
        promote(drawing)
    return package


def clap(stage, dist, name, identifier, project=ROOT):
    # The same plug-in as one CLAP file, with its licenses in a folder beside it.
    work = stage / (name + "-clap")
    work.mkdir()
    header = work / "native.h"
    build(work, name, work / "look.dll", "--dev", "--target", "windows-x64",
          "--emit", "cdylib", "--emit-header", header, cwd=project)
    vendor = ENV.get("ORNG_CLAP_VENDOR") or re.search(
        r'^priv const VENDOR: \[u8\] = b"(.*)"$', (ROOT / "pkg/vst3/edge/factory.blood").read_text(encoding="utf-8"), re.M)[1]
    if not re.fullmatch(r"[A-Za-z0-9._-]+", identifier):
        sys.exit("The CLAP identifier is letters, digits, dots and dashes.")
    src = wrap(work, name, header, project, clap=(identifier, vendor))
    run("blood.exe", "pkg", "lock", "--offline", cwd=src)
    plug = stage / (name + ".clap")
    run("blood.exe", "build", "orng_wrap", "--offline", "--frozen", "--db", work / "wrap-db",
        "--release", "--target", "windows-x64", "--emit", "cdylib", "-o", plug, cwd=src)
    notices = stage / (name + ".clap.licenses")
    (notices / "Blood").mkdir(parents=True)
    shutil.copyfile(ROOT / "LICENSE", notices / "LICENSE")
    for path in ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt"):
        shutil.copyfile(dist / path, notices / "Blood" / path)
    return plug


def clap_host(stage):
    # tests/clap/host.c calls the plug-in the way a DAW does, with the VST3 beside it.
    host = stage / "clap-host.exe"
    run("clang.exe", "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS",
        "-I", ROOT / "tests", "-I", ROOT / "tests/au", ROOT / "tests/clap/host.c", ROOT / "tests/au/vst3.c",
        "-o", host, cwd=stage)
    return host


def clap_same(host, plug, vst3, identifier, *check):
    # All checks of the host, or the one that is named.
    result = subprocess.run([host, plug, vst3 / "Contents/x86_64-win" / vst3.name, identifier, *check],
                            capture_output=True, text=True, encoding="utf-8", errors="replace")
    lines = (result.stdout + result.stderr).splitlines()
    if result.returncode:
        print("\n".join(line for line in lines if "FAIL" in line or "not run" in line) or "\n".join(lines[-5:]))
        if result.returncode == 1:
            sys.exit(f"The CLAP plug-in and the VST3 of {plug.stem} disagree.")
        sys.exit(f"The CLAP plug-in of {plug.stem} did not get through the check (exit {result.returncode}).")
    for line in lines:
        if "not run" in line:
            print(line)


def clap_starter(stage, dist):
    vst3 = bundle(stage, dist, STARTER)
    plug = clap(stage, dist, STARTER, CLAP_ID)
    clap_same(clap_host(stage), plug, vst3, CLAP_ID)
    print("Same samples and the same saved bytes as the VST3.")
    promote(stage / (plug.name + ".licenses"))
    promote(plug)
    print(f"Its licenses are in {OUT / (plug.name + '.licenses')}. Give them along with the file.")
    print("To use it, copy it to %COMMONPROGRAMFILES%\\CLAP and rescan in your DAW. No DAW has loaded one yet.")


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


def staging(folder):
    # A rename keeps the original permissions. A private temporary directory
    # made by an administrator can leave the DAW unable to load the plug-in.
    path = folder / ("run." + secrets.token_hex(6))
    path.mkdir()
    WORK.append(path)
    return path


def put_away():
    # A DAW that scans the build folder must find only finished plug-ins. Work
    # copies stay when a build stops early or something held one of them. The
    # module inside a bundle ends in .vst3 as well, so it is renamed first. A
    # CLAP plug-in is one file that ends in .clap.
    for folder in WORK:
        held = None
        # os.walk passes over a folder it cannot list. Path.rglob stops there before Python 3.12.
        found = [Path(at) / name for at, folders, files in os.walk(folder) for name in folders + files if name.endswith((".vst3", ".clap"))]
        for path in sorted(found, key=lambda p: len(p.parts), reverse=True):
            if held and path in held.parents:
                continue
            try:
                move(path, path.with_name(path.name + ".old"))
            except OSError:
                held = path
                print("Another program still holds", path)
                print("Close it and delete", folder, "so that no DAW finds this work copy.")
    WORK.clear()


def place(source, target):
    # The host can leave the new bundle readable but locked against renaming.
    # In that case finish a second copy out of sight, then rename it in one go.
    try:
        move(source, target)
    except OSError as error:
        if getattr(error, "winerror", None) not in (5, 32, 33) or not source.is_dir() or target.exists():
            raise
        copy = staging(target.parent)
        shutil.copytree(source, copy, dirs_exist_ok=True)
        move(copy, target)


def promote(path, folder=OUT):
    dest = folder / path.name
    previous = path.parent / ("previous-" + path.name + ".old")
    if dest.exists():
        move(dest, previous)
    try:
        place(path, dest)
    except BaseException:
        if previous.exists() and not dest.exists():
            try:
                move(previous, dest)
            except OSError:
                print("The last good plug-in could not go back to", dest)
                print("It is in", previous, "and the module inside now ends in .vst3.old." if previous.is_dir() else "under that name.")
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


def life(stage, dist):
    # A test plug-in tells this host what name it heard and when it was released.
    project = stage / "life-kit"
    members = ("pkg/native", "pkg/web", "pkg/vst3/exporter", "pkg/vst3/edge")
    for member in members:
        shutil.copytree(ROOT / member, project / member)
    shutil.copytree(ROOT / "tests/life/teller", project / "teller")
    names = ", ".join(f'"{name}"' for name in (*members, "teller"))
    (project / "workspace.blood").write_text(
        f'Workspace {{ members: [{names}], toolchain: "0.0.30" }}\n', encoding="ascii")
    run("blood.exe", "pkg", "lock", "--offline", cwd=project)
    plugin = bundle(stage, dist, "teller", project)
    driver = stage / "life.exe"
    run("clang.exe", "-std=gnu11", "-Wall", "-Wextra", "-Werror", ROOT / "tests/life/life.c",
        "-o", driver, cwd=stage)
    run(driver, plugin / "Contents/x86_64-win/teller.vst3")


def doc(stage, dist):
    # A plug-in's own data beside its controls: saved, loaded, three threads at once, as tests/doc/run.sh.
    project = stage / "doc-kit"
    members = ("pkg/native", "pkg/web", "pkg/vst3/exporter", "pkg/vst3/edge")
    for member in members:
        shutil.copytree(ROOT / member, project / member)
    shutil.copytree(ROOT / "tests/doc/tape", project / "tape")
    names = ", ".join(f'"{name}"' for name in (*members, "tape"))
    (project / "workspace.blood").write_text(
        f'Workspace {{ members: [{names}], toolchain: "0.0.30" }}\n', encoding="ascii")
    run("blood.exe", "pkg", "lock", "--offline", cwd=project)
    plugin = bundle(stage, dist, "tape", project) / "Contents/x86_64-win/tape.vst3"
    driver = stage / "doc.exe"
    run("clang.exe", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS",
        ROOT / "tests/doc/doc.c", "-o", driver, cwd=stage)
    run(driver, plugin, "4000", "8")
    run(driver, plugin, "write", stage / "doc.song")
    run(driver, plugin, "open", stage / "doc.song")
    # The same list on the tape recorder that can be edited: its takes go another way through the edge.
    # Its window with the steps back and forward is tested on a Mac, tests/doc/steps.sh.
    shutil.copyfile(ROOT / "tests/doc/steps/edits.blood", project / "tape/edits.blood")
    listed = (ROOT / "tests/doc/steps/package.blood").read_text(encoding="utf-8")
    listed = "".join(line for line in listed.splitlines(keepends=True) if "orng_window_open" not in line)
    (project / "tape/package.blood").write_text(listed, encoding="utf-8")
    edited = stage / "edited"
    edited.mkdir()
    plugin = bundle(edited, dist, "tape", project) / "Contents/x86_64-win/tape.vst3"
    wrapped = (edited / "tape").rglob("*.blood")
    if not any("edits: true" in path.read_text(encoding="utf-8") for path in wrapped):
        raise SystemExit("The tape recorder with orng_doc_edit was built without it.")
    run(driver, plugin, "4000", "8")


def inst(stage, dist):
    # An instrument that hears everything, as tests/inst/run.sh, without its window.
    project = stage / "inst-kit"
    members = ("pkg/native", "pkg/web", "pkg/vst3/exporter", "pkg/vst3/edge")
    for member in members:
        shutil.copytree(ROOT / member, project / member)
    shutil.copytree(ROOT / "tests/inst/witness", project / "witness")
    names = ", ".join(f'"{name}"' for name in (*members, "witness"))
    (project / "workspace.blood").write_text(
        f'Workspace {{ members: [{names}], toolchain: "0.0.30" }}\n', encoding="ascii")
    run("blood.exe", "pkg", "lock", "--offline", cwd=project)
    plugin = bundle(stage, dist, "witness", project) / "Contents/x86_64-win/witness.vst3"
    driver = stage / "inst.exe"
    run("clang.exe", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS",
        ROOT / "tests/inst/inst.c", "-o", driver, cwd=stage)
    run(driver, plugin)


def doc_clap(stage, dist, host):
    # The same tape recorder as a CLAP plug-in, beside the VST3 that doc() built: a take in
    # both, the song in both directions, and a random walk through songs, as tests/clap/run.sh.
    project = stage / "doc-kit"
    for member in ("pkg/au", "pkg/clap/edge"):  # pkg/au brings pkg/au/edge with it
        shutil.copytree(ROOT / member, project / member)
    workspace = project / "workspace.blood"
    text = workspace.read_text(encoding="ascii")
    workspace.write_text(text.replace('members: [', 'members: ["pkg/au", "pkg/au/edge", "pkg/clap/edge", ', 1), encoding="ascii")
    run("blood.exe", "pkg", "lock", "--offline", cwd=project)
    plug = clap(stage, dist, "tape", "org.example.tape", project)
    for check in ((), ("saved-data",), ("random-songs",)):
        clap_same(host, plug, stage / "tape.vst3", "org.example.tape", *check)
    print("The tape recorder as a CLAP plug-in: its recording is saved and loaded as in the VST3.")


def life_clap(stage, dist, host):
    # The same teller as a CLAP plug-in, beside the VST3 that life() built: it is told once
    # when a plug-in begins, with the host's name, and once when it ends, as tests/clap/run.sh.
    project = stage / "life-kit"
    for member in ("pkg/au", "pkg/clap/edge"):  # pkg/au brings pkg/au/edge with it
        shutil.copytree(ROOT / member, project / member)
    workspace = project / "workspace.blood"
    text = workspace.read_text(encoding="ascii")
    workspace.write_text(text.replace('members: [', 'members: ["pkg/au", "pkg/au/edge", "pkg/clap/edge", ', 1), encoding="ascii")
    run("blood.exe", "pkg", "lock", "--offline", cwd=project)
    plug = clap(stage, dist, "teller", "org.example.teller", project)
    for check in ((), ("life",)):
        clap_same(host, plug, stage / "teller.vst3", "org.example.teller", *check)
    print("The teller as a CLAP plug-in: it is told when a plug-in begins and when it ends.")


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
    print("Play build\\hear\\1-before.wav and 2-after.wav, or sound.wav of an instrument. notes.txt lists what a plug-in only for notes sends. picture.png shows what changed.")
    print("Nothing was opened. AGENTS.md says how to finish with your person.")


def checks(stage):
    run("blood.exe", "lint", "--frozen", "--db", stage / "lint-db")
    # With --release as in check.sh: it stops at a wrong index, an overflow and a division by zero too.
    run("blood.exe", "test", "--release", "--engine", "native", "--offline", "--frozen", "--db", stage / "test-db")
    run(sys.executable, "-I", "tests/unload/run.py", OUT / "dualgain.vst3")
    run(sys.executable, "-I", "tests/save/windows.py", stage / "save", OUT / "dualgain.vst3",
        OUT / "listen/glint.vst3", OUT / "listen/stairwell.vst3")
    run(sys.executable, "-I", "tests/new/run.py")
    run(sys.executable, "-I", "tests/place/run.py")
    run(sys.executable, "-I", "tests/git/run.py")
    run(sys.executable, "-I", "tests/give/run.py")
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
    with ThreadPoolExecutor(max_workers=1 if ENV["BLOOD_JOBS"] == "1" else 3) as pool:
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
    group.add_argument("--clap", action="store_true", help="build a CLAP plug-in and compare it with the VST3")
    parser.set_defaults(listen=False, check=False, duet=False, plane=False)
    if (ROOT / "examples/listen").is_dir():
        group.add_argument("--listen", action="store_true", help="build Glint and Stairwell and render audio")
        group.add_argument("--duet", action="store_true", help="build Duet with two knobs and a switch")
        group.add_argument("--plane", action="store_true", help="build Plane, that owns its whole window")
        group.add_argument("--check", action="store_true", help="run all workspace checks")
    args = parser.parse_args()
    dist = setup()
    if OUT.resolve() != OUT:
        sys.exit("Use a local build directory, not a junction or symbolic link.")
    OUT.mkdir(exist_ok=True)
    stage = staging(OUT)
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
    if args.clap:
        return clap_starter(stage, dist)
    if args.check:
        run(sys.executable, "-I", "tests/native/run.py")
        run(sys.executable, "-I", "tests/native/callbacks.py")
        run(sys.executable, "-I", "tests/rude/windows.py", stage / "rude")
    if args.duet or args.check:
        promote(bundle(stage, dist, "duet"))
    if args.plane or args.check:
        promote(bundle(stage, dist, "plane"))
    if not args.listen and not args.duet and not args.plane:
        starter(stage, dist, args.test or args.check)
        hear(stage)
    if args.listen or args.check:
        listen(stage, dist)
    if args.check:
        life(stage, dist)
        doc(stage, dist)
        inst(stage, dist)
        checks(stage)
        # The examples as CLAP plug-ins: an effect with memory and an instrument.
        host = clap_host(stage)
        for name in ("stairwell", "glint"):
            clap_same(host, clap(stage, dist, name, "music.jalopy.orng." + name), OUT / "listen" / (name + ".vst3"), "music.jalopy.orng." + name)
            print(f"{name} as a CLAP plug-in: same samples and the same saved bytes as the VST3.")
        doc_clap(stage, dist, host)
        life_clap(stage, dist, host)


if __name__ == "__main__":
    try:
        try:
            main()
        finally:
            put_away()
    except subprocess.CalledProcessError as error:
        sys.exit(f"Failed ({error.returncode}): {error.cmd[0]}. See the first error above.")
    except OSError as error:
        sys.exit(f"{error}\nUse a short, writable local folder. Close any DAW using the previous build.")
