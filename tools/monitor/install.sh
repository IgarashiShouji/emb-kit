#!/bin/sh
# install.sh PORT SETTING [USER]: a Raspberry Pi as a MODBUS RTU monitor (#31), run as root, e.g.
#   sudo tools/monitor/install.sh ttyAMA5 38400,none,one,GAP=1.7,cpu=3 gentoo      (Pi 2 / 3: GAP=1.2)
# /usr/local/bin/ekit and /usr/local/sbin/rxfifo (tools/rxfifo) must be there. It copies the monitor, the page and
# the units, and starts nothing; an existing /etc/ekit/PORT.conf stays. USER: runs the monitor (default: SUDO_USER).
set -e
port=$1; setting=$2; user=${3:-$SUDO_USER}
[ -n "$port" ] && [ -n "$setting" ] && [ -n "$user" ] || { sed -n '2,5p' "$0"; exit 2; }
[ "$(id -u)" = 0 ] || { echo "install.sh: run it as root"; exit 1; }
id "$user" > /dev/null
[ -c "/dev/$port" ] || echo "note: /dev/$port is not there now"
for f in /usr/local/bin/ekit /usr/local/sbin/rxfifo; do [ -x $f ] || { echo "$f: not there"; exit 1; }; done
top=$(cd "$(dirname "$0")/../.." && pwd); here=$top/tools/monitor
install -d /usr/local/share/ekit/web /etc/ekit
install -m 644 "$top/examples/modbus_monitor.rb" /usr/local/share/ekit/
install -m 644 "$here/index.html" "$here/timeline.html" "$here/regdefs.js" "$here/timeline.js" "$here/sequence.js" "$here/camera.js" "$here/conditions.js" /usr/local/share/ekit/web/
install -m 644 "$here/ekit-rxfifo@.service" "$here/ekit-cpu.service" "$here/ekit-web.service" "$here/ekit-setting.socket" "$here/ekit-setting@.service" /etc/systemd/system/
install -m 755 "$here/ekit-setting.sh" /usr/local/sbin/ekit-setting
sed "s/@USER@/$user/" "$here/ekit-monitor@.service" > /etc/systemd/system/ekit-monitor@.service
install -m 644 "$here/ekit.tmpfiles" /etc/tmpfiles.d/ekit.conf
[ -e "/etc/ekit/$port.conf" ] || echo "SETTING=$setting" > "/etc/ekit/$port.conf"
# cpu=N: the kernel hands the received data over in a workqueue: keep it on that CPU too, else a loaded system delays it
cpu=$(sed -n 's/.*[=,]cpu=\([0-9][0-9]*\).*/\1/p' "/etc/ekit/$port.conf")
[ -z "$cpu" ] || printf 'w /sys/devices/virtual/workqueue/cpumask - - - - %x\n' $((1 << cpu)) >> /etc/tmpfiles.d/ekit.conf
# UART4 of a Pi 4 shares its pins with SPI0: switched while the system runs (#34)
if [ "$port" = ttyAMA4 ] && tr '\0' ' ' < /proc/device-tree/compatible | grep -q bcm2711; then
    install -m 755 "$here/ekit-uart4.sh" /usr/local/sbin/ekit-uart4
    install -m 644 "$here/ekit-uart4.service" /etc/systemd/system/
    for u in monitor rxfifo; do install -D -m 644 "$here/ekit-uart4.dropin" "/etc/systemd/system/ekit-$u@ttyAMA4.service.d/uart4.conf"; done
fi
sed "s/@USER@/$user/" "$here/ekit-cam.service" > /etc/systemd/system/ekit-cam.service      # a camera (#37): only with /usr/local/sbin/ekit-cam, starts nothing
systemd-tmpfiles --create /etc/tmpfiles.d/ekit.conf
systemctl daemon-reload
echo "installed: /etc/ekit/$port.conf: $(cat "/etc/ekit/$port.conf")"
echo "start:  \"Devices\" on the page, or systemctl start ekit-monitor@$port (enable --now: at each boot too)"
echo "web:    copy $here/ekit.apache.conf into the configuration of Apache, or without Apache"
echo "        (/usr/local/sbin/ekit-web, see the README): systemctl enable --now ekit-web"
echo "        baud rate, parity, stop bits from the page, for everyone who reaches it: systemctl enable --now ekit-setting.socket"
