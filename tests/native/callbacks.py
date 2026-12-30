"""python3 tests/native/callbacks.py   Do Mac, Linux and Windows fill in for the same functions?
What a plug-in may leave out gets a stand-in, from bundle.sh or from windows.py. Each has to take and give
what pkg/native/native.blood says the edge calls. A wrong one links all the same and reads the wrong registers.
"""
import ast
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[2]
read = lambda name: (root / name).read_text(encoding="utf-8")
ALWAYS = {"orng_describe", "orng_controls", "orng_text", "orng_packet"}  # no plug-in may leave these out

def shape(parameters, result):
    """The machine's view: a list is an address and a count, a record an address."""
    kinds = []
    for one in re.split(r",(?![^\[]*\])", parameters):
        if one.strip():
            kind = one.split(":", 1)[1].strip()
            plain = kind if kind in ("u32", "i32", "f64") else "u64"
            kinds += ["u64", "u64"] if kind.startswith("[") and "@ptr" not in one else [plain]
    return " ".join(kinds) + " -> " + (result or "nothing")

def standin(text):
    m = re.fullmatch(r"\((.*?)\)\s*(?:-> (\w+) )?\{ ?(.*?) ?\}", text.strip(), re.S)
    return shape(m[1], m[2]), m[3]

service = re.search(r"pub extern service Plugin \{\n(.*?)\n\}", read("pkg/native/native.blood"), re.S)[1]
contract, bad = {}, []
for parameters, result, name in re.findall(r'\bfn \w+\(([^)]*)\)(?: -> (\w+))? = "(orng_\w+)"', service):
    if contract.setdefault(name, shape(parameters, result)) != shape(parameters, result):
        bad.append(f"native.blood declares {name} in two shapes.")

script = read("pkg/vst3/edge/bundle.sh")
sound = re.search(r"^sound='([^']*)'", script, re.M)[1]
lists = {"bundle.sh": {}, "windows.py": {}}
for name, _, parameters, body in re.findall(r"""^stub (orng_\w+) (['"])(.*?)\2 '([^']*)'$""", script, re.M):
    lists["bundle.sh"][name] = standin(f"({parameters.replace('$sound', sound)}) {body}")
wrap = next(f for f in ast.parse(read("windows.py")).body if isinstance(f, ast.FunctionDef) and f.name == "wrap")
seen = {}
for line in wrap.body:
    if isinstance(line, ast.Assign) and getattr(line.targets[0], "id", "") in ("audio", "optional"):
        exec(compile(ast.Module([line], []), "windows.py", "exec"), {}, seen)
for name, text in seen["optional"].items():
    lists["windows.py"][name] = standin(text)

for where, have in lists.items():
    bad += [f"{where} has no stand-in for {name}." for name in contract if name not in have and name not in ALWAYS]
    bad += [f"{where} has a stand-in for {name}, which the edge never calls." for name in have if name not in contract]
    bad += [f"{where}, {name}: {have[name][0]}. The edge calls {contract[name]}." for name in have if name in contract and have[name][0] != contract[name]]
both = set(lists["bundle.sh"]) & set(lists["windows.py"])
bad += [f"{name} answers {lists['bundle.sh'][name][1]!r} on Mac and Linux, {lists['windows.py'][name][1]!r} on Windows."
        for name in sorted(both) if lists["bundle.sh"][name][1] != lists["windows.py"][name][1]]
if len(both) < 19:
    bad.append(f"Found only {len(both)} stand-ins that both have. Has one of the lists another form now?")
print("\n".join(bad) or f"{len(both)} stand-ins, the same on every system and as the edge calls them.")
sys.exit(1 if bad else 0)
