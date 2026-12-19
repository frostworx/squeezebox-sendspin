#!/bin/sh
# Pack the release archive into dist/ (run ./setup.sh first).
set -eu
cd "$(dirname "$0")/.."
P=dist/squeezebox-sendspin
rm -rf dist
mkdir -p $P/build $P/radio $P/licenses
cp build/sendspin-radio $P/build/
cp radio/* $P/radio/
cp install.sh LICENSE README.md README.de.md $P/
cp -r docs $P/
for d in build/_deps/*-src; do
    n=$(basename "$d" -src)
    for f in "$d"/LICENSE* "$d"/COPYING*; do
        [ -f "$f" ] && cp "$f" "$P/licenses/$n-$(basename "$f")"
    done
done
cp stb/LICENSE $P/licenses/stb-LICENSE
cp .venv/lib/python3*/site-packages/ziglang/lib/libc/musl/COPYRIGHT $P/licenses/musl-COPYRIGHT
cp .venv/lib/python3*/site-packages/ziglang/lib/libcxx/LICENSE.TXT $P/licenses/libcxx-LICENSE.TXT
# never ship anything private
if grep -rqaE "/home/|192\.168\.(12[0-9])\.|squeezebox_[0-9a-f]{12}|kenfenheuer\.net" $P; then
    echo "Private data found in the package:" >&2
    grep -rlaE "/home/|192\.168\.(12[0-9])\.|squeezebox_[0-9a-f]{12}|kenfenheuer\.net" $P >&2
    exit 1
fi
tar -czf dist/squeezebox-sendspin.tar.gz -C dist squeezebox-sendspin
(cd dist && sha256sum squeezebox-sendspin.tar.gz > squeezebox-sendspin.tar.gz.sha256)
ls -l dist
