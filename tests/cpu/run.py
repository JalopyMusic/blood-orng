"""python3 -EsB tests/cpu/run.py PLUGIN.vst3 ...
Linux on x86_64: a plug-in has to run on every x86-64 processor, not only on ones like the builder's.
Counts the instructions that came later, such as AVX, in each finished file. Any at all is a failure,
because nothing in the kit asks the processor first."""
import pathlib, re, subprocess, sys, tempfile

LATER = re.compile(r"""v(?!er[rw]\b)\w+                              # AVX, AVX2, FMA, AVX-512
    | (andn|bextr|blsi|blsmsk|blsr|bzhi|mulx|pdep|pext|rorx|sarx|shlx|shrx|lzcnt|popcnt|movbe)[lqw]?
    | (addsub|hadd|hsub)p[sd] | mov(ddup|shdup|sldup) | lddqu       # SSE3
    | pabs[bwd] | palignr | pshufb | pmulhrsw | pmaddubsw | psign[bwd] | ph(add|sub)(w|d|sw)
    | p?blendv?(p[sd]|w|b) | round[ps][sd] | dpp[sd] | insertps | extractps | p(insr|extr)[bdq]
    | pm(ax|in)(sb|sd|uw|ud) | pmov[sz]x\w+ | pmul(ld|dq) | pcmpeqq | pcmpgtq | packusdw | ptest | crc32\w?
    """, re.X)

def count(file):
    text = subprocess.run(["objdump", "-d", "--no-show-raw-insn", str(file)], check=True, capture_output=True, text=True).stdout
    names = [line.split("\t")[1].split()[0] for line in text.splitlines() if line.count("\t") and line.split("\t")[1].strip()]
    if len(names) < 5: raise SystemExit(f"objdump found no code in {file}.")
    return len(names), sorted({n for n in names if LATER.fullmatch(n)}), sum(bool(LATER.fullmatch(n)) for n in names)

with tempfile.TemporaryDirectory() as folder:
    # The same lines for an old and a new processor: only the second may be noticed.
    source = pathlib.Path(folder, "add.c")
    source.write_text("void add(double *a, const double *b) { for (int i = 0; i < 64; i++) a[i] = a[i] * b[i] + b[i]; }\n")
    for cpu, seen in (("x86-64", False), ("x86-64-v3", True)):
        subprocess.run(["clang", "-O2", "-march=" + cpu, "-c", source, "-o", folder + "/add.o"], check=True)
        if bool(count(folder + "/add.o")[2]) != seen: raise SystemExit(f"This check misjudges code made for {cpu}.")

bad = False
for bundle in map(pathlib.Path, sys.argv[1:]):
    file = bundle / "Contents/x86_64-linux" / (bundle.stem + ".so")
    total, names, later = count(file)
    print(f"{bundle.name}: {total} instructions, {later} that older processors lack" + (": " + " ".join(names[:12]) if names else ""))
    bad |= later > 0
if len(sys.argv) < 2: raise SystemExit(__doc__)
sys.exit(bad)
