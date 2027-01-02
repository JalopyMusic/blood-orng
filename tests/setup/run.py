"""Run the standalone installer and build helper offline in disposable homes."""
from pathlib import Path
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

root = Path(__file__).resolve().parents[2]
shell = shutil.which("dash") or "/bin/sh"
installer = (root / "get.sh").read_text()
helper = (root / "compiler.sh").read_text()
version = re.search(r'kit="\$HOME/blood-([^"]+)"', installer)[1]


def program(path, body):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\nset -eu\n" + body + "\n")
    path.chmod(0o755)


def compiler(path, number, banner="clang version"):
    program(path, f"""case "$1" in
    --version) echo "{banner} {number}.0.0" ;;
    -dumpversion) echo {number}.0.0 ;;
    -fuse-ld=lld)
        echo "$0" >> "$HOME/compiles"
        case "${{FAIL:-}}" in
            INT|HUP|TERM) kill -s "$FAIL" "$PPID" ;;
            broken) exit 1 ;;
        esac ;;
    *) exit 2 ;;
esac""")


def fixture(folder):
    home = folder / "home #1 & audio"
    tools = folder / "bin"
    home.mkdir()
    blood = folder / ("blood-" + version)
    program(blood / "blood", f'echo "blood {version} fixture"')
    (blood / "std-store").mkdir()
    for name in ("LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt"):
        (blood / name).touch()
    archive = folder / "release.tar.gz"
    with tarfile.open(archive, "w:gz") as tar:
        tar.add(blood, arcname=".")
    # The tiny local release goes through the real hash and extraction steps.
    # Hide the runner's system LLVM installs from the fake Linux environment.
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    standalone = re.sub(r"sum=[0-9a-f]{64}", "sum=" + digest, installer)
    def isolated(text):
        return text.replace("in /usr/lib/llvm-", 'in "$HOME/system"/usr/lib/llvm-')
    (folder / "get.sh").write_text(isolated(standalone))
    project = folder / "project"
    project.mkdir()
    (project / "compiler.sh").write_text(isolated(helper))
    shutil.copyfile(root / "tools.sh", project / "tools.sh")
    program(tools / "uname", 'case "$1" in -m) echo "${ARCH:-x86_64}";; *) echo "${OS:-Linux}";; esac')
    program(tools / "xcode-select", 'echo /fixture')
    program(tools / "curl", '''echo curl >> "$HOME/network"
while test "$1" != -o; do shift; done
cp "$FIXTURE/release.tar.gz" "$2"''')
    program(tools / "apt-get", '''echo "$*" >> "$HOME/apt"
case "$1" in
    install)
        case "$APT" in
            packages) echo 'Inst clang-19 (fixture)' ;;
            unreadable|partial)
                if test "$APT" = partial; then echo 'Inst clang-19 (fixture)'; fi
                echo 'E: The package lists or status file could not be parsed or opened.' >&2
                exit 100 ;;
            absent) echo "E: Unable to locate package $5" >&2; exit 100 ;;
            fallback)
                if test "$5" = clang-18; then echo 'Inst clang-18 (fixture)'
                else echo "E: Unable to locate package $5" >&2; exit 100; fi ;;
        esac ;;
    update) if test "$APT" = outage; then echo 'E: cannot refresh fixture index' >&2; exit 100; fi ;;
    -o) touch fixture.deb ;;
    *) exit 3 ;;
esac''')
    program(tools / "dpkg-deb", '''test "$1" = -x
dest="$3/usr/lib"
mkdir -p "$dest/llvm-19/bin" "$dest/gcc/test-linux/19" "$dest/test-linux"
cp "$FIXTURE/cc" "$dest/llvm-19/bin/clang"
cp "$FIXTURE/linker" "$dest/llvm-19/bin/ld.lld"
touch "$dest/gcc/test-linux/19/crtbeginS.o" "$dest/test-linux/libc_nonshared.a" "$dest/test-linux/crt1.o"
echo 'GROUP ( /usr/lib/test-linux/libc_nonshared.a )' > "$dest/test-linux/libc.so"''')
    compiler(folder / "cc", 19)
    program(folder / "linker", 'echo "LLD 19.0.0"')
    compiler(tools / "clang", 14)
    program(tools / "ar", "exit 0")

    # An installed ld.lld in /usr/bin would hide a failed sibling search.
    for name in ("awk", "basename", "chmod", "cksum", "cp", "cut", "dirname",
                 "grep", "gzip", "head", "ln", "mkdir", "mktemp", "mv", "readlink",
                 "rm", "sha256sum", "shasum", "tar", "touch"):
        command = shutil.which(name, path="/usr/bin:/bin")
        if command:
            (tools / name).symlink_to(command)

    def run(code=0, build=False, **options):
        env = dict(HOME=str(home), FIXTURE=str(folder), APT="packages", SDKROOT="/fixture",
                   PATH=str(tools), LC_ALL="C")
        result = subprocess.run([shell, "-c", ". ./tools.sh"] if build else [shell, str(folder / "get.sh")],
                                cwd=project, env=env | options, text=True, capture_output=True, timeout=10)
        if result.returncode != code:
            raise AssertionError(f"Expected {code}, got {result.returncode}\n{result.stdout}{result.stderr}")
        return result.stderr
    return home, tools, run


