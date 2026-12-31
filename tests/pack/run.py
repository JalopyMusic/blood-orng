"""pack.sh without a certificate: stand-ins for the tools that sign and ask Apple, the real ones for the rest.
python3 -EsB tests/pack/run.py PROJECT     PROJECT has universal builds of both formats in build/, on a Mac."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

project = Path(sys.argv[1]).resolve()
kit = Path(__file__).resolve().parents[2]
WHO = "Jane O'Doe & Co (AB12CD34EF)"
SHIMS = {
    "security": 'cat "$SHIM/identities"\n',
    # Sign for this Mac only, and write down what was asked for.
    "codesign": 'echo "codesign $*" >> "$SHIM/log"\nlast= who=; for a in "$@"; do test "$last" = --sign && who=$a; last=$a; done\n'
                'case "$who" in Developer*) exec /usr/bin/codesign --force --sign - "$last" ;; *) exec /usr/bin/codesign "$@" ;; esac\n',
    "productbuild": 'echo "productbuild $*" >> "$SHIM/log"\nn=$#; while test $n -gt 0; do a=$1; shift; n=$((n-1)); case "$a" in --timestamp) ;; --sign) shift; n=$((n-1)) ;; *) set -- "$@" "$a" ;; esac; done\n'
                    'exec /usr/bin/productbuild "$@"\n',
    "pkgutil": 'echo "pkgutil $*" >> "$SHIM/log"\ncase "$1" in --check-signature) ;; *) exec /usr/sbin/pkgutil "$@" ;; esac\n',
    # As on macOS 15: its error comes where the answer belongs. macOS 26 keeps the two apart.
    "plutil": 'exec /usr/bin/plutil "$@" 2>&1\n',
    "spctl": 'echo "spctl $*" >> "$SHIM/log"\n',
    "xcrun": 'echo "xcrun $*" >> "$SHIM/log"\ncase "$1 $2" in "notarytool submit") cat "$SHIM/answer" ;; "notarytool history") cat "$SHIM/profile"; test ! -s "$SHIM/profile" ;; "notarytool log") echo "the binary is not signed" ;; "stapler "*) ;; *) exec /usr/bin/xcrun "$@" ;; esac\n',
}
passed = 0


def check(name, good, seen=""):
    global passed
    if not good:
        sys.exit(f"{name}: not as expected.\n{seen}")
    passed += 1


with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    copy = root / "a project"
    pkg = (project / "build.sh").read_text().split("\npkg=")[1].split("\n")[0]
    for part in ("starter", f"build/{pkg}.vst3", f"build/{pkg}.component"):
        shutil.copytree(project / part, copy / part, symlinks=True)
    text = (kit / "pack.sh").read_text()
    text = text.replace("pkg=dualgain", f"pkg={pkg}").replace('title="Dual Gain"', 'title="Fuzz & Son\'s No. 2"').replace("music.jalopy.orng.dualgain", "com.example.fuzz")
    (copy / "pack.sh").write_text(text)
    (copy / "ABOUT.txt").write_text("Fuzz: how rough it gets, für Émile\n", encoding="utf-8")
    shims = root / "shims"
    shims.mkdir()
    for name, body in SHIMS.items():
        (shims / name).write_text("#!/bin/sh\n" + body)
        (shims / name).chmod(0o755)
    both = f'  1) AAAA "Developer ID Application: {WHO}"\n  2) BBBB "Developer ID Installer: {WHO}"\n     2 valid identities found\n'

    def pack(*args, identities=both, answer='{"id":"12","status":"Accepted","message":"ok"}', profile="", keep=False):
        (shims / "profile").write_text(profile)
        (shims / "identities").write_text(identities)
        (shims / "answer").write_text(answer)
        (shims / "log").write_text("")
        for old in [*(copy / "build").glob("*.zip"), *(copy / "build").glob("*.pkg")]:
            if not keep:
                old.unlink()
        env = dict(os.environ, PATH=f"{shims}:{os.environ['PATH']}", SHIM=str(shims))
        r = subprocess.run(["sh", "pack.sh", "--as-built", *args], cwd=copy, env=env, capture_output=True, text=True)
        made = [p for p in (copy / "build").iterdir() if p.suffix in (".zip", ".pkg")]
        return r.returncode, r.stdout + r.stderr, made, (shims / "log").read_text()

    version = subprocess.check_output(["plutil", "-extract", "CFBundleShortVersionString", "raw", copy / f"build/{pkg}.vst3/Contents/Info.plist"], text=True).strip()
    signed = ("--certificate", WHO, "--notary", "my-profile")
    bundle = copy / f"build/{pkg}.vst3"
    library = bundle / "Contents/Frameworks/owb.dylib"

    def check_signatures(log, unit):
        command = f"codesign --force --timestamp --options runtime --sign Developer ID Application: {WHO} "
        calls = [line for line in log.splitlines() if line.startswith(command)]
        check("signed with both certificates", len(calls) == 1 + unit + library.is_file()
              and f"--timestamp --sign Developer ID Installer: {WHO}" in log, log)
        if library.is_file():
            targets = [line.split(".vst3", 1)[1] for line in calls if ".vst3" in line]
            check("signed the library before the plug-in", targets == ["/Contents/Frameworks/owb.dylib", ""], log)

    # A project from somebody who lets nobody else read their files.
    subprocess.run(["chmod", "-R", "go=", copy / "build"], check=True)
    os.umask(0o077)
    # What a browser or a sync program leaves on a file.
    subprocess.run(["xattr", "-w", "com.example.from", "https://example.com/private", copy / f"build/{pkg}.vst3/Contents/MacOS/{pkg}"], check=True)
    code, out, made, log = pack()
    check("the zip for a friend", code == 0 and [p.name for p in made] == [f"Fuzz & Son's No. 2 {version}.zip"] and "macOS will refuse it" in out, out)
    subprocess.run(["ditto", "-x", "-k", made[0], root / "friend"], check=True)
    inside = root / f"friend/Fuzz & Son's No. 2 {version}"
    names = [f"Fuzz & Son's No. 2.{kind}" for kind in ("component", "vst3")]
    subprocess.run(["/usr/bin/codesign", "--verify", "--deep", "--strict", *(inside / n for n in names)], check=True)
    check("only three things in the zip", sorted(p.name for p in inside.iterdir()) == [*names, "Read me first.txt"])
    rights = [x for x in subprocess.check_output(["zipinfo", made[0]], text=True).splitlines() if x[:1] in "d-"]
    check("the friend can read all of it", len(rights) > 5 and all(x[4] == x[7] == "r" for x in rights), "\n".join(rights))
    check("the maker's words for the friend", "für Émile" in (inside / "Read me first.txt").read_text(encoding="utf-8"))
    # The line that the friend pastes has to work for this name.
    home = root / "friend home"
    lines = [x.strip() for x in (inside / "Read me first.txt").read_text().splitlines() if "xattr" in x]
    for name, place, line in zip(names, ("Components", "VST3"), lines):
        there = home / "Library/Audio/Plug-Ins" / place
        there.mkdir(parents=True)
        subprocess.run(["ditto", inside / name, there / name], check=True)
        subprocess.run(["xattr", "-wr", "com.apple.quarantine", "0081;0;Safari;", there / name], check=True)
        subprocess.run(["/bin/zsh", "-fc", line], env=dict(os.environ, HOME=str(home)), check=True)
        left = subprocess.check_output(["xattr", "-r", there], text=True)
        check(f"the pasted line takes the mark away in {place}", "quarantine" not in left, left)

    for args in ((), signed):
        stamp = pack(*args)[2][0].stat()
        code, out, made, log = pack(*args, keep=True)
        check("never replaces what was packed", code != 0 and len(made) == 1 and "is there already. Raise the version" in out and "codesign" not in log, out)
        check("and leaves it as it was", (stamp.st_ino, stamp.st_mtime_ns) == (made[0].stat().st_ino, made[0].stat().st_mtime_ns))

    code, out, made, log = pack(*signed)
    check("the installer", code == 0 and [p.suffix for p in made] == [".pkg"] and "checked by Apple" in out, out)
    check("leaves nothing lying about", not [*(copy / "build").glob("pack.*")])
    check_signatures(log, True)
    check("asked Apple, stapled and assessed", all(x in log for x in ("notarytool submit", "--keychain-profile my-profile --wait", "stapler staple", "stapler validate", "spctl --assess --type install")), log)
    subprocess.run(["/usr/bin/xar", f"--dump-toc={root / 'list.xml'}", "-f", made[0]], check=True)
    listed = (root / "list.xml").read_text()
    login = subprocess.check_output(["id", "-un"], text=True).strip()
    check("no login name in the installer", login == "root" or f"<user>{login}</user>" not in listed, listed)
    subprocess.run(["/usr/sbin/pkgutil", "--expand-full", made[0], root / "open"], check=True)
    info = (root / "open/part.pkg/PackageInfo").read_text()
    rights = subprocess.check_output(["lsbom", "-p", "MUGf", root / "open/part.pkg/Bom"], text=True)
    check("everybody can open the folders and read the files", len(rights.splitlines()) > 5 and all(r.startswith(("drwxr-xr-x", "-rwxr-xr-x", "-rw-r--r--")) for r in rights.splitlines()), rights)
    check("goes to the shared plug-in folder", 'install-location="/Library/Audio/Plug-Ins"' in info and 'identifier="com.example.fuzz.pkg"' in info, info)
    check("never follows an older copy elsewhere", "<relocate/>" in info or "<relocate>" not in info, info)
    check("replaces whatever version is there", "<bundle-version/>" in info, info)
    check("the installer with both says nothing against Logic", "Logic" not in next((root / "open/Resources").glob("**/end.txt")).read_text(encoding="utf-8"))
    check("the maker's words in the installer", "about.txt" in (root / "open/Distribution").read_text() and [*(root / "open/Resources").glob("**/about.txt")])
    marks = subprocess.check_output(["/usr/bin/xattr", "-r", root / "open/part.pkg/Payload"], text=True)
    check("no marks of files go along", "com.example.from" not in marks, marks)
    for name, place in zip(names, ("Components", "VST3")):
        check(f"carries the one for {place}", (root / f"open/part.pkg/Payload/{place}/{name}/Contents/MacOS/{pkg}").is_file())

    code, out, made, log = pack("--certificate", f"Developer ID Application: {WHO}", "--notary", "my-profile")
    check("the whole name of the certificate works too", code == 0 and len(made) == 1, out)
    for name, args, more, words in (
        ("no such certificate", signed, dict(identities="     0 valid identities found\n"), 'no certificate "Developer ID Application'),
        ("only one of the two", signed, dict(identities=both.splitlines()[0]), 'no certificate "Developer ID Installer'),
        ("Apple says no", signed, dict(answer='{"id":"12","status":"Invalid"}'), "Apple did not accept it: Invalid"),
        ("no answer from Apple", signed, dict(answer="Error: HTTP status code: 401"), "Apple did not accept it: no answer. Nothing to send was made.\nError: HTTP status code: 401"),
        ("a mistyped profile", signed, dict(profile="Error: No Keychain password item found for profile: my-profile"), "store-credentials"),
        ("a certificate alone", signed[:2], {}, "Give --notary"),
        ("a profile alone", signed[2:], {}, "Give --certificate"),
        ("two empty names", ("--certificate", "", "--notary", ""), {}, "name after --certificate is empty"),
        ("an empty profile", (*signed[:3], ""), {}, "name after --notary is empty"),
        ("a password", ("--password", "x"), {}, "--certificate"),
    ):
        code, out, made, log = pack(*args, **more)
        check(name, code != 0 and not made and words in out, out)
        check(name + ", asks for Apple's reasons only with a number", ("notarytool log 12 " in log) == (name == "Apple says no") and log.count("notarytool log") < 2, log)
        check(name + ", nothing signed", name.startswith(("Apple", "no answer")) or "codesign" not in log, log)
    note = copy / f"build/{pkg}.vst3/Contents/Resources/NOT-CHECKED.txt"
    note.write_text("x")
    code, out, made, log = pack()
    check("a quick build", code != 0 and not made and "nobody checked" in out, out)
    note.unlink()
    package = copy / "starter/package.blood"
    package.write_text(package.read_text().replace(f'"{version}"', '"9.9.9"'))
    code, out, made, log = pack()
    check("a build of another version", code != 0 and not made and "9.9.9" in out, out)
    package.write_text(package.read_text().replace('"9.9.9"', f'"{version}"'))
    # Exercise a real nested library even when the supplied project has no page.
    if not library.is_file():
        subprocess.run(["sh", "pkg/web/pack.sh", "examples/duet/web", bundle / "Contents", "PackTest", "universal"],
                       cwd=kit, check=True)
        subprocess.run(["/usr/bin/codesign", "--force", "--sign", "-", bundle], check=True)
        code, out, made, log = pack(*signed)
        check("the installer with a page", code == 0, out)
        check_signatures(log, True)
    shutil.rmtree(copy / f"build/{pkg}.component")
    for args in ((), signed):
        code, out, made, log = pack("--vst3-only", *args)
        check("the VST3 alone", code == 0 and len(made) == 1, out)
        alone = root / f"alone{len(args)}"
        if args:
            check_signatures(log, False)
            subprocess.run(["/usr/sbin/pkgutil", "--expand-full", made[0], alone], check=True)
            words = next(alone.glob("Resources/**/end.txt")).read_text(encoding="utf-8")
            check("says what to remove", "Components" not in words, words)
            check("the installer says that Logic cannot", "does not work in Logic" in words, words)
        else:
            subprocess.run(["ditto", "-x", "-k", made[0], alone], check=True)
            words = next(alone.glob("*/Read me first.txt")).read_text(encoding="utf-8")
            check("says that Logic cannot", "does not work in Logic" in words and "omponent" not in words and words.count("xattr") == 1, words)
        check("no Audio Unit in it", [*alone.rglob("*.vst3")] and not [*alone.rglob("*.component")])
    code, out, made, log = pack()
    check("no Audio Unit", code != 0 and not made and f"There is no build/{pkg}.component" in out, out)
    # Without --deep codesign calls the bundle good, although its library was changed after signing.
    whole = library.read_bytes()
    at = whole.rindex(b"OwbPage_")
    library.write_bytes(whole[:at] + b"X" + whole[at + 1:])
    code, out, made, log = pack("--vst3-only")
    check("library changed after signing", code != 0 and not made and "have been modified" in out, out)
    library.write_bytes(whole)
    subprocess.run(["lipo", library, "-thin", "arm64", "-output", root / "thin.dylib"], check=True)
    (root / "thin.dylib").replace(library)
    code, out, made, log = pack("--vst3-only", *signed)
    check("library missing Intel", code != 0 and not made and "owb.dylib leaves out Intel" in out and "codesign" not in log, out)
print(f"pack.sh: {passed} things as they should be.")
