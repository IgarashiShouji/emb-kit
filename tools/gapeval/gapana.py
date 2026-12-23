#!/usr/bin/env python3
# gapana: SEND.csv (gapsend) + RECV.csv (gaprecv.rb) -> how the GAP timer cut the packets
#   gapana.py MODE GAP_MS SEND.csv RECV.csv [--latency]
import sys, csv, statistics as st

mode, gap_ms, sendf, recvf = sys.argv[1], float(sys.argv[2]), sys.argv[3], sys.argv[4]
lat = '--latency' in sys.argv
L = int(next((a.split('=')[1] for a in sys.argv if a.startswith('--len=')), 4))
send = list(csv.DictReader(open(sendf)))
recv = list(csv.DictReader(open(recvf)))
stream = bytearray()
bounds = set()
frame_end = []                      # (byte position of the end, t_us)
for r in recv:
    stream += bytes.fromhex(r['hex'])
    if r.get(None):                 # CACHE_FULL (1024 bytes): not a GAP
        continue
    bounds.add(len(stream))
    frame_end.append((len(stream), int(r['t_us'])))
n = len(send)
exp = bytearray()
for k in range(n):
    exp += bytes([0xA5, (k >> 8) & 0xff, k & 0xff] + [0x33] * (L - 4) + [0x5A])
ok_data = (bytes(stream) == bytes(exp))
print(f'{mode} GAP={gap_ms:g} ms, {L} byte packets: {n} packets, {len(recv)} frames, data {"OK" if ok_data else "DIFFERENT (%d / %d bytes)" % (len(stream), len(exp))}')

by = {}
for k in range(0 if mode == "intra" else 1, n):
    m = float(send[k]['mult'])
    d = by.setdefault(m, {'n': 0, 'sep': 0, 'split': 0, 'act': []})
    d['n'] += 1
    d['act'].append(int(send[k]['actual_us']))
    if (L * k) in bounds:
        d['sep'] += 1
    d.setdefault('good', 0)
    if mode == 'inter':
        a_ms = int(send[k]['actual_us']) / 1000.0
        if ((L * k) in bounds) == (a_ms > gap_ms) or abs(a_ms - gap_ms) < 0.001: d['good'] += 1
    if any((L * k + i) in bounds for i in range(1, L)):
        d['split'] += 1

if mode == 'inter':
    print('  gap/GAP  gap(ms, measured)   separated   (judged by the measured gap: < GAP merged, > GAP separated)')
    for m in sorted(by):
        d = by[m]
        a = d['act']
        good = d['good']
        print(f'  {m:5.2f}   {st.mean(a)/1000:7.3f} ({min(a)/1000:.3f}-{max(a)/1000:.3f})   {d["sep"]:3d} / {d["n"]:3d}   {"correct" if good == d["n"] else "WRONG %d" % (d["n"] - good)}')
else:
    print('  byte gap/GAP  longest byte gap(ms, measured)  packets split inside (should be 0)')
    for m in sorted(by):
        d = by[m]
        a = d['act']
        print(f'  {m:5.2f}        {st.mean(a)/1000:7.3f} ({min(a)/1000:.3f}-{max(a)/1000:.3f})       {d["split"]:3d} / {d["n"]:3d}')

if lat:
    tend = [int(r['t_end_us']) for r in send]
    ds = []
    for pos, t in frame_end:
        if pos % L == 0 and pos > 0:
            k = pos // L - 1
            ds.append((t - tend[k]) / 1000.0)
    if ds:
        ds.sort()
        q = lambda p: ds[min(len(ds) - 1, int(p * len(ds)))]
        print(f'  GAP event after the last byte (ms): min {ds[0]:.3f}  median {q(0.5):.3f}  p90 {q(0.9):.3f}  p99 {q(0.99):.3f}  max {ds[-1]:.3f}  (GAP={gap_ms:g})')
