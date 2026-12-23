#!/bin/bash
# sweep.sh EKIT HOSTTAG [load]: GAP 30 10 5 3 2 1, inter and intra, 20 each; load: busy loops on every CPU
EKIT=$1; H=$2; D=$(dirname $0); LOAD=$3
pids=
if [ "$LOAD" = load ]; then for i in $(seq $(nproc)); do (while :; do :; done) & pids="$pids $!"; done; fi
for g in 30 10 5 3 2 1; do for m in inter intra; do
  $D/run-pty.sh $EKIT $g $m 20 $H-$g-$m > /dev/null 2>&1
  python3 $D/gapana.py $m $g $D/send-$H-$g-$m.csv $D/recv-$H-$g-$m.csv --latency 2>&1
done; done
[ -n "$pids" ] && kill $pids
