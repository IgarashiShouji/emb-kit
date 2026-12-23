#!/bin/bash
# modbus.sh EKIT PORT TAG [load]: 8 byte frames at 38400, GAP=1 and 2 (GAPS="..." for others); frame gaps 0.25 .. 3 x 2 ms
EKIT=$1; P=$2; H=$3; D=$(dirname $0); LOAD=$4
pids=
if [ "$LOAD" = load ]; then for i in $(seq $(nproc)); do (while :; do :; done) & pids="$pids $!"; done; fi
for g in ${GAPS:-1 2}; do
  $D/gapsend $P 38400 2 inter 20 1 wire 8 > $D/send-$H-$g.csv & sp=$!
  sleep 0.5
  $EKIT run $D/gaprecv.rb $P 38400 $g 400 $D/recv-$H-$g.csv > /dev/null 2>&1
  wait $sp
  echo "== ekit GAP=$g ms (frame gaps by the 2 ms scale)"
  python3 $D/gapana.py inter 2 $D/send-$H-$g.csv $D/recv-$H-$g.csv --len=8 | sed 's/judged by .*/separated/'
done
[ -n "$pids" ] && kill $pids
