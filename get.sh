#!/bin/sh
# Downloads the latest release and installs it on a radio (no build needed).
#
#   ./get.sh -m MUSIC-ASSISTANT-IP [-n name] [-t title] [-l de|en|fr|es|nl] [-H HOME-ASSISTANT-IP -w WEBHOOK-ID] RADIO-IP
#   ./get.sh -u RADIO-IP
set -eu
URL=https://github.com/olafkenfenheuer/squeezebox-sendspin/releases/latest/download
FILE=squeezebox-sendspin.tar.gz
DIR=$(mktemp -d)
trap 'rm -rf "$DIR"' EXIT
echo "Downloading the latest release ..."
TAG=$(curl -fsSL https://api.github.com/repos/olafkenfenheuer/squeezebox-sendspin/releases/latest | grep -m1 '"tag_name"' | sed -E 's/.*: *"([^"]+)".*/\1/') || TAG=""
curl -fsSL -o "$DIR/$FILE" "$URL/$FILE"
curl -fsSL -o "$DIR/$FILE.sha256" "$URL/$FILE.sha256"
(cd "$DIR" && sha256sum -c --quiet "$FILE.sha256")
tar -xzf "$DIR/$FILE" -C "$DIR"
"$DIR/squeezebox-sendspin/install.sh" ${TAG:+-V "$TAG"} "$@"
