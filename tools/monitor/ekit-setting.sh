#!/bin/sh
# ekit-setting: the line settings of a monitor chosen on the web page (#33), run by ekit-setting.socket as root
# stdin: "PORT BAUD PARITY STOP [modbus|hart|unknown]", e.g. "ttyAMA5 9600 even 1"; stdout: "ok ..." or "error: ..." (no protocol given: it stays)
#        "PORT modbus" / "PORT hart" / "PORT unknown": only the protocol (#29); any line can carry either, so the line settings stay
#        "PORT on" / "PORT off": monitor this port or not, now and after a reboot (#34); "list": the ports (JSON)
#        "cam add LINE" / "cam del LINE": a condition of the camera pictures, a line of /etc/ekit/camera.rules (#37); "cam types
#        crc,exception,noanswer" (or none). ekit-cam checks the lines (ekit-cam -C) and reads the file again by itself
# At most MAX monitors, UARTS of them on UARTs of the Raspberry Pi (ttyAMA): set in /etc/ekit/limits
# Only the values below; it changes SETTING and PROTOCOL in /etc/ekit/PORT.conf (the file must be there) and restarts a running monitor.
set -f
dir=${EKIT_DEFS:-/etc/ekit}
no() { echo "error: $1"; exit 0; }
req=$(head -c 400 | head -n 1)
set -- $(printf '%s\n' "$req" | head -c 100 | tr -c 'A-Za-z0-9_\n' ' ' | head -n 1)
MAX=4 UARTS=3
[ -f "$dir/limits" ] && for l in $(grep -E '^(MAX|UARTS)=[0-9]+$' "$dir/limits"); do eval "$l"; done
# SETTING PROTOCOL: into PORT.conf; a running monitor starts again with them
save() {
    conf=$dir/$port.conf tmp=$dir/.$port.conf.new
    { grep -vE '^(SETTING|PROTOCOL)=' "$conf"; echo "SETTING=$1"; [ "$2" = modbus ] || echo "PROTOCOL=$2"; } > "$tmp" && chmod 644 "$tmp" && mv -f "$tmp" "$conf" || no "cannot write the settings"
    [ -n "$EKIT_DEFS" ] || systemctl --no-block try-restart "ekit-monitor@$port.service" || no "cannot restart the monitor"
}
has() { sed -n "s/^$1=//p" "$dir/$port.conf" | tail -n 1; }
lock() { exec 9> "${EKIT_LOCK:-/run/ekit-setting.lock}" && flock -w 5 9 || no "busy"; }
model() { tr '\0' ' ' < /proc/device-tree/compatible 2> /dev/null; }
ports() { for f in "$dir"/*.conf; do f=${f##*/}; echo "${f%.conf}"; done; }
used() { systemctl is-enabled -q "ekit-monitor@$1" 2> /dev/null || systemctl is-active -q "ekit-monitor@$1"; }
case $req in
"cam "*)
    cam=${EKIT_CAM:-/usr/local/sbin/ekit-cam} file=$dir/camera.rules new=$dir/.camera.rules.new
    [ -x "$cam" ] || no "ekit-cam is not there"
    lock
    [ -f "$file" ] || : > "$file" || no "cannot write the conditions"
    line=${req#cam ??? }
    case $req in
    "cam add R "*|"cam add P "*) { cat "$file"; printf '%s\n' "$line"; } > "$new" ;;
    "cam del R "*|"cam del P "*)
        grep -qxF -e "$line" "$file" || no "no such condition"
        grep -vxF -e "$line" "$file" > "$new" ;;
    "cam types "*) { grep -v '^T ' "$file"; printf 'T %s\n' "${req#cam types }"; } > "$new" ;;
    *) no "cam add, cam del, cam types" ;;
    esac
    # an expression can need much memory or time: not more than this
    case $req in "cam del "*) ;; *)
        why=$(ulimit -v 65536; timeout 3 "$cam" -C "$new" 2>&1) || { rm -f "$new"; no "${why:-the expression takes too long}"; } ;;
    esac
    chmod 644 "$new" && mv -f "$new" "$file" || no "cannot write the conditions"
    echo "ok"
    exit 0 ;;
