#!/usr/bin/env bash
# Gera a ISO bootavel do FydelisTechOS (com instalador dentro).
# Autor: Adiel Santos Fontes (fyd_). Uso: ./gerar-iso.sh
set -euo pipefail
cd "$(dirname "$0")"

if [ ! -f build/fydelterm.img ] || [ ! -f build/BOOTX64.EFI ]; then
    echo "Imagem ainda nao compilada: compilando primeiro..."
    ./compilar.sh
fi

python3 scripts/gerar_iso.py build/fydelterm.img build/BOOTX64.EFI \
    build/fydelistechos.iso

echo
echo "ISO pronta: build/fydelistechos.iso"
echo "Testar no QEMU:  make run-iso"
echo "Instalar: ligue pela ISO, tecla 1 (terminal), digite: instalar"
echo "Confira o disco alvo (modelo/serial/tamanho) antes de confirmar"
echo "com: instalar APAGAR  (backup e feito antes de apagar)."
echo "AVISO: primeiro num disco de teste, nunca direto no principal."