def standalone(folder):
    home, tools, run = fixture(folder)
    compiler(tools / "clang", 18)
    shutil.copy(folder / "linker", tools / "ld.lld")
    run()
    run()
    run(build=True)
    assert (home / "network").read_text().splitlines() == ["curl"]
    assert not (home / "apt").exists()


def corrupt(folder):
    home, tools, run = fixture(folder)
    compiler(tools / "clang", 18)
    shutil.copy(folder / "linker", tools / "ld.lld")
    archive = folder / "release.tar.gz"
    valid = archive.read_bytes()
    archive.write_bytes(valid + b"broken")
    assert "not the file we expect" in run(1)
    assert not (home / ("blood-" + version)).exists()
    archive.write_bytes(valid)
    run()


def linux(folder):
    home, tools, run = fixture(folder)
    shutil.copy(folder / "linker", tools / "ld.lld")
    for arch, floor in (("x86_64", 16), ("aarch64", 18)):
        for major in (floor-1, floor):
            compiler(tools / "clang", major)
            for build in (False, True):
                run(2 if major < floor else 0, build=build, ARCH=arch, BLOOD_CC="clang")
    assert not (home / "apt").exists()


def explicit(folder):
    home, tools, run = fixture(folder)
    cached = home / ".local/share/orng/clang-16/usr/lib/llvm-19/bin"
    compiler(cached / "clang", 19)
    shutil.copy(folder / "linker", cached / "ld.lld")
    shutil.copy(folder / "linker", tools / "ld.lld")
    compiler(tools / "other", 19, "gcc version")
    run()  # Without an override the newer local toolchain should win.
    for name in ("clang", "other", "missing-compiler"):
        for build in (False, True):
            assert "BLOOD_CC" in run(2, build=build, BLOOD_CC=name)
    assert (home / "compiles").read_text().splitlines() == [str(cached / "clang")]
    assert not (home / "apt").exists()
    (tools / "clang-19").symlink_to(cached / "clang")
    run(BLOOD_CC="clang-19")
    run(build=True, BLOOD_CC=str(cached / "clang"))


def siblings(folder):
    home, _, run = fixture(folder)
    for beside_link in (True, False):
        prefix = folder / ("beside driver" if beside_link else "beside target")
        link = prefix / "my tools/clang-custom"
        target = prefix / "libexec/clang-custom"
        compiler(target, 19)
        link.parent.mkdir()
        link.symlink_to(target)
        shutil.copy(folder / "linker", (link if beside_link else target).parent / "ld.lld")
        for build in (False, True):
            run(build=build, BLOOD_CC=str(link))
        assert (home / "compiles").read_text().splitlines()[-1] == str(link)
    assert not (home / "apt").exists()


def query(folder):
    home, _, run = fixture(folder)
    for mode in ("unreadable", "partial"):
        msg = run(1, APT=mode)
        assert "could not be parsed or opened" in msg and "offers no clang" not in msg
    assert "offers no clang" in run(2, APT="absent")
    assert not (home / ".local/share/orng/clang-16").exists()
    run(APT="fallback")


def lists(folder):
    home, _, run = fixture(folder)
    msg = run(1, APT="outage")
    assert "cannot refresh fixture index" in msg and "offers no clang" not in msg
    assert "offers no clang" in run(2, APT="empty")
    assert not (home / ".local/share/orng/clang-16").exists()


def cleanup(folder):
    home, _, run = fixture(folder)
    installed = home / ".local/share/orng/clang-16"
    for reason, status in (("TERM", 143), ("INT", 130), ("HUP", 129), ("broken", 2)):
        assert "did not finish setup" in run(status, FAIL=reason)
        assert not installed.exists()
    assert len(list(home.glob(".orng-part/not-working.*/clang"))) == 4
    run()
    assert (installed / "usr/lib/llvm-19/bin/clang").is_file()
    path = installed / "usr/lib/test-linux"
    assert (path / "libc.so").read_text() == f'GROUP ( "{path}/libc_nonshared.a" )\n'
    run(build=True)


def mac(folder):
    home, tools, run = fixture(folder)
    for brand, floor in (("Apple clang version", 17), ("clang version", 18)):
        for major in (floor-1, floor):
            compiler(tools / "clang", major, brand)
            for build in (False, True):
                run(2 if major < floor else 0, build=build, ARCH="arm64", OS="Darwin")


def apple_override(folder):
    _, tools, run = fixture(folder)
    selected = folder / "developer tools/my clang"
    compiler(tools / "clang-custom", 17, "Apple clang version")
    compiler(selected, 17, "Apple clang version")
    for name in ("clang-custom", str(selected)):
        for build in (False, True):
            run(build=build, ARCH="arm64", OS="Darwin", BLOOD_CC=name)
    program(selected, '''case "$1" in
        --version) echo "Apple clang version 17.0.0"; exit 1 ;;
        -dumpversion) echo 17.0.0 ;;
    esac''')
    for build in (False, True):
        run(2, build=build, ARCH="arm64", OS="Darwin", BLOOD_CC=str(selected))


if __name__ == "__main__":
    for case in (standalone, corrupt, linux, explicit, siblings, lists, query, cleanup, mac, apple_override):
        if sys.argv[1:] and case.__name__ not in sys.argv[1:]:
            continue
        with tempfile.TemporaryDirectory(prefix="orng-setup-") as tmp:
            case(Path(tmp).resolve())
        print("ok", case.__name__)
    assert helper in installer, "Keep the standalone compiler checks in sync with compiler.sh"
