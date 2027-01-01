#!/usr/bin/env bash
# Build limpa sem depender do relogio da maquina: apaga objetos e
# imagem antigos antes de compilar. Autor: Adiel Santos Fontes (fyd_).
set -euo pipefail
cd "$(dirname "$0")"
rm -rf build/src build/kernel.bin build/boot.bin build/BOOTX64.EFI \
       build/BOOTX64_unsigned.EFI build/fydelterm.img build/fydelterm.iso
make build/fydelterm.img
echo "Build limpa pronta: build/fydelterm.img"
echo "Para testar: make run"
