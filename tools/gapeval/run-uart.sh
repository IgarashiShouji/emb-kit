#!/bin/bash
# run-uart.sh EKIT PORT BAUD GAP_MS MODE REPEAT TAG: a looped back UART (TX - RX), gapsend and ekit on the same port
EKIT=$1; P=$2; B=$3; G=$4; MODE=$5; R=$6; TAG=$7; D=$(dirname $0)
N=$([ $MODE = intra ] && echo $((R*4)) || echo $((R*10)))
$D/gapsend $P $B $G $MODE $R 1 wire > $D/send-$TAG.csv & sp=$!
sleep 0.5
$EKIT run $D/gaprecv.rb $P $B $G $N $D/recv-$TAG.csv > $D/recv-$TAG.log 2>&1
wait $sp
cat $D/recv-$TAG.log
