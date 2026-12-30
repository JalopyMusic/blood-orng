"""Measure your change, before and after, and write the report for a pull request. Sends nothing.

  python3 give.py --new hiss     start a measurement in checks/hiss
  python3 give.py hiss           run checks/hiss without and with your change, run all checks, write the report
  python3 give.py --words        the same for a change that only touches text (.md files)
  python3 give.py hiss --plant pkg/sound/chamber.blood "0.5 * x" "0.6 * x"
                                 nothing was wrong, but nothing would have noticed: put a fault in on purpose

checks/hiss is a short program. It prints one line, the number, its unit and what it is, like "number: -61.2 dB hiss above 10 kHz", and exits with 0
when the number is good and 1 when it is not. It has to fail without your change, or with the fault you plant. Commit first: the report
is about your last commit. Its message is the text of the report, so say there what was wrong.

Options: --with "Claude Code" names the agent that helped. --base REF is the commit you started from.
"""
from concurrent.futures import ThreadPoolExecutor, wait
from pathlib import Path
import argparse
import io
import os
import platform
import re
import shlex
import subprocess
import sys
import tarfile
import tempfile
import unicodedata

ROOT = Path(__file__).resolve().parent
UPSTREAM = 'https://github.com/JalopyMusic/blood-orng.git'
WINDOWS = sys.platform == 'win32'
CHECK = ['cmd', '/c', 'build.cmd', '--check'] if WINDOWS else ['sh', 'check.sh']
NUMBER = re.compile(r'^number: (-?\d+(?:\.\d+)?(?:e[+-]?\d+)?)(?: +(\S.*))?$', re.M)
PRIVATE = [
    ('a folder of your own', re.compile(r'(?:/(?:Users|home)/|[A-Za-z]:\\{1,2}(?i:users)\\{1,2}|/Volumes/)(?!(?:you|name|runner|USER|\.+)(?![\w.-])|\$)[\w.-]+|/var/folders/\w+|(?<![\w.-])/root/[\w.-]+')),
    ('a mail address', re.compile(r'\b[\w.+-]+@(?!example\.|users\.noreply\.github\.com)[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}\b')),
    ('something like a key', re.compile(r'-----BEGIN [A-Z ]*PRIVATE KEY|\b(?:gh[oprsu]_|github_pat_|glpat-|npm_|hf_|whsec_|xox[a-z]-|xapp-|[prs]k_(?:live|test)_|sk-|eyJ[\w-]+\.eyJ)[\w-]{16,}|\bA[KS]IA[0-9A-Z]{16}\b|\bAIza[\w-]{30,}')),
]
NOT_MAIL = {'noreply@github.com', 'noreply@anthropic.com', 'git@github.com'}
FRESH = '''namespace NAME

// What is wrong today, in one sentence. Then measure exactly that.
pub fn main() -> u8 needs { std.sys.Stdio } fails { std.sys.IoError } {
    let measured = 1.0f64  // Replace this with what the kit gives you, for example a peak, an error in cents, a count.
    let good = measured < 0.001
    std.sys.Stdio.write_out("number: $measured unit what it is\\n")?
    if good { 0 } else { 1 }
}
'''


def stop(text):
    print('\n' + text, file=sys.stderr)
    sys.exit(1)


def git(*args, raw=False):
    run = subprocess.run(['git', '--no-pager', '-c', 'color.ui=false', '-c', 'log.showSignature=false', *args], cwd=ROOT, capture_output=True)
    if run.returncode:
        stop('git ' + args[0] + ': ' + run.stderr.decode(errors='replace').strip())
    return run.stdout if raw else run.stdout.decode(errors='replace').strip()


def hidden(text):
    """Characters a reader cannot see, or that turn the order of a line around."""
    for number, line in enumerate(text.split('\n'), 1):
        for char in line:
            kind = unicodedata.category(char)
            if kind in ('Cf', 'Co', 'Cn', 'Cs') or kind == 'Cc' and char not in '\t\r' or '\ufe00' <= char <= '\ufe0f' or '\U000e0100' <= char <= '\U000e01ef' or char in '\u115f\u1160\u2800\u3164\uffa0':
                yield number, f'U+{ord(char):04X}'


def private(text):
    for what, pattern in PRIVATE:
        for hit in pattern.finditer(text):
            if hit[0] not in NOT_MAIL:
                yield what, hit[0]


def look(name, data, known, where=''):
    """What should not go out with this content. known is what stood in the same file before you came."""
    if len(data) > 500_000:
        yield f'{name}{where}: {len(data)} bytes. Send less than 500000, or make the data in the program.'
    try:
        text = data.decode()
    except UnicodeDecodeError:
        yield f'{name}{where}: not text. We cannot read a binary file, so we cannot take it. Make the data in the program.'
        return
    for number, char in hidden(text):
        yield f'{name}:{number}{where}: hidden character {char}'
    for what, hit in private(text):
        if hit not in known:
            yield f'{name}{where}: {what}: {hit}'


