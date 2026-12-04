#!/bin/bash
# Compila cada apps/*.c (cada um com seu main) para kbox_fs/bin/<nome>.
# Uso: ./build_apps.sh            (todos)
#      ./build_apps.sh hello      (so apps/hello.c)
# Depois, dentro do kern:  exec bin/hello
set -e
CC="${CC:-clang}"
KBOX_FS="${KBOX_FS:-$HOME/kbox_fs}"
OUT="$KBOX_FS/bin"
mkdir -p "$OUT"

CFLAGS="-O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables"
LDFLAGS="-static -no-pie -nostdlib -Wl,-e,_start"

if [ $# -gt 0 ]; then names=("$@"); else
    names=(); for f in apps/*.c; do names+=("$(basename "$f" .c)"); done
fi

for n in "${names[@]}"; do
    echo "[*] apps/$n.c -> $OUT/$n"
    $CC $CFLAGS -Iapps -Ilibc/include $LDFLAGS "apps/$n.c" -o "$OUT/$n"
    chmod 755 "$OUT/$n"
done
echo "[+] Pronto. No kern: exec bin/<nome>"
