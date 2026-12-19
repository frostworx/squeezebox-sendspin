#!/bin/sh
echo 2 > /proc/cpu/alignment     # sonst schlaegt die Verschluesselung fehl
export HOME=/etc TZ=CET-1CEST,M3.5.0,M10.5.0/3
# Netzwerkkabel ueberwachen. Ohne Kabel muss eth0 seine Adresse verlieren, sonst
# laufen die Routen weiter darueber und der Server ist per WLAN nicht erreichbar.
PID=/var/run/udhcpc.eth0.pid
NEU=/tmp/sendspin-netzwechsel
restart_client() { touch $NEU; killall sendspin-radio 2>/dev/null; }
(
	sleep 8
	ifconfig eth0 up; sleep 4
	while true; do
		if [ "$(cat /sys/class/net/eth0/carrier 2>/dev/null)" = 1 ]; then
			if ! kill -0 "$(cat $PID 2>/dev/null)" 2>/dev/null; then
				udhcpc -b -i eth0 -p $PID -s /etc/network/udhcpc_action -H SqueezeboxRadio
				sleep 3; restart_client    # auch beim Start: Verbindung neu ueber das Kabel aufbauen
			fi
		elif ifconfig eth0 | grep -q "inet addr"; then
			kill "$(cat $PID 2>/dev/null)" 2>/dev/null
			rm -f $PID
			ifconfig eth0 0.0.0.0    # entfernt auch die Routen
			restart_client
		fi
		sleep 3
	done
) &
[ -x /etc/sendspin-mixer.sh ] && /etc/sendspin-mixer.sh >/dev/null 2>&1
fails=0
while [ $fails -lt 5 ]; do
	start=$(cut -d. -f1 /proc/uptime)
	/usr/bin/sendspin-radio -u "$(cat /etc/sendspin-url)" "$(cat /etc/sendspin-name 2>/dev/null || echo Radio)" >/var/log/sendspin.log 2>&1
	if [ -f $NEU ]; then
		rm -f $NEU    # gewollter Neustart zaehlt nicht als Absturz
	else
		[ $(($(cut -d. -f1 /proc/uptime) - start)) -lt 60 ] && fails=$((fails + 1)) || fails=0
	fi
	sleep 3
done
# Client stuerzt wiederholt ab: zurueck zur Originaloberflaeche
rm -f /var/run/squeezeplay.pid
/etc/init.d/squeezeplay start
