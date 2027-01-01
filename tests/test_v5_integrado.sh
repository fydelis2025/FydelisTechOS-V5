#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
make kernel CC="${CC:-gcc}" LD="${LD:-ld}" -j2 >/tmp/fyd-v5-build.log
gcc -g -rdynamic -no-pie -Iinclude tests/test_v5_host.c \
 build/src/core/fyd_kernel_fs.o build/src/core/fyd_usuarios.o build/src/core/fyd_auth_v5.o \
 build/src/security/fyd_audit.o build/src/core/fyd_servicos_v5.o build/src/core/fydai/fydai.o \
 build/src/core/fydai/fydai_math.o build/src/graphics/fyd_bmp.o build/src/graphics/png_kernel.o \
 build/src/graphics/fyd_sse2.o build/src/core/fydb/fydb.o build/src/security/fydperm.o \
 build/src/security/fycrypto.o build/src/security/fyd_sha256.o build/src/core/fyd_json.o -o /tmp/test_v5_host
gcc -Iinclude -Iinclude/core -Iinclude/drivers -Iinclude/security -Wall \
  -o /tmp/test_json_uvc tests/test_json_uvc_host.c src/core/fyd_json.c \
  src/drivers/char/fyd_uvc.c
/tmp/test_json_uvc
/tmp/test_v5_host
gcc -Iinclude -Iinclude/core -Iinclude/drivers -Iinclude/security -Wall \
  -o /tmp/test_json_uvc tests/test_json_uvc_host.c src/core/fyd_json.c \
  src/drivers/char/fyd_uvc.c
/tmp/test_json_uvc
# Modulos V5.4: Office, userland, UVC sem travar, instalador com backup
gcc -Wall -Wextra -o /tmp/test_office_host tests/test_office_host.c \
  src/user/apps/office/fyd_office.c && /tmp/test_office_host
sh src/user/elf_exemplo/build.sh >/dev/null
gcc -O1 -Wall -Wextra -DFYD_USERLAND_HOST -Iinclude \
  tests/test_userland_host.c src/core/userland/fyd_userland.c \
  -o /tmp/test_userland_host && /tmp/test_userland_host src/user/elf_exemplo/hello.elf
gcc -DFYD_UVC_HOST -Iinclude -Wall -Wextra -o /tmp/test_uvc_host \
  tests/test_uvc_host.c src/drivers/char/fyd_uvc.c && /tmp/test_uvc_host
gcc -O2 -Wall -Wextra -DFYD_INSTALADOR_HOST_TEST -Iinclude \
  tests/test_instalador_host.c src/core/fyd_instalador.c \
  -o /tmp/test_instalador_host && /tmp/test_instalador_host
python3 scripts/instalador_fydelis.py --simular --imagem /tmp/fyd-disco-teste.img --tamanho-mib 256
if grep -RInE 'fydelis123|fydelis2026' src include; then echo 'senha padrao encontrada'; exit 1; fi
echo 'TESTES V5 OK'