def changes(base):
    """The files you changed, and everything in any of your commits that should not go out. git push sends them all, not only the last."""
    problems, files, last = [], [], set()
    for line in git('diff-tree', '-r', '--raw', '--no-renames', '--abbrev=40', '-z', base, 'HEAD').split('\0:'):
        if not line.strip('\0'):
            continue
        meta, name = line.strip('\0').lstrip(':').split('\0', 1)
        _, mode, _, blob, status = meta.split()
        files.append((status, name))
        last.add(blob)
        if status != 'D' and mode != '100644':
            problems.append(f'{name}: links, submodules and files marked as programs are not taken. Run "git update-index --chmod=-x" on it if it is a script.')
    # A file that was renamed on the way goes out under its old name too.
    names, earlier = {name for name in git('log', '--format=', '--name-only', '-z', '--no-renames', '-m', f'{base}..HEAD').split('\0') if name.strip()}, False
    for line in git('rev-list', '--objects', f'{base}..HEAD').split('\n'):
        blob, _, name = line.partition(' ')
        if not name or git('cat-file', '-t', blob) != 'blob':
            continue
        old = subprocess.run(['git', 'cat-file', 'blob', f'{base}:{name}'], cwd=ROOT, capture_output=True)
        known = {hit for _, hit in private(old.stdout.decode(errors='replace'))} if old.returncode == 0 else set()
        found = list(look(name, git('cat-file', 'blob', blob, raw=True), known, '' if blob in last else ' in an earlier commit'))
        earlier = earlier or bool(found) and blob not in last
        problems += found
    for name in sorted(names):
        problems += [f'{name!a}: the file name holds the hidden character {char}' for _, char in hidden(name)]
        problems += [f'{name!a}: the file name holds {what}: {hit}' for what, hit in private(name)]
    if earlier:
        problems.append(f'To make one commit of yours, without the earlier ones: git reset --soft {base[:10]}, then git commit')
    return files, problems


def tree(ref, folder):
    folder.mkdir()
    with tarfile.open(fileobj=io.BytesIO(git('archive', '--format=tar', ref, raw=True))) as pack:
        pack.extractall(folder, **({'filter': 'data'} if hasattr(tarfile, 'data_filter') else {}))  # the Python of macOS has no filter yet


def measure(folder, name):
    """Build the program in that tree and run it three times."""
    env = os.environ | {'BLOOD_TOOLCHAIN': 'local', 'BLOOD_TOOLCHAIN_AUTO': '0'}
    program = 'build/' + name + ('.exe' if WINDOWS else '')
    command = ['blood', 'build', f'{name}.main', '--release', '--offline', '--frozen', '--db', 'build/give-db', '-o', program]
    if not WINDOWS:  # tools.sh finds the Mac SDK
        command = ['sh', '-c', '. ./tools.sh >/dev/null && ' + ' '.join(command)]
    try:
        build = subprocess.run(command, cwd=folder, env=env, capture_output=True, encoding='utf-8', errors='replace', timeout=900)
        if build.returncode:
            return {'built': False, 'log': (build.stdout + build.stderr)[-1500:]}
        runs = [subprocess.run([str(folder / program)], cwd=folder, env=env, capture_output=True, encoding='utf-8', errors='replace', timeout=120) for _ in range(3)]
    except subprocess.TimeoutExpired as late:
        if late.cmd == command:  # says nothing about the change, least of all that the part is new
            stop('This computer was too slow to measure: fifteen minutes were not enough to build. Try again when it has less to do.')
        return {'built': True, 'log': 'It was still running after two minutes.', 'numbers': None, 'exits': [124]}
    found = [NUMBER.findall(r.stdout) for r in runs]
    if not all(len(f) == 1 for f in found):
        return {'built': True, 'log': runs[0].stdout[-800:] + runs[0].stderr[-800:], 'numbers': None, 'exits': [r.returncode for r in runs]}
    return {'built': True, 'log': '', 'numbers': [f[0][0] for f in found], 'what': found[0][0][1], 'exits': [r.returncode for r in runs]}


