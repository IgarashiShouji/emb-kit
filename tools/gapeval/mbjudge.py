import csv, sys
# mbjudge.py TAG...: 8 byte frames at 38400 judged by t1.5 / t3.5 (send-TAG-G.csv / recv-TAG-G.csv, G = 1 2)
import os
gaps = os.environ.get('GAPS', '1 2').split()
for tag in sys.argv[1:]:
    for g in gaps:
        try:
            send = list(csv.DictReader(open(f'send-{tag}-{g}.csv'))); recv = list(csv.DictReader(open(f'recv-{tag}-{g}.csv')))
        except FileNotFoundError:
            continue
        pos = 0; b = set()
        for r in recv:
            pos += len(bytes.fromhex(r['hex']))
            if not r.get(None): b.add(pos)
        bs = bm = ns = nl = 0
        for k in range(1, len(send)):
            a = int(send[k]['actual_us']) / 1000; sep = (8 * k) in b
            if a < 0.75: ns += 1; bs += sep
            if a >= 1.75: nl += 1; bm += (not sep)
        inside = sum(1 for k in range(len(send)) for i in range(1, 8) if 8 * k + i in b)
        print(f'{tag:6} GAP={g}: gap < t1.5 but split {bs}/{ns}, gap >= t3.5 but merged {bm}/{nl}, split inside {inside}/{len(send)}')
