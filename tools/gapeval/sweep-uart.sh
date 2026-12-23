#!/bin/bash
# sweep-uart.sh EKIT PORT BAUD TAG [load]
EKIT=$1; P=$2; B=$3; H=$4; D=$(dirname $0); LOAD=$5
pids=
if [ "$LOAD" = load ]; then for i in $(seq $(nproc)); do (while :; do :; done) & pids="$pids $!"; done; fi
for g in 30 10 5 3 2 1; do for m in inter intra; do
  $D/run-uart.sh $EKIT $P $B $g $m 20 $H-$g-$m > /dev/null 2>&1
  python3 $D/gapana.py $m $g $D/send-$H-$g-$m.csv $D/recv-$H-$g-$m.csv --latency 2>&1
done; done
[ -n "$pids" ] && kill $pids
