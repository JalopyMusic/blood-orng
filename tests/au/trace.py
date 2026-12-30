# Read a trace written by an ORNG_AU_TRACE=1 build: which calls the host made, and where.
import sys
rows = [l.rstrip('\n').split('\t') for l in open(sys.argv[1])]
part, parts = [], []
for r in rows:
    if r[0] == 'closed':
        parts.append(part); part = []
    else: part.append(r)
for n, part in enumerate(parts):
    blocks = [r for r in part if r[0] == 'block']
    sizes = {}
    for b in blocks: sizes[b[2]] = sizes.get(b[2], 0) + 1
    kinds = {}
    for r in part: kinds[r[0]] = kinds.get(r[0], 0) + 1
    print('instance %d: %s; block sizes %s' % (n + 1, kinds, sizes))
    time = None
    shown = 0
    offsets = {}
    for r in part:
        if r[0] == 'block': time = float(r[1])
        elif r[0] == 'set':
            offsets[r[3]] = offsets.get(r[3], 0) + 1
            if r[1] == '100' and shown < 60:
                shown += 1
                if shown <= 6 or float(r[2]) in (100.0, 25.0, 12.5, 75.0): print('   Left set to %-12s offset %s, before the block that starts at %s' % (r[2], r[3], 'none yet' if time is None else '%.0f' % (time + 512)))
        elif r[0] == 'midi': print('   key %s' % '\t'.join(r[1:]), 'after block', time)
        elif r[0] in ('immediate', 'ramp'): print('   scheduled', r)
    if offsets: print('   buffer offsets used in set calls:', offsets)
