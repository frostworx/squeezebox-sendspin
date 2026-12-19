#!/bin/sh
# Laedt das neueste fertige Release und installiert es auf einem Radio (ohne selbst zu bauen).
#
#   ./get.sh -m IP-MUSIC-ASSISTANT [-n Name] [-t Titel] [-l de|en|fr|es|nl] [-H IP-HOME-ASSISTANT -w WEBHOOK-ID] IP-RADIO
#   ./get.sh -u IP-RADIO
set -eu
URL=https://github.com/olafkenfenheuer/squeezebox-sendspin/releases/latest/download
FILE=squeezebox-sendspin.tar.gz
DIR=$(mktemp -d)
trap 'rm -rf "$DIR"' EXIT
echo "Lade das neueste Release ..."
curl -fsSL -o "$DIR/$FILE" "$URL/$FILE"
curl -fsSL -o "$DIR/$FILE.sha256" "$URL/$FILE.sha256"
(cd "$DIR" && sha256sum -c --quiet "$FILE.sha256")
tar -xzf "$DIR/$FILE" -C "$DIR"
"$DIR/squeezebox-sendspin/install.sh" "$@"
