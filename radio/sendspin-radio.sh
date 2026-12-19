#!/bin/sh
echo 2 > /proc/cpu/alignment     # sonst schlaegt die Verschluesselung fehl
export HOME=/etc TZ=CET-1CEST,M3.5.0,M10.5.0/3
(
	sleep 8
	# Netzwerkkabel nutzen, falls gesteckt (sonst bleibt WLAN)
	ifconfig eth0 up; sleep 4
	[ "$(cat /sys/class/net/eth0/carrier 2>/dev/null)" = 1 ] &&
		udhcpc -b -i eth0 -p /var/run/udhcpc.eth0.pid -s /etc/network/udhcpc_action -H SqueezeboxRadio
) &
[ -x /etc/sendspin-mixer.sh ] && /etc/sendspin-mixer.sh >/dev/null 2>&1
fails=0
while [ $fails -lt 5 ]; do
	start=$(cut -d. -f1 /proc/uptime)
	/usr/bin/sendspin-radio -u "$(cat /etc/sendspin-url)" "$(cat /etc/sendspin-name 2>/dev/null || echo Radio)" >/var/log/sendspin.log 2>&1
	[ $(($(cut -d. -f1 /proc/uptime) - start)) -lt 60 ] && fails=$((fails + 1)) || fails=0
	sleep 3
done
# Client stuerzt wiederholt ab: zurueck zur Originaloberflaeche
rm -f /var/run/squeezeplay.pid
/etc/init.d/squeezeplay start
