import sys, re
for f in sys.argv[1:]:
    txt = open(f).read()
    print('==', f)
    for blk in re.split(r'\n(?=inter|intra)', txt):
        h = re.match(r'(inter|intra) GAP=(\S+) ms', blk)
        if not h: continue
        m, g = h.groups()
        if m == 'inter':
            rows = re.findall(r'^\s+([\d.]+)\s+[\d.]+ \([\d.-]+\)\s+(\d+) /\s+(\d+)\s+(correct|WRONG (\d+))', blk, re.M)
            wrong = sum(int(r[4] or 0) for r in rows); tot = sum(int(r[2]) for r in rows)
            early = sum(int(r[4] or 0) for r in rows if float(r[0]) < 1); late = sum(int(r[4] or 0) for r in rows if float(r[0]) >= 1)
            s = f'inter wrong {wrong:3d}/{tot} (split too early {early}, merged too late {late})'
        else:
            rows = re.findall(r'^\s+[\d.]+\s+[\d.]+ \([\d.-]+\)\s+(\d+) /\s+(\d+)', blk, re.M)
            s = f'intra split {sum(int(r[0]) for r in rows):3d}/{sum(int(r[1]) for r in rows)}'
        l = re.search(r'median ([\d.]+)\s+p90 ([\d.]+)\s+p99 ([\d.]+)\s+max ([\d.]+)', blk)
        lat = f'  event delay: median {float(l.group(1))-float(g):+.2f} p99 {float(l.group(3))-float(g):+.2f} max {float(l.group(4))-float(g):+.2f} ms' if l else ''
        print(f'  GAP {g:>2}: {s}{lat}')
