#!/bin/sh
# embkit self test (Linux / Raspberry Pi): runs ../ekit run run.rb, the result is also in result.txt
#   ./run.sh                  without serial ports
#   ./run.sh PORT_A           PORT_A with TX-RX loop back
#   ./run.sh PORT_A PORT_B    two connected ports
cd "$(dirname "$0")" || exit 1
exec ../ekit run run.rb "$@"
