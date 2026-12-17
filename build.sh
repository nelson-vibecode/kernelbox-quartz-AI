#!/bin/bash
# Build SEM libc/sysroot: so precisa do clang (headers freestanding do proprio clang).
# Uso: ./build.sh          compila
#      ./build.sh run      compila e executa
set -e
CC="${CC:-clang}"
CFLAGS="-O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables"
LDFLAGS="-static -no-pie -nostdlib -Wl,-e,_start"
SRC_DIR="src"
BUILD_DIR="build"
TARGET="kbox_system"

rm -rf "$BUILD_DIR" "$TARGET"
mkdir -p "$BUILD_DIR"

echo "[*] Compiling..."
OBJS=()
for f in "$SRC_DIR"/*.c; do
    base="$(basename "$f" .c)"
    $CC $CFLAGS -I"$SRC_DIR" -c "$f" -o "$BUILD_DIR/$base.o"
    OBJS+=("$BUILD_DIR/$base.o")
done

echo "[*] Linking..."
$CC $CFLAGS $LDFLAGS -o "$TARGET" "${OBJS[@]}"
echo "[+] Build complete: ./$TARGET"

if [ "${1:-}" = "run" ]; then
    echo "-----------------------------------------"
    # O Android nao executa arquivos de AndroidIDEProjects: roda a copia na home
    cp "$TARGET" "$HOME/$TARGET"
    chmod +x "$HOME/$TARGET"
    export DISPLAY="${DISPLAY:-127.0.0.1:0}"
    (cd "$HOME" && ./"$TARGET") || true
    echo "-----------------------------------------"
fi
