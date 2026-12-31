import csv, sys, os
# mbjudge.py TAG...: frames at 38400 judged by t1.5 / t3.5 (send-TAG-G.csv / recv-TAG-G.csv)
#   GAPS="1 2": the GAP values; LEN=8 (or LEN=64,8: even / odd packets, gapsend LEN LEN2): the frame lengths
gaps = os.environ.get('GAPS', '1 2').split()
lens = [int(x) for x in os.environ.get('LEN', '8').split(',')]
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
        start = [0]
        for k in range(len(send)):
            start.append(start[k] + lens[k % len(lens)])
        bs = bm = ns = nl = 0
        for k in range(1, len(send)):
            a = int(send[k]['actual_us']) / 1000; sep = start[k] in b
            if a < 0.75: ns += 1; bs += sep
            if a >= 1.75: nl += 1; bm += (not sep)
        inside = sum(1 for k in range(len(send)) if any(i in b for i in range(start[k] + 1, start[k + 1])))
        data = '' if pos == start[-1] else f', bytes {pos}/{start[-1]}'
        print(f'{tag:6} len={os.environ.get("LEN", "8")} GAP={g}: gap < t1.5 but split {bs}/{ns}, gap >= t3.5 but merged {bm}/{nl}, frames split inside {inside}/{len(send)}{data}')
