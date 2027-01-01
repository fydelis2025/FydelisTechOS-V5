#!/bin/sh
# FydelisTechOS — build reproduzivel do app ELF de exemplo (hello.elf)
# Autor: Adiel Santos Fontes (fyd_). Uso: sh build.sh [cabecalho]
#   Gera hello.elf (PIE ET_DYN, sem libc) ao lado deste script.
#   Com o argumento "cabecalho", gera tambem hello_elf.h (bytes em C)
#   para embutir no kernel e chamar fyd_userland_executar_elf().
set -eu
cd "$(dirname "$0")"
CC="${CC:-gcc}"

"$CC" -Os -m64 -ffreestanding -fno-stack-protector -fno-builtin \
      -nostdlib -fPIE -static-pie -Wl,-e,_start -Wl,-z,noexecstack \
      -Wall -Wextra -o hello.elf hello.c

echo "hello.elf gerado:"
file hello.elf 2>/dev/null || true
readelf -h hello.elf 2>/dev/null | grep -E 'Type:|Entry' || true

if [ "${1:-}" = "cabecalho" ]; then
    python3 - <<'PY'
dados = open('hello.elf', 'rb').read()
with open('hello_elf.h', 'w') as f:
    f.write('/* Gerado por build.sh cabecalho — nao editar a mao. */\n')
    f.write('#ifndef FYD_HELLO_ELF_H\n#define FYD_HELLO_ELF_H\n')
    f.write('static const unsigned char fyd_hello_elf[] = {\n')
    for i in range(0, len(dados), 12):
        f.write('    ' + ','.join('0x%02x' % b for b in dados[i:i+12]) + ',\n')
    f.write('};\nstatic const unsigned int fyd_hello_elf_tam = %d;\n' % len(dados))
    f.write('#endif\n')
print('hello_elf.h gerado (%d bytes)' % len(dados))
PY
fi