esac
if [ $# = 1 ] && [ "$1" = list ]; then
    set +f; all=$(ports); set -f
    case $(model) in *bcm2711*) pi=4 ;; *bcm2712*) pi=5 ;; *) pi= ;; esac
    sep=
    printf 'ok {"max":%d,"uarts":%d,"ports":[' "$MAX" "$UARTS"
    for p in $all; do
        on=0; used "$p" && on=1
        there=0; [ -c "/dev/$p" ] && there=1
        rx=; share=
        case $pi$p in
        4ttyAMA2|5ttyAMA1) rx="GPIO1 28" ;;
        4ttyAMA3|5ttyAMA2) rx="GPIO5 29" ;;
        4ttyAMA4) rx="GPIO9 21" share=SPI0 ;;
        5ttyAMA3) rx="GPIO9 21" ;;
        4ttyAMA5|5ttyAMA4) rx="GPIO13 33" ;;
        5ttyAMA0) rx="GPIO15 10" ;;
        esac
        printf '%s{"name":"%s","on":%d,"there":%d,"rx":"%s","share":"%s"}' "$sep" "$p" $on $there "$rx" "$share"
        sep=,
    done
    echo ']}'
    exit 0
fi
if [ $# = 2 ]; then
    port=$1
    [ -f "$dir/$port.conf" ] || no "no such port"
    lock
    case $2 in
    on)
        set +f; all=$(ports); set -f
        n=1 u=0
        case $port in ttyAMA*) u=1 ;; esac
        for p in $all; do
            [ "$p" != "$port" ] && used "$p" || continue
            n=$((n + 1))
            case $p in ttyAMA*) u=$((u + 1)) ;; esac
        done
        [ $n -le "$MAX" ] || no "at most $MAX monitors"
        [ $u -le "$UARTS" ] || no "at most $UARTS UARTs of the Raspberry Pi"
        if [ "$port" = ttyAMA4 ] && [ -e /etc/systemd/system/ekit-uart4.service ] && ! systemctl start ekit-uart4 2> /dev/null; then
            why=$(journalctl -u ekit-uart4 -n 5 -o cat 2> /dev/null | sed -n 's/^ekit-uart4: //p' | tail -n 1)
            systemctl reset-failed ekit-uart4 2> /dev/null
            no "${why:-UART4 did not start}"
        fi
        systemctl enable --now "ekit-monitor@$port" 2> /dev/null || no "cannot start the monitor" ;;
    off)
        systemctl disable --now "ekit-monitor@$port" 2> /dev/null || no "cannot stop the monitor"
        systemctl stop "ekit-rxfifo@$port"
        if [ "$port" = ttyAMA4 ] && [ -e /etc/systemd/system/ekit-uart4.service ]; then
            systemctl stop ekit-uart4
            [ ! -e /run/ekit-uart4 ] || no "$(journalctl -u ekit-uart4 -n 5 -o cat 2> /dev/null | sed -n 's/^ekit-uart4: //p' | tail -n 1) (the monitor is off)"
        fi ;;
    modbus|hart|unknown)
        old=$(has PROTOCOL)
        [ "${old:-modbus}" = "$2" ] || save "$(has SETTING)" "$2" ;;
    *) no "on, off, modbus, hart, unknown" ;;
    esac
    echo "ok $port $2"
    exit 0
fi
[ $# = 4 ] || [ $# = 5 ] || no "PORT BAUD PARITY STOP [PROTOCOL]"
port=$1 baud=$2 parity=$3
conf=$dir/$port.conf
[ -f "$conf" ] || no "no such port"
case $parity in none|even|odd) ;; *) no "parity: none, even, odd" ;; esac
oldp=$(has PROTOCOL); oldp=${oldp:-modbus}
proto=${5:-$oldp}
case $proto in modbus|hart|unknown) ;; *) no "protocol: modbus, hart, unknown" ;; esac
case $4 in 1) stop=one ;; 2) stop=two ;; *) no "stop bits: 1, 2" ;; esac
# GAP in ms, the end of a frame, for BAUD PARITY STOP. A PL011 (ttyAMA, FIFO level 1/8) gives 4 bytes at a time on a Pi 4 / 5,
# 2 on the others; a rest of 3 (1) bytes comes 32 bits after its last one: GAP is a little more than these characters and
# 32 bits, else a frame is cut before its rest. Others (USB converters): 3 characters, 2 ms at least
auto() {
    case $1 in 1200|9600|19200|38400|115200) ;; *) return ;; esac
    char=10; [ "$2" = none ] || char=11; [ "$3" = one ] || char=$((char + 1))
    case $port in
    ttyAMA*)
        left=1; model | grep -q 'bcm271[12]' && left=3
        n=$(((left * char + 32) * 10500 / $1 + 1)) ;;
    *)  n=$((3 * char * 10000 / $1 + 1)); [ $n -ge 20 ] || n=20 ;;
    esac
    echo $((n / 10)).$((n % 10))
}
gap=$(auto "$baud" "$parity" "$stop")
[ -n "$gap" ] || no "baud: 1200, 9600, 19200, 38400, 115200"
lock
old=$(has SETTING)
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
[ "$new" = "$old" ] && [ "$proto" = "$oldp" ] && { echo "ok $new"; exit 0; }
save "$new" "$proto"
echo "ok $new"
