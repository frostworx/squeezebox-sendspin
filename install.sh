#!/bin/sh
# Installiert oder entfernt den Sendspin-Player auf einer Squeezebox Radio.
#
#   ./install.sh -m IP-MUSIC-ASSISTANT [-n Name] [-t Titel] [-l de|en|fr|es|nl] [-H IP-HOME-ASSISTANT -w WEBHOOK-ID] IP-RADIO
#   ./install.sh -u IP-RADIO            # entfernen, Originaloberflaeche wiederherstellen
#
# Voraussetzung: SSH auf dem Radio aktiv und build/sendspin-radio vorhanden (Release oder ./setup.sh).
set -eu
cd "$(dirname "$0")"

usage() { sed -n '3,6p' "$0" | cut -c3-; exit 1; }
MA="" NAME="Radio" TITEL="Sendspin" REMOVE=0 HA="" WEBHOOK="" SPRACHE=""
while getopts "m:n:t:l:H:w:uh" o; do
    case $o in
        m) MA=$OPTARG ;;
        n) NAME=$OPTARG ;;
        t) TITEL=$OPTARG ;;
        l) case $OPTARG in de|en|fr|es|nl) SPRACHE=$OPTARG ;; *) usage ;; esac ;;
        H) HA=$OPTARG ;;
        w) WEBHOOK=$OPTARG ;;
        u) REMOVE=1 ;;
        *) usage ;;
    esac
done
shift $((OPTIND - 1))
[ $# -eq 1 ] || usage
IP=$1

TMP=$(mktemp -d)
# Eine Verbindung fuer alles: das Passwort wird nur einmal abgefragt
SSH_OPTS="-o HostKeyAlgorithms=+ssh-rsa -o KexAlgorithms=+diffie-hellman-group14-sha1,diffie-hellman-group1-sha1
 -o Ciphers=+aes128-cbc -o MACs=+hmac-sha1 -o ConnectTimeout=10
 -o ControlMaster=auto -o ControlPath=$TMP/s -o ControlPersist=60"
r() { ssh $SSH_OPTS "root@$IP" "$@"; }
trap 'ssh $SSH_OPTS -O exit "root@$IP" 2>/dev/null || true; rm -rf "$TMP"' EXIT

# Datei uebertragen und per Pruefsumme bestaetigen (der alte SSH-Server meldet
# nach Uebertragungen gelegentlich einen Fehler, obwohl alles angekommen ist)
put() {  # Quelle Ziel Rechte
    sum=$(md5sum "$1" | cut -d' ' -f1)
    for versuch in 1 2 3; do
        r "cat > $2.neu" < "$1" || true
        if r "md5sum $2.neu" | grep -q "^$sum"; then
            r "rm -f $2; mv $2.neu $2; chmod $3 $2" || true
            if r "md5sum $2" | grep -q "^$sum"; then
                echo "  $2"
                return
            fi
        fi
        sleep 2
    done
    echo "Uebertragung von $1 fehlgeschlagen" >&2
    exit 1
}

echo "Verbinde mit $IP (Passwort des Radios, ab Werk: 1234) ..."
r "grep -q 'Baby Board' /proc/cpuinfo" || { echo "Keine Verbindung, oder das ist keine Squeezebox Radio." >&2; exit 1; }

if [ $REMOVE -eq 1 ]; then
    r "rm -f /etc/init.d/rcS.local /etc/init.d/sendspin-radio.sh /usr/bin/sendspin-radio /etc/sendspin-* /etc/.sendspin*; sync" || true
    echo "Entfernt. Das Radio startet neu in die Originaloberflaeche."
    r "(sleep 1; reboot) >/dev/null 2>&1 </dev/null &" || true
    exit 0
fi

[ -n "$MA" ] || usage
[ -z "$HA$WEBHOOK" ] || { [ -n "$HA" ] && [ -n "$WEBHOOK" ]; } || { echo "-H und -w gehoeren zusammen." >&2; exit 1; }
[ -f build/sendspin-radio ] || { echo "build/sendspin-radio fehlt - zuerst ./setup.sh ausfuehren." >&2; exit 1; }

echo "Kopiere Dateien ..."
put build/sendspin-radio /usr/bin/sendspin-radio 755
put radio/sendspin-radio.sh /etc/init.d/sendspin-radio.sh 755
put radio/sendspin-mixer.sh /etc/sendspin-mixer.sh 755
printf 'ws://%s:8927/sendspin\n' "$MA" > "$TMP/url"
printf '%s\n' "$NAME" > "$TMP/name"
printf '%s\n' "$TITEL" > "$TMP/titel"
put "$TMP/url" /etc/sendspin-url 644
put "$TMP/name" /etc/sendspin-name 644
put "$TMP/titel" /etc/sendspin-titel 644
# Ohne -l bleibt die im Menue gewaehlte Sprache (Werkseinstellung: Englisch)
if [ -n "$SPRACHE" ]; then
    printf '%s\n' "$SPRACHE" > "$TMP/sprache"
    put "$TMP/sprache" /etc/sendspin-sprache 644
fi
# Ohne -H/-w bleibt eine vorhandene Einstellung erhalten
if [ -n "$HA" ]; then
    printf '%s 8123 %s\n' "$HA" "$WEBHOOK" > "$TMP/ha"
    put "$TMP/ha" /etc/sendspin-ha 600
fi
# Zuletzt der Autostart, damit ein Abbruch vorher nichts veraendert
put radio/rcS.local /etc/init.d/rcS.local 755

r "rm -f /etc/sendspin-aus /etc/sendspin-einmal; sync" || true
r "(sleep 1; reboot) >/dev/null 2>&1 </dev/null &" || true
echo "Fertig. Das Radio startet neu und erscheint in etwa einer Minute als \"$NAME\" in Music Assistant."
