#!/bin/bash
# run-pty.sh EKIT GAP_MS MODE REPEAT TAG: gapsend makes a pty (no socat), gaprecv on its slave
EKIT=$1; G=$2; MODE=$3; R=$4; TAG=$5; D=$(dirname $0)
N=$([ $MODE = intra ] && echo $((R*4)) || echo $((R*10)))
rm -f /tmp/gap-pty-$TAG
$D/gapsend pty:/tmp/gap-pty-$TAG 38400 $G $MODE $R 1 > $D/send-$TAG.csv & sp=$!
for i in $(seq 100); do [ -s /tmp/gap-pty-$TAG ] && break; sleep 0.05; done
$EKIT run $D/gaprecv.rb $(cat /tmp/gap-pty-$TAG) 38400 $G $N $D/recv-$TAG.csv > $D/recv-$TAG.log 2>&1
wait $sp
cat $D/recv-$TAG.log
