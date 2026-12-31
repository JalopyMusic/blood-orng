"""Change just the browser companion. Never send a network request with a check removed."""
from pathlib import Path
import shutil
import subprocess
import sys

work = Path(sys.argv[1])
tested = work / "probe.vst3"
shutil.copytree(work / "build/duet.vst3", tested)
lib = tested / "Contents/Frameworks/owb.dylib"
source = Path("pkg/web/mac.m").read_text()

def replace(text, old, new):
    if text.count(old) != 1:
        raise RuntimeError("Missing fault site " + old)
    return text.replace(old, new)

def probe(name, text, case, failure):
    unit = work / "probe.m"
    unit.write_text(text)
    subprocess.run(["clang", "-dynamiclib", "-fobjc-arc", "-DPage=OwbTest_Probe",
        "-framework", "AppKit", "-framework", "WebKit", unit, "-o", lib], check=True)
    for target in (lib, tested):
        subprocess.run(["codesign", "--force", "--sign", "-", target], check=True)
    test = subprocess.run([work / "host", tested, case], capture_output=True, text=True, timeout=35)
    (work / (name + ".log")).write_text(test.stdout + test.stderr)
    if test.returncode != (1 if failure else 0) or failure not in test.stderr:
        sys.exit("Unexpected result in " + name + ".log")
    print(name, "caught" if failure else "passed")

# A temporary rule denies an otherwise allowed local stylesheet. The test
# can observe this even though the ordinary CSP already blocks remote loads.
where = source.index(']";', source.index("static NSString *const rule="))
extra = r',{\"trigger\":{\"url-filter\":\"^owb://bundle/main.css\"},\"action\":{\"type\":\"block\"}}'
blocks_css = source[:where] + extra + source[where:]
probe("rule", blocks_css, "rule", "")
probe("missing-rule", replace(blocks_css, "[cfg.userContentController addContentRuleList:rules];", ""),
      "rule", "styleBlocked")
probe("missing-policy", replace(source, "http-equiv=\\\"Content-Security-Policy", "data-test=\\\"Content-Security-Policy"),
      "policy", "inlineBlocked")
probe("missing-cancel", replace(source, "call(view,6,0,0,NULL);", ""), "failure", "said(")
