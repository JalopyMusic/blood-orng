"""give.py has to stop when a change would carry something private. Every secret here is invented, put together at run time and thrown away.

  python3 tests/give/run.py
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MESSAGE = 'Say it better\n\nThe text was hard to follow, a reader noticed it at once and stopped reading there.'
MAIL = 'ada.fake' + '@' + 'somewhere.org'
KEY = 'A1b2' * 9
CLEAN = {k: v for k, v in os.environ.items() if not k.startswith('GIT_')} | {
    'GIT_CONFIG_GLOBAL': os.devnull, 'GIT_CONFIG_NOSYSTEM': '1',
    **{f'GIT_{who}_{what}': value for who in ('AUTHOR', 'COMMITTER') for what, value in (('NAME', 'Some One'), ('EMAIL', '1+some@users.noreply.github.com'))}}


def case(what, stops, line='hello', name='NOTES.md', config=None, attributes=None, message=MESSAGE, mail=None, then=None, says='', options=(), renamed=False, own=False):
    """One commit with that line, then give.py. True when it stopped, or did not, as it should."""
    with tempfile.TemporaryDirectory(prefix='orng-give-') as folder:
        folder = Path(folder)
        env = CLEAN | ({'GIT_COMMITTER_EMAIL': mail} if mail else {})
        def git(*args):
            return subprocess.run(['git', *args], cwd=folder, env=env, check=True, capture_output=True, encoding='utf-8').stdout.strip()
        def commit(text):
            (folder / name).parent.mkdir(exist_ok=True)
            (folder / name).write_text(text, encoding='utf-8')
            git('add', '-A')
            git('commit', '-qm', message)
        git('init', '-q')
        shutil.copy(ROOT / 'give.py', folder)
        (folder / '.gitignore').write_text('build/\n__pycache__/\n')
        (folder / 'OLD.md').write_text('An old line with ' + MAIL + '\n')
        git('add', '-A')
        git('commit', '-qm', 'Start')
        start = git('rev-parse', 'HEAD')
        git('update-ref', 'refs/remotes/origin/main', start)
        if attributes:
            (folder / '.git/info').mkdir(exist_ok=True)
            (folder / '.git/info/attributes').write_text(attributes)
        for key, value in (config or {}).items():
            git('config', key, value)
        commit(('An old line with ' + MAIL + '\n' if name == 'OLD.md' else '') + line + '\n')
        if renamed:  # the file had another name in the first commit
            git('mv', name, 'new.md')
            git('commit', '-qm', message)
        if own:  # start from a commit nobody has seen
            start = git('rev-parse', 'HEAD')
        if then:
            commit(then + '\n')
        run = subprocess.run([sys.executable, '-EsB', 'give.py', '--words', '--base', start, *options], cwd=folder, env=env, capture_output=True, encoding='utf-8', errors='replace')
        good = (run.returncode != 0) == stops and says in run.stdout + run.stderr and 'Traceback' not in run.stderr
        return f"{'ok  ' if good else 'BAD '} {what}" + ('' if good else f'\n{run.stdout[-500:]}{run.stderr[-500:]}'), good


CASES = [
    dict(what='a harmless line passes', stops=False),
    dict(what='an address that stood there before passes', stops=False, line='More', name='OLD.md'),
    dict(what='examples pass', stops=False, line='Write to you@example.org, look in ' + '/Users' + '/you/Music or ' + '/Users' + '/$USER, C:\\Users' + '\\name'),
    dict(what='the address of the committer is shown', stops=False, mail=MAIL, says=MAIL),
    dict(what='an address in the message', stops=True, message=MESSAGE + '\n\n' + MAIL),
    dict(what='an address in a file name', stops=True, name='notes-' + MAIL + '.md'),
    dict(what='an address in a file name, renamed in the second commit', stops=True, name='notes-' + MAIL + '.md', renamed=True),
    dict(what='an address in a folder name, renamed in the second commit', stops=True, name=MAIL + '/notes.md', renamed=True),
    dict(what='a key in the first commit, gone in the second', stops=True, line='gh' + 'p_' + KEY, then='hello', says='in an earlier commit'),
    dict(what='a start that nobody has seen', stops=True, line=MAIL, then='hello', own=True, says='only on your computer'),
    dict(what='colours always on', stops=True, line=MAIL, config={'color.ui': 'always'}),
    dict(what='attributes that hide the difference', stops=True, line=MAIL, attributes='*.md -diff\n'),
    dict(what='a folder in the name of the agent', stops=True, options=('--with', 'x /Users' + '/adafake')),
] + [dict(what=what, stops=True, line=line) for what, line in (
    ('a folder', '/Users' + '/adafake/work'), ('a folder with a point', '/Users' + '/name.surname/x'), ('a folder on Linux', '/home' + '/adafake'), ('the home of root', '/root' + '/clients/x'),
    ('a folder on Windows', 'C:\\Users' + '\\adafake'), ('the same as it stands in code', 'C:\\\\Users' + '\\\\adafake'), ('small letters on Windows', 'c:\\users' + '\\adafake'), ('capitals on Windows', 'D:\\USERS' + '\\adafake'),
    ('another disk', '/Volumes' + '/AdaFakeDisk/x.wav'), ('the temporary folder of a Mac', '/private/var/folders' + '/r4/xjmr3wrx7tq/T/x'),
    ('a mail address', MAIL), ('a line that begins with ++', '++ ' + MAIL), ('a character nobody sees', 'a\u200bb'))
] + [dict(what='a key that begins with ' + start, stops=True, line=start + KEY) for start in ('gh' + 'p_', 'gh' + 'u_', 'github' + '_pat_', 'xox' + 'b-', 'sk' + '_live_', 'sk' + '-ant-', 'AI' + 'za')]


def main():
    if not shutil.which('git'):
        print('NOT RUN: there is no git here, and give.py is only used in a clone.')
        return 0
    with ThreadPoolExecutor(4) as pool:
        said = list(pool.map(lambda c: case(**c), CASES))
    print('\n'.join(line for line, _ in said))
    return 0 if all(good for _, good in said) else 1


if __name__ == '__main__':
    sys.exit(main())
