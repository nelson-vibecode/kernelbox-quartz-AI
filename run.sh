#!/bin/bash
# Compila, copia o binario para o $HOME (o Android nao executa arquivos do /sdcard
# nem de AndroidIDEProjects) e executa. Uso: bash ./run.sh
set -e
cd "$(dirname "$0")"
bash ./build.sh
bash ./build_apps.sh || echo "[!] apps/ nao compilou (o Quartz roda mesmo assim)"
bash ./build_native.sh || echo "[!] native/ nao compilou (precisa do NDK; o Quartz roda mesmo assim)"
if [ -x "$HOME/kbox_fs/bin/appimage" ]; then echo "[+] appimage pronto"; fi
cp kbox_system "$HOME/kbox_system"
chmod +x "$HOME/kbox_system"
export DISPLAY="${DISPLAY:-127.0.0.1:0}"
cd "$HOME"
exec ./kbox_system
