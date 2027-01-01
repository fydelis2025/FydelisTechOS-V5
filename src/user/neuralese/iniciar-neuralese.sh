#!/usr/bin/env bash
# Neuralese 3.0 - autoria de Adiel Santos Fontes
set -euo pipefail
fyd_pasta="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$fyd_pasta"
echo "Neuralese 3.0 - linguagem nativa brasileira em vetores para IAs"
if [ ! -x ./nrl ] || [ src/main.c -nt ./nrl ] || [ src/nrl_parser.c -nt ./nrl ] || [ src/nrl_runtime.c -nt ./nrl ] || [ include/neuralese.h -nt ./nrl ]; then
  echo "Compilando o interpretador nrl..."
  make
fi
./nrl --version
if [ "${1:-}" = "--verificar" ]; then
  python3 tests/test_neuralese.py
  exit 0
fi
if [ "${1:-}" = "--exemplos" ]; then
  echo "Exemplos novos:"
  echo "  ./iniciar-neuralese.sh examples/decisao.nrl"
  echo "  ./iniciar-neuralese.sh examples/repeticao.nrl"
  echo "  ./iniciar-neuralese.sh examples/funcao.nrl"
  echo "  ./iniciar-neuralese.sh examples/memoria_local.nrl"
  echo "  ./iniciar-neuralese.sh examples/usar_modulo.nrl"
  echo "  ./iniciar-neuralese.sh examples/conversa_com_comandos.nrl"
  echo "  ./iniciar-neuralese.sh examples/biblioteca_padrao.nrl"
  exit 0
fi
fyd_arquivo="${1:-hello.nrl}"
echo "Rodando $fyd_arquivo com trace local e trace.html..."
./nrl run "$fyd_arquivo" --trace --mock --trace-html=trace.html
echo "Trace visual: trace.html"
echo "Veja os exemplos novos com: ./iniciar-neuralese.sh --exemplos"