def start(name):
    folder = ROOT / 'checks' / name
    if not re.fullmatch('[a-z][a-z0-9]{1,30}', name) or folder.exists():
        stop('Choose a new name of lowercase letters and digits for the folder in checks/.')
    folder.mkdir()
    (folder / 'main.blood').write_text(FRESH.replace('NAME', name), encoding='utf-8')
    (folder / 'package.blood').write_text(f'Package {{\n    name: "{name}"\n    entry: "{name}.main"\n    caps: [.Stdio]\n    deps: [Dep {{ name: "orng.sound" }}]\n}}\n', encoding='utf-8')
    print(f'''Made checks/{name}. Now:
1. Measure the fault in checks/{name}/main.blood, before you repair anything. Name the part you use in package.blood.
2. Add a line about it to checks/README.md.
3. Commit your repair and the measurement, and say in the message what was wrong.
4. python3 give.py {name}''')


def plant(folder, name, old, new):
    """The same tree with one fault in it, to show that somebody would notice now."""
    place = folder / name
    if '..' in name or not name.startswith('pkg/') or not place.is_file():
        stop('Plant the fault in a file in pkg/.')
    text = place.read_text(encoding='utf-8')
    if text.count(old) != 1 or old == new:
        stop(f'{old!r} has to stand in {name} exactly once, and the fault has to be something else.')
    place.write_text(text.replace(old, new), encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('check', nargs='?')
    parser.add_argument('--new', metavar='NAME')
    parser.add_argument('--words', action='store_true')
    parser.add_argument('--with', dest='agent', default='')
    parser.add_argument('--base')
    parser.add_argument('--plant', nargs=3, metavar=('FILE', 'OLD', 'NEW'))
    args = parser.parse_args()
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(errors='replace')  # a Windows console may not know a letter
    if args.new:
        return start(args.new)
    if bool(args.check) == args.words:
        parser.error('name your measurement in checks/, or use --words for a change of text')
    if git('status', '--porcelain'):
        stop('Commit your change first. The report is about one commit, so that everybody measures the same thing.')
    base = args.base
    if not base:
        git('fetch', '--quiet', UPSTREAM, 'main')
        base = git('merge-base', 'HEAD', 'FETCH_HEAD')
    base, head = git('rev-parse', base + '^{commit}'), git('rev-parse', 'HEAD')
    if args.base and not git('branch', '--remotes', '--contains', base):
        stop('The commit after --base is only on your computer, so nobody has read it, and git push would send it too. Name the public commit you started from, or leave --base out.')
    if base == head:
        stop('There is no commit of yours yet.')
    files, problems = changes(base)
    message = git('log', '--reverse', '--format=%B', f'{base}..HEAD')
    problems += [f'commit message: {what}: {hit}' for what, hit in private(message)]
    problems += [f'commit message: hidden character {char}' for _, char in hidden(message)]
    if problems:
        stop('Please take these out first. Everything you send is public for ever.\n- ' + '\n- '.join(problems[:19] + problems[19:][-1:]))
    title, _, text = git('log', '-1', '--format=%B').partition('\n')
    text = '\n'.join(l for l in text.strip().split('\n') if not re.match(r'[\w-]+-by: ', l)).strip()
    if len(text) < 30:
        stop('Say in the commit message, under the title, what was wrong and how a person notices it. "git commit --amend" opens it.')
    only_text = all(name.endswith('.md') for _, name in files)
    if args.words and not only_text:
        stop('This change is more than text. Measure it: python3 give.py --new NAME')

    lines, not_checked = [], []
    if args.words:
        lines.append('**The number.** None, this changes only text.')
    else:
        if not re.fullmatch('[a-z][a-z0-9]{1,30}', args.check) or not (ROOT / 'checks' / args.check / 'main.blood').is_file():
            stop(f'There is no checks/{args.check}. Start one: python3 give.py --new {args.check}')
        (ROOT / 'build').mkdir(exist_ok=True)
        room = Path(tempfile.mkdtemp(prefix='give.', dir=ROOT / 'build'))
        tree('HEAD' if args.plant else base, room / 'before')
        if args.plant:
            plant(room / 'before', *args.plant)
        tree('HEAD', room / 'after')
        for part in ('main.blood', 'package.blood'):  # the measurement is new, so the old tree gets it too
            place = room / 'before/checks' / args.check / part
            place.parent.mkdir(exist_ok=True)
            place.write_bytes(git('show', f'HEAD:checks/{args.check}/{part}', raw=True))
        print('Measuring without and with your change.', flush=True)
        with ThreadPoolExecutor(2) as pool:
            before, after = pool.map(lambda x: measure(room / x, args.check), ('before', 'after'))
        if not after['built'] or not after['numbers']:
            stop(f'checks/{args.check} has to build and print exactly one line like "number: 0.25 dB what it is".\n' + after['log'])
        if any(after['exits']):
            stop(f"With your change checks/{args.check} still says no (exit {after['exits']}, number {after['numbers'][0]}).")
        if before['built'] and not any(before['exits']):
            if args.plant:
                stop(f"checks/{args.check} does not notice the fault you planted (number {before['numbers'] and before['numbers'][0]}).")
            stop(f"checks/{args.check} is content without your change too (number {before['numbers'] and before['numbers'][0]}), so it does not show what you repaired.\n"
                 'Measure the thing that was wrong. If this is a new part, let the program use it. If all was right and your check is there to keep it so, plant a fault: python3 give.py --help')
        if args.plant and not before['built']:
            stop('With the planted fault it does not build. Plant one that builds and gives a wrong number.\n' + before['log'])
        print('The measurement is right. Now the full checks. On GitHub they take about two minutes on Linux, four to seven on a Mac and five to six on Windows.\n'
              'A busy or small computer needs longer, we have seen more than ten. Let them finish, a line comes every minute.', flush=True)
        with ThreadPoolExecutor(1) as pool:
            whole = pool.submit(subprocess.run, CHECK, cwd=ROOT, env=os.environ | {'ORNG_GIVE': '1'}, capture_output=True, encoding='utf-8', errors='replace')
            minutes = 0
            while wait([whole], timeout=60).not_done:
                minutes += 1
                print(f'Still checking, {minutes} min.', flush=True)
            whole = whole.result()
        if whole.returncode:
            stop('The full checks fail with your change:\n' + whole.stdout[-1500:] + whole.stderr[-500:])
        show = lambda r: ' / '.join(f'{float(n):.6g}' for n in (r['numbers'][:1] if len(set(r['numbers'])) == 1 else r['numbers']))
        unit, _, name = after['what'].partition(' ')
        first = 'does not build, the part is new' if not before['built'] else show(before) if before['numbers'] else 'still running after two minutes' if before['exits'] == [124] else f"stops with exit {before['exits'][0]}"
        lines += [f"**The number.** {name or 'no name given'}, in {unit}", '', '| With a planted fault | As it is |' if args.plant else '| Without the change | With it |', '| --- | --- |', f'| {first} | {show(after)} |', '',
                  f'Nothing was wrong. The planted fault: `{args.plant[1]}` became `{args.plant[2]}` in {args.plant[0]}. The program says no to that and yes to the kit as it is. Three runs each.' if args.plant else
                  f'Run it: `python3 give.py {args.check}`. Three runs each. The program says no without the change and yes with it.',
                  '', '**check.sh** ' + ', '.join(l for l in whole.stdout.strip().split('\n') if ': ' in l)]
        not_checked += [s for s in ('a Mac', 'Linux', 'Windows') if s != {'Darwin': 'a Mac'}.get(platform.system(), platform.system())]
        if any(name.startswith('pkg/vst3/edge') for _, name in files):
            not_checked.append('the plug-in window')
        not_checked.append('a DAW, unless the text above says so')
    blood = subprocess.run(['blood', '--version'], capture_output=True, text=True).stdout.split(' (')[0].strip() if not args.words else ''
    system = f'macOS {platform.mac_ver()[0]}' if platform.system() == 'Darwin' else platform.system()
    lines += ['', f"**Where.** {system} {platform.machine()}{', ' + blood if blood else ''}. {head[:10]} on {base[:10]}."]
    if not_checked:
        lines += ['', '**Not checked.** ' + ', '.join(not_checked) + '.']
    if args.agent:
        lines += ['', '**Made with** ' + args.agent + '. A person has read this and wants it sent.']
    report = text + '\n\n' + '\n'.join(lines) + '\n'
    left = [f'{what}: {hit}' for what, hit in private(report)]
    if left:
        stop('The report would show ' + '; '.join(left))
    out = ROOT / 'build' / 'give.md'
    out.parent.mkdir(exist_ok=True)
    out.write_text(report, encoding='utf-8')
    authors = sorted(set(git('log', '--format=%an <%ae>%n%cn <%ce>', f'{base}..HEAD').split('\n')))
    print('\n' + '=' * 72 + f'\n{title}\n\n{report}' + '=' * 72)
    print('Files: ' + ', '.join(f'{name} ({ {"A": "new", "D": "removed"}.get(status, "changed") })' for status, name in files))
    print('Public for ever, as author and committer: ' + ', '.join(authors))
    if any('noreply' not in a for a in authors):
        print('  To keep that address private, use the one GitHub gives you: https://github.com/settings/emails')
    print(f'''
Nothing has been sent. Show all of this to the person you work for. After their yes:
  gh repo fork JalopyMusic/blood-orng --remote
  git push -u origin HEAD
  gh pr create --repo JalopyMusic/blood-orng --title {shlex.quote(title)} --body-file build/give.md''')


if __name__ == '__main__':
    main()
