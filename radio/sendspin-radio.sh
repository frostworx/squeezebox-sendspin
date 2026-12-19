#!/bin/sh
echo 2 > /proc/cpu/alignment     # sonst schlaegt die Verschluesselung fehl
export HOME=/etc TZ=CET-1CEST,M3.5.0,M10.5.0/3
# Netzwerkkabel ueberwachen. Ohne Kabel muss eth0 seine Adresse verlieren, sonst
# laufen die Routen weiter darueber und der Server ist per WLAN nicht erreichbar.
# Wird das Kabel im Betrieb eingesteckt, bleibt eine bestehende WLAN-Verbindung
# (Route zum Server weiter ueber eth1): keine Unterbrechung, der Player bleibt in der Gruppe.
PID=/var/run/udhcpc.eth0.pid
NEU=/tmp/sendspin-netzwechsel
SERVER=$(sed 's|.*//||; s|:.*||' /etc/sendspin-url)
restart_client() { touch $NEU; killall sendspin-radio 2>/dev/null; }
linked() {  # steht die Verbindung zum Server ueber diese Schnittstelle?
	ip=$(ifconfig $1 | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')
	[ -n "$ip" ] && netstat -tn | grep ESTABLISHED | grep -F " $SERVER:8927 " | grep -qF " $ip:"
}
pin() {
	gw=$(route -n | awk '$1 == "0.0.0.0" && $8 == "eth1" { print $2; exit }')
	[ -n "$gw" ] && route add -host $SERVER gw $gw dev eth1 && pinned=1
}
unpin() { [ -n "$pinned" ] && route del -host $SERVER 2>/dev/null; pinned=; }
(
	sleep 8
	ifconfig eth0 up; sleep 4
	boot=1 gone=0 pinned=
	while true; do
		if [ "$(cat /sys/class/net/eth0/carrier 2>/dev/null)" = 1 ]; then
			gone=0
			if ! kill -0 "$(cat $PID 2>/dev/null)" 2>/dev/null; then
				keep=
				[ $boot = 0 ] && linked eth1 && pin && keep=1
				udhcpc -b -i eth0 -p $PID -s /etc/network/udhcpc_action -H SqueezeboxRadio
				# sonst (auch beim Start) die Verbindung neu ueber das Kabel aufbauen
				[ -n "$keep" ] || { sleep 3; restart_client; }
			elif [ -n "$pinned" ] && ! linked eth1; then
				unpin    # WLAN-Verbindung ist weg: ab jetzt das Kabel
			fi
		elif ifconfig eth0 | grep -q "inet addr"; then
			gone=$((gone + 1))
			if [ $gone -ge 2 ]; then    # kurze Wackler ignorieren
				used=
				linked eth0 && used=1
				kill "$(cat $PID 2>/dev/null)" 2>/dev/null
				rm -f $PID
				ifconfig eth0 0.0.0.0    # entfernt auch die Routen
				unpin
				[ -n "$used" ] && restart_client
			fi
		fi
		boot=0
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
