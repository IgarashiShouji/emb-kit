#!/bin/sh
# ekit-setting: the line settings of a monitor chosen on the web page (#33), run by ekit-setting.socket as root
# stdin: "PORT BAUD PARITY STOP", e.g. "ttyAMA5 9600 even 1"; stdout: "ok ..." or "error: ..."
# Only the values below; it changes SETTING in /etc/ekit/PORT.conf (the file must be there) and restarts a running monitor.
set -f
dir=${EKIT_DEFS:-/etc/ekit}
no() { echo "error: $1"; exit 0; }
set -- $(head -c 100 | tr -c 'A-Za-z0-9_\n' ' ' | head -n 1)
[ $# = 4 ] || no "PORT BAUD PARITY STOP"
port=$1 baud=$2 parity=$3
conf=$dir/$port.conf
[ -f "$conf" ] || no "no such port"
case $parity in none|even|odd) ;; *) no "parity: none, even, odd" ;; esac
case $4 in 1) stop=one ;; 2) stop=two ;; *) no "stop bits: 1, 2" ;; esac
# GAP in ms, the end of a frame, for BAUD PARITY STOP. A PL011 (ttyAMA, FIFO level 1/8) gives 4 bytes at a time on a Pi 4 / 5,
# 2 on the others; a rest of 3 (1) bytes comes 32 bits after its last one: GAP is a little more than these characters and
# 32 bits, else a frame is cut before its rest. Others (USB converters): 3 characters, 2 ms at least
auto() {
    case $1 in 1200|9600|19200|38400) ;; *) return ;; esac
    char=10; [ "$2" = none ] || char=11; [ "$3" = one ] || char=$((char + 1))
    case $port in
    ttyAMA*)
        left=1; tr '\0' ' ' < /proc/device-tree/compatible 2> /dev/null | grep -q 'bcm271[12]' && left=3
        n=$(((left * char + 32) * 10700 / $1 + 1)) ;;
    *)  n=$((3 * char * 10000 / $1 + 1)); [ $n -ge 20 ] || n=20 ;;
    esac
    echo $((n / 10)).$((n % 10))
}
gap=$(auto "$baud" "$parity" "$stop")
[ -n "$gap" ] || no "baud: 1200, 9600, 19200, 38400"
exec 9> "${EKIT_LOCK:-/run/ekit-setting.lock}" && flock -w 5 9 || no "busy"
old=$(sed -n 's/^SETTING=//p' "$conf" | tail -n 1)
rest= was= wasp=odd wass=one oldgap=
IFS=,
for s in $old; do
    case $s in
    none|even|odd) wasp=$s ;;
    one|two) wass=$s ;;
    GAP=*) oldgap=${s#GAP=} ;;
    *[!0-9]*) rest=$rest,$s ;;
    *) was=$s ;;
    esac
done
unset IFS
# the same baud rate: a GAP set by hand stays
[ "$was" = "$baud" ] && [ -n "$oldgap" ] && [ "$oldgap" != "$(auto "$was" "$wasp" "$wass")" ] && gap=$oldgap
new=$baud,$parity,$stop,GAP=$gap$rest
[ "$new" = "$old" ] && { echo "ok $new"; exit 0; }
tmp=$dir/.$port.conf.new
{ grep -v '^SETTING=' "$conf"; echo "SETTING=$new"; } > "$tmp" && chmod 644 "$tmp" && mv -f "$tmp" "$conf" || no "cannot write the settings"
[ -n "$EKIT_DEFS" ] || systemctl --no-block try-restart "ekit-monitor@$port.service" || no "cannot restart the monitor"
echo "ok $new"
