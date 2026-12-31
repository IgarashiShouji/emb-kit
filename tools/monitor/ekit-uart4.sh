#!/bin/sh
# ekit-uart4 start | stop: GPIO8 / 9 of a Raspberry Pi 4 for UART4 (ttyAMA4) or for SPI0, without a reboot (#34)
# run by ekit-uart4.service as root. start: SPI0 off, UART4 on; stop: back to SPI0. Nothing is written to config.txt.
bus=/sys/bus/platform/drivers/spi-bcm2835 spi=fe204000.spi mark=/run/ekit-uart4
no() { echo "ekit-uart4: $1" >&2; exit 1; }
# a program that has a device open
user_of() {
    p=$(find /proc/[0-9]*/fd -lname "$1" 2> /dev/null | head -n 1 | cut -d/ -f3)
    [ -z "$p" ] || cat "/proc/$p/comm"
}
case $1 in
start)
    [ ! -c /dev/ttyAMA4 ] || exit 0                    # dtoverlay=uart4 in config.txt: not ours
    tr '\0' ' ' < /proc/device-tree/compatible | grep -q bcm2711 || no "only for a Raspberry Pi 4"
    # SPI0 must be complete before, and off before UART4 comes: the kernel lets both take GPIO8 and does not give it back
    # (then only a reboot helps)
    [ "$(tr -d '\0' < /proc/device-tree/soc/spi@7e204000/status)" != okay ] || modprobe spi_bcm2835
    if [ -e $bus/$spi ]; then
        for d in /sys/bus/spi/devices/spi0.*; do
            [ -e "$d/driver" ] || continue
            [ "$(basename "$(readlink "$d/driver")")" = spidev ] || no "SPI0 is used by a driver of the kernel"
        done
        who=$(user_of '/dev/spidev0.*'); [ -z "$who" ] || no "SPI0 is in use: $who"
        echo $spi > $bus/unbind || no "cannot stop SPI0"
        echo spi > $mark
    else echo none > $mark; fi
    dtoverlay uart4; udevadm settle -t 3
    [ -c /dev/ttyAMA4 ] && exit 0
    dtoverlay -r uart4 2> /dev/null; [ "$(cat $mark)" != spi ] || echo $spi > $bus/bind; rm -f $mark
    no "UART4 did not start" ;;
stop)
    [ -e $mark ] || exit 0
    who=$(user_of /dev/ttyAMA4); [ -z "$who" ] || no "ttyAMA4 is in use: $who"
    dtoverlay -r uart4 || no "cannot stop UART4"
    [ "$(cat $mark)" != spi ] || echo $spi > $bus/bind || no "SPI0 did not start: a reboot is needed"
    rm -f $mark ;;
*) sed -n '2,3p' "$0"; exit 2 ;;
esac
