#!/bin/sh
# Installs or removes the Sendspin player on a Squeezebox Radio.
#
#   ./install.sh -m MUSIC-ASSISTANT-IP [-n name] [-t title] [-l de|en|fr|es|nl] [-H HOME-ASSISTANT-IP -w WEBHOOK-ID] [-V version] RADIO-IP
#   ./install.sh -u RADIO-IP            # uninstall, restore the original interface
#
# Requires SSH enabled on the radio and build/sendspin-radio (from a release or ./setup.sh).
set -eu
cd "$(dirname "$0")"

usage() { sed -n '3,6p' "$0" | cut -c3-; exit 1; }
MA="" NAME="Radio" TITEL="Sendspin" REMOVE=0 HA="" WEBHOOK="" SPRACHE="" VERSION=""
while getopts "m:n:t:l:H:w:V:uh" o; do
    case $o in
        m) MA=$OPTARG ;;
        n) NAME=$OPTARG ;;
        t) TITEL=$OPTARG ;;
        l) case $OPTARG in de|en|fr|es|nl) SPRACHE=$OPTARG ;; *) usage ;; esac ;;
        H) HA=$OPTARG ;;
        w) WEBHOOK=$OPTARG ;;
        V) VERSION=$OPTARG ;;
        u) REMOVE=1 ;;
        *) usage ;;
    esac
done
shift $((OPTIND - 1))
[ $# -eq 1 ] || usage
IP=$1

TMP=$(mktemp -d)
# One connection for everything, so the password is asked only once
SSH_OPTS="-o HostKeyAlgorithms=+ssh-rsa -o KexAlgorithms=+diffie-hellman-group14-sha1,diffie-hellman-group1-sha1
 -o Ciphers=+aes128-cbc -o MACs=+hmac-sha1 -o ConnectTimeout=10
 -o ControlMaster=auto -o ControlPath=$TMP/s -o ControlPersist=60"
r() { ssh $SSH_OPTS "root@$IP" "$@"; }
trap 'ssh $SSH_OPTS -O exit "root@$IP" 2>/dev/null || true; rm -rf "$TMP"' EXIT

# Copy a file and confirm it by checksum (the old SSH server sometimes reports an
# error after a transfer although everything arrived)
put() {  # source target mode
    sum=$(md5sum "$1" | cut -d' ' -f1)
    for attempt in 1 2 3; do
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
    echo "Copying $1 failed" >&2
    exit 1
}

echo "Connecting to $IP (radio password, factory default: 1234) ..."
r "grep -q 'Baby Board' /proc/cpuinfo" || { echo "No connection, or this is not a Squeezebox Radio." >&2; exit 1; }

if [ $REMOVE -eq 1 ]; then
    r "rm -f /etc/init.d/rcS.local /etc/init.d/sendspin-radio.sh /usr/bin/sendspin-radio /etc/sendspin-* /etc/.sendspin*; sync" || true
    echo "Removed. The radio restarts into the original interface."
    r "(sleep 1; reboot) >/dev/null 2>&1 </dev/null &" || true
    exit 0
fi

[ -n "$MA" ] || usage
[ -z "$HA$WEBHOOK" ] || { [ -n "$HA" ] && [ -n "$WEBHOOK" ]; } || { echo "-H and -w must be used together." >&2; exit 1; }
[ -f build/sendspin-radio ] || { echo "build/sendspin-radio is missing - run ./setup.sh first." >&2; exit 1; }

echo "Copying files ..."
put build/sendspin-radio /usr/bin/sendspin-radio 755
put radio/sendspin-radio.sh /etc/init.d/sendspin-radio.sh 755
put radio/sendspin-mixer.sh /etc/sendspin-mixer.sh 755
put radio/wpa_action /etc/network/wpa_action 755
put radio/interfaces /etc/network/interfaces 644
printf 'ws://%s:8927/sendspin\n' "$MA" > "$TMP/url"
printf '%s\n' "$NAME" > "$TMP/name"
printf '%s\n' "$TITEL" > "$TMP/titel"
put "$TMP/url" /etc/sendspin-url 644
put "$TMP/name" /etc/sendspin-name 644
put "$TMP/titel" /etc/sendspin-titel 644
# Fuer die Update-Anzeige in Home Assistant (siehe update.py); ohne -V (z.B. Eigenbau) bleibt es leer
if [ -n "$VERSION" ]; then
    printf '%s\n' "$VERSION" > "$TMP/version"
    put "$TMP/version" /etc/sendspin-version 644
fi
# Without -l the language chosen in the menu is kept (factory default: English)
if [ -n "$SPRACHE" ]; then
    printf '%s\n' "$SPRACHE" > "$TMP/sprache"
    put "$TMP/sprache" /etc/sendspin-sprache 644
fi
# Without -H/-w an existing setting is kept
if [ -n "$HA" ]; then
    printf '%s 8123 %s\n' "$HA" "$WEBHOOK" > "$TMP/ha"
    put "$TMP/ha" /etc/sendspin-ha 600
fi
# Autostart last, so an earlier abort changes nothing
put radio/rcS.local /etc/init.d/rcS.local 755

r "rm -f /etc/sendspin-aus /etc/sendspin-einmal; sync" || true
r "(sleep 1; reboot) >/dev/null 2>&1 </dev/null &" || true
echo "Done. The radio restarts and appears as \"$NAME\" in Music Assistant in about a minute."
