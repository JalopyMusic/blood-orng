"""Run the native game loop and compare deliveries with a scalar game clock."""
from pathlib import Path
import subprocess
import sys

inputs = Path(__file__).resolve().parent / "inputs"


def scalar(path, gap, end):
    # No blocks, queued deadlines, MIDI library or driver output in this model.
    rows = iter([list(map(int, line.split())) for line in path.read_text().splitlines()])
    event = next(rows, None)
    held = {}
    elapsed = 0
    paused = False
    trace = []
    for now in range(end):
        while event and event[0] == now:
            _, status, key, velocity = event
            event = next(rows, None)
            if status in (1, 2):
                paused = status == 1
            else:
                for k in sorted(held) if status == 252 else [key]:
                    if k in held:
                        age = elapsed - held.pop(k)[0]
                        if 0 < age <= 3 * gap + 50 and 0 < age % gap <= 50:
                            trace.append((now, 128, k, 0))
                if status == 144 and velocity:
                    held[key] = (elapsed, velocity)
        if paused:
            continue
        for k in sorted(held):
            start, v = held[k]
            cycle, phase = divmod(elapsed - start, gap)
            if cycle < 4 and phase in (0, 50):
                trace.append((now, 144 if phase == 0 else 128, k, v if phase == 0 else 0))
        elapsed += 1
    assert event is None and trace
    return trace


def check(binary):
    failures = 0
    total = 0
    for case, end in [('tap', 4001), ('pause', 1204001), ('stop', 4001), ('release', 4001), ('retrigger', 4001), ('ties', 4001),
                      ('freeze', 1204001), ('boundary', 4001)]:
        path = inputs / (case + '.txt')
        for gap in (250, 1000, 125):
            want = scalar(path, gap, end)
            if case == 'tap':
                assert [t for t, s, _, _ in want if s == 144] == [0, gap, 2*gap, 3*gap]
                assert len(want) == 8
            for cuts in [(17, 83, 150), (501, 9, 1117)]:
                total += 1
                cmd = [binary, str(path), *map(str, (gap, end, *cuts))]
                print('$', *cmd, flush=True)
                output = subprocess.check_output(cmd, text=True)
                print(output, end='')
                got = []
                valid = True
                cycle = sum(cuts)
                for line in output.splitlines():
                    t, s, k, v, base, offset, width = map(int, line.split())
                    start = t // cycle * cycle
                    for cut in cuts:
                        if t < start + cut:
                            break
                        start += cut
                    valid &= (0 <= t < end and base == start and offset == t - start
                              and width == min(cut, end - start))
                    got.append((t, s, k, v))
                same_bytes = [m[1:] for m in got] == [m[1:] for m in want]
                ok = valid and got == want
                print('PASS' if ok else 'FAIL', case, gap, cuts, 'bytes_equal', same_bytes,
                      'block_valid', valid, 'expected', want)
                failures += not ok
    for case in ('bad-order', 'late', 'bad-key'):
        result = subprocess.run([binary, str(inputs / (case + '.txt')), '250', '4001', '17'],
                                stdout=subprocess.PIPE)
        ok = result.returncode == 2 and not result.stdout
        print('PASS' if ok else 'FAIL', case)
        failures += not ok
        total += 1
    print('failures', failures, 'of', total)
    return int(bool(failures))


if __name__ == '__main__':
    sys.exit(check(sys.argv[1]))
