#!/bin/sh
# Holt die Abhaengigkeiten, richtet den Cross-Compiler (Zig) ein und baut build/sendspin-radio.
set -e
cd "$(dirname "$0")"
D=$PWD
fetch() {  # Verzeichnis URL Commit
    [ -d "$1" ] && return
    git init -q "$1"
    git -C "$1" fetch -q --depth 1 "$2" "$3"
    git -C "$1" checkout -q FETCH_HEAD
}
fetch sendspin-cpp https://github.com/Sendspin/sendspin-cpp aaf82f90133f5b03efd4342299c740e92f0f0652
fetch stb https://github.com/nothings/stb 21866938dc8288aec83f31bb02e655a0d3847cd7
git -C sendspin-cpp apply --reverse --check ../patches/sendspin-cpp-linux-2.6.26.patch 2>/dev/null ||
    git -C sendspin-cpp apply ../patches/sendspin-cpp-linux-2.6.26.patch
[ -f app/config.h ] || { cp app/config.example.h app/config.h; echo "app/config.h angelegt - bitte anpassen"; }

[ -d .venv ] || python3 -m venv .venv
.venv/bin/pip -q install ziglang==0.17.1 cmake ninja

# Zig bringt fuer ARMv5 keine atomaren Operationen mit, daher tc/atomics_armv5.c
ZIG="$D/.venv/bin/python -m ziglang"
FLAGS="-target arm-linux-musleabi -mcpu=arm926ej_s -fno-sanitize=undefined"
$ZIG cc $FLAGS -O2 -c tc/atomics_armv5.c -o tc/atomics.o
for t in cc c++; do
    cat > tc/$t <<EOF
#!/bin/sh
L="$D/tc/atomics.o"
for a; do case "\$a" in -c|-E|-S) L="";; esac; done
exec $ZIG $t $FLAGS "\$@" \$L
EOF
done
for t in ar ranlib; do printf '#!/bin/sh\nexec %s %s "$@"\n' "$ZIG" $t > tc/$t; done
chmod +x tc/cc tc/c++ tc/ar tc/ranlib

PATH="$D/.venv/bin:$PATH"
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=arm \
    -DCMAKE_C_COMPILER="$D/tc/cc" -DCMAKE_CXX_COMPILER="$D/tc/c++" -DCMAKE_AR="$D/tc/ar" \
    -DCMAKE_RANLIB="$D/tc/ranlib" -DSENDSPIN_USE_CCACHE=OFF .
cmake --build build --target sendspin-radio
ls -l build/sendspin-radio
