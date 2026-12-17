#!/bin/bash
# Compila os programas de native/ (precisam do libc do Android: dlopen) com o clang do NDK
# e instala em $HOME/kbox_fs/bin. Uso: bash ./build_native.sh
#   Se nao achar o NDK sozinho:  CC="/caminho/aarch64-linux-android24-clang" bash ./build_native.sh
set -e
cd "$(dirname "$0")"
OUT="${KBOX_FS:-$HOME/kbox_fs}/bin"; mkdir -p "$OUT"

find_cc() {
    [ -n "$CC" ] && { echo "$CC"; return; }
    local roots=("$ANDROID_NDK_HOME" "$ANDROID_NDK_ROOT" "$ANDROID_NDK")
    for sdk in "$ANDROID_SDK_ROOT" "$ANDROID_HOME" "$HOME/android-sdk" "$HOME/Android/Sdk" "$PREFIX/share/android-sdk"; do
        [ -n "$sdk" ] && roots+=("$sdk"/ndk/* "$sdk/ndk-bundle")
    done
    for r in "${roots[@]}"; do
        [ -d "$r" ] || continue
        for c in "$r"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android*-clang; do
            [ -x "$c" ] && { echo "$c"; return; }
        done
    done
    command -v aarch64-linux-android24-clang 2>/dev/null || true
}
CC="$(find_cc)"
if [ -z "$CC" ]; then
    echo "[!] NDK nao encontrado. Rode:  CC=/caminho/do/ndk/.../bin/aarch64-linux-android24-clang bash ./build_native.sh"
    exit 1
fi
echo "[*] usando: $CC"
for f in native/*.c; do
    n="$(basename "$f" .c)"
    echo "[*] native/$n.c -> $OUT/$n"
    "$CC" -O2 -fPIE -pie "$f" -o "$OUT/$n" -ldl
    chmod 755 "$OUT/$n"
done
echo "[+] Pronto. No terminal do Quartz:  soload <lib.so> [funcao args...]"
