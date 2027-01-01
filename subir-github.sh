#!/usr/bin/env bash
# subir-github.sh - FydelisTechOS (fyd_)
# Prepara uma copia limpa do projeto e sobe para o GitHub com seguranca.
#
# Regras de seguranca (nao mude):
# - O token NUNCA fica dentro deste script, nem na URL, nem no repositorio.
#   Ele e digitado so no prompt oculto local (nao aparece na tela) ou pela
#   autenticacao oficial do GitHub (gh auth login, no navegador).
# - build/, discos, backups, chaves, certificados e material pessoal
#   nao entram na copia.
# - Antes do commit, o script procura segredo nos arquivos e ABORTA
#   se encontrar.
# - Nada e enviado sem voce ver a lista e confirmar duas vezes.
#
# Uso simples:
#   ./subir-github.sh
# Opcoes:
#   --preparar-apenas     so prepara e commita local, nao envia
#   --pasta PASTA         pasta da copia limpa (padrao: ../fydelistechos-github)
#   --repositorio URL     endereco do repositorio (sem token na URL!)
#   --mensagem "texto"    mensagem do commit
#   --ajuda               mostra esta ajuda

set -u

fyd_origem="$(cd "$(dirname "$0")" && pwd)"
fyd_destino="$(dirname "$fyd_origem")/fydelistechos-github"
fyd_repo=""
fyd_mensagem=""
fyd_preparar_apenas=0

while [ $# -gt 0 ]; do
  case "$1" in
    --preparar-apenas) fyd_preparar_apenas=1 ;;
    --pasta) shift; fyd_destino="${1:-}" ;;
    --repositorio) shift; fyd_repo="${1:-}" ;;
    --mensagem) shift; fyd_mensagem="${1:-}" ;;
    --ajuda|-h)
      sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'
      exit 0 ;;
    *) echo "Opcao desconhecida: $1 (use --ajuda)"; exit 2 ;;
  esac
  shift
done

fyd_passo() { echo; echo "=== Passo $1: $2 ==="; }
fyd_erro()  { echo; echo "PAROU: $1"; echo "Nada foi enviado."; exit 1; }

# Pergunta sim/nao. So continua com "s" explicito.
fyd_confirmar() {
  local fyd_resposta=""
  printf '%s [s/N] ' "$1"
  read -r fyd_resposta || fyd_resposta=""
  case "$fyd_resposta" in
    s|S|sim|SIM) return 0 ;;
    *) return 1 ;;
  esac
}

command -v git >/dev/null 2>&1 || fyd_erro "git nao encontrado. Instale com: sudo apt install git"

echo "FydelisTechOS - subir para o GitHub com seguranca"
echo "Pasta do projeto : $fyd_origem"
echo "Copia limpa em   : $fyd_destino"
echo
echo "O que NAO sobe: build/, discos (.img/.iso/.vhd/.vdi/.vmdk), backups,"
echo "chaves privadas, certificados, .env, senhas/tokens e logs."
echo "O token voce pega no GitHub e digita so no prompt oculto daqui."
echo "Nunca cole o token em chat, no script ou na URL."

# ---------------------------------------------------------------- copia limpa
fyd_passo 1 "preparar a copia limpa (sem as pastas proibidas)"

fyd_atualizar=0
if [ -d "$fyd_destino/.git" ]; then
  fyd_atualizar=1
  echo "Ja existe copia com git em $fyd_destino - vou atualizar os arquivos."
elif [ -e "$fyd_destino" ] && [ -n "$(ls -A "$fyd_destino" 2>/dev/null)" ]; then
  fyd_erro "a pasta $fyd_destino ja existe e nao e a copia do script. Renomeie ou use --pasta outra."
fi
mkdir -p "$fyd_destino" || fyd_erro "nao consegui criar $fyd_destino"

# Lista unica de exclusoes: vale para a copia e confere com o .gitignore.
fyd_exclusoes=(
  --exclude='.git/'
  --exclude='build/'
  --exclude='esp/'
  --exclude='__pycache__/'
  --exclude='*.pyc'
  --exclude='*.o' --exclude='*.d' --exclude='*.a' --exclude='*.bin'
  --exclude='*.img' --exclude='*.iso' --exclude='*.qcow2'
  --exclude='*.vhd' --exclude='*.vhdx' --exclude='*.vdi'
  --exclude='*.vmdk' --exclude='*.ova' --exclude='*.ovf'
  --exclude='*.key' --exclude='*.pem' --exclude='*.p12' --exclude='*.pfx'
  --exclude='*.cer' --exclude='*.crt' --exclude='*.der'
  --exclude='.env' --exclude='.env.*'
  --exclude='id_rsa*' --exclude='id_ed25519*' --exclude='id_ecdsa*' --exclude='id_dsa*'
  --exclude='*.bak' --exclude='*.backup' --exclude='*~' --exclude='*.swp'
  --exclude='backup/' --exclude='backups/' --exclude='*-backup/'
  --exclude='*.log'
  --exclude='.DS_Store' --exclude='Thumbs.db'
  --exclude='enviar/'
)

if command -v rsync >/dev/null 2>&1; then
  rsync -a --delete "${fyd_exclusoes[@]}" "$fyd_origem/" "$fyd_destino/" \
    || fyd_erro "a copia falhou (rsync)."
else
  # Sem rsync: tar com as mesmas exclusoes (padroes sem a barra final).
  fyd_tar_excl=()
  for fyd_e in "${fyd_exclusoes[@]}"; do
    fyd_tar_excl+=("--exclude=${fyd_e#--exclude=}")
  done
  (cd "$fyd_origem" && tar cf - "${fyd_tar_excl[@]}" .) | (cd "$fyd_destino" && tar xf -) \
    || fyd_erro "a copia falhou (tar)."
fi
echo "Copia pronta: $(find "$fyd_destino" -type f -not -path '*/.git/*' | wc -l) arquivos."

cd "$fyd_destino" || fyd_erro "nao consegui entrar em $fyd_destino"
if [ "$fyd_atualizar" -eq 0 ]; then
  git init -b main >/dev/null 2>&1 || { git init >/dev/null && git symbolic-ref HEAD refs/heads/main; } \
    || fyd_erro "git init falhou."
fi

# Identidade local do commit (nome/e-mail publicos, nao e segredo).
if [ -z "$(git config user.name || true)" ] || [ -z "$(git config user.email || true)" ]; then
  echo
  echo "O git precisa do seu nome e e-mail para assinar o commit (fica publico)."
  printf 'Seu nome: ';  read -r fyd_nome || fyd_nome=""
  printf 'Seu e-mail: '; read -r fyd_email || fyd_email=""
  [ -n "$fyd_nome" ] && [ -n "$fyd_email" ] || fyd_erro "nome/e-mail vazios."
  git config user.name "$fyd_nome"
  git config user.email "$fyd_email"
fi

# ------------------------------------------------------- verificacao de segredo
fyd_passo 2 "procurar segredo nos arquivos (antes do add/commit)"

# Padroes fortes de segredo. O script mostra so o ARQUIVO, nunca o valor.
fyd_padroes=(
  'BEGIN (RSA |EC |OPENSSH |PGP )?PRIVATE KEY'
  'ghp_[A-Za-z0-9]{20,}'
  'github_pat_[A-Za-z0-9_]{20,}'
  'AKIA[0-9A-Z]{16}'
  'xox[baprs]-[A-Za-z0-9-]{10,}'
  'AIza[0-9A-Za-z_-]{30,}'
  'sk-[A-Za-z0-9]{32,}'
)
fyd_achou=0
for fyd_p in "${fyd_padroes[@]}"; do
  fyd_arquivos="$(grep -rlE "$fyd_p" --exclude-dir=.git . 2>/dev/null || true)"
  if [ -n "$fyd_arquivos" ]; then
    fyd_achou=1
    echo "SEGREDO SUSPEITO nestes arquivos (valor nao mostrado):"
    echo "$fyd_arquivos" | sed 's/^/  /'
  fi
done
# Nomes de arquivo proibidos que tenham escapado da copia.
fyd_proibidos="$(find . -path ./.git -prune -o -type f \( \
  -name '*.key' -o -name '*.pem' -o -name '*.p12' -o -name '*.pfx' \
  -o -name '.env' -o -name '.env.*' -o -name 'id_rsa*' \
  -o -name 'id_ed25519*' \) -print)"
if [ -n "$fyd_proibidos" ]; then
  fyd_achou=1
  echo "ARQUIVO PROIBIDO na copia:"
  echo "$fyd_proibidos" | sed 's/^/  /'
fi
[ "$fyd_achou" -eq 0 ] || fyd_erro "segredo ou arquivo proibido encontrado. Tire do projeto, troque a chave no GitHub/servico e rode de novo."
echo "Nenhum segredo encontrado."

# ------------------------------------------------------------- lista e commit
fyd_passo 3 "mostrar o que vai subir"
git add -A || fyd_erro "git add falhou."
fyd_total="$(git diff --cached --name-only | wc -l)"
if [ "$fyd_total" -eq 0 ]; then
  echo "Nada novo para enviar - a copia ja esta igual ao ultimo commit."
  [ "$fyd_preparar_apenas" -eq 1 ] && exit 0
else
  echo "$fyd_total arquivo(s) neste envio:"
  git diff --cached --name-only | sed 's/^/  /'
  echo
  fyd_confirmar "Confirma o commit local com esses arquivos?" \
    || { git reset -q; fyd_erro "voce nao confirmou o commit."; }
  if [ -z "$fyd_mensagem" ]; then
    fyd_versao="$(head -1 "$fyd_origem/VERSAO.txt" 2>/dev/null || echo 'FydelisTechOS')"
    fyd_mensagem="$fyd_versao"
  fi
  git commit -q -m "$fyd_mensagem" || fyd_erro "git commit falhou."
  echo "Commit local feito: $fyd_mensagem"
fi

if [ "$fyd_preparar_apenas" -eq 1 ]; then
  echo
  echo "Modo --preparar-apenas: copia e commit prontos em $fyd_destino."
  echo "Nada foi enviado para a internet."
  exit 0
fi

# ------------------------------------------------------------------- envio
fyd_passo 4 "enviar para o GitHub"

if [ -z "$fyd_repo" ]; then
  fyd_repo="$(git remote get-url origin 2>/dev/null || true)"
fi
if [ -z "$fyd_repo" ]; then
  echo "Endereco do repositorio, SEM token na URL. Exemplos:"
  echo "  https://github.com/fydelis2025/FydelisTechOS.git"
  echo "  git@github.com:fydelis2025/FydelisTechOS.git   (se usa chave SSH)"
  printf 'Endereco: '; read -r fyd_repo || fyd_repo=""
fi
[ -n "$fyd_repo" ] || fyd_erro "endereco vazio."
case "$fyd_repo" in
  *://*@*) fyd_erro "a URL tem credencial dentro - isso vaza. Use a URL limpa; o token vai no prompt oculto." ;;
esac
if git remote get-url origin >/dev/null 2>&1; then
  git remote set-url origin "$fyd_repo"
else
  git remote add origin "$fyd_repo"
fi
echo "Destino: $fyd_repo (branch main)"

# Autenticacao: 1) gh oficial no navegador; 2) SSH; 3) token no prompt oculto.
fyd_usar_gh=0
case "$fyd_repo" in
  https://*)
    if command -v gh >/dev/null 2>&1 && gh auth status >/dev/null 2>&1; then
      fyd_usar_gh=1
      echo "Autenticacao: GitHub CLI ja logado (navegador). Sem token digitado."
    else
      echo
      echo "Para pegar o token no GitHub (so voce ve):"
      echo "  1. Abra github.com logado, foto do perfil > Settings"
      echo "  2. Developer settings > Personal access tokens > Fine-grained tokens"
      echo "  3. Generate new token: so este repositorio, permissao Contents"
      echo "     = Read and write, validade curta (ex.: 30 dias)"
      echo "  4. Copie e cole AQUI no prompt oculto - nao aparece na tela,"
      echo "     nao fica gravado no script nem no repositorio."
      echo "Alternativa sem token: instale o GitHub CLI e rode: gh auth login"
    fi
    ;;
  git@*|ssh://*)
    echo "Autenticacao: sua chave SSH local (a senha da chave, se tiver,"
    echo "e pedida pelo proprio ssh no prompt oculto)."
    ;;
esac

fyd_confirmar "Confirma ENVIAR agora para o GitHub?" \
  || fyd_erro "voce nao confirmou o envio. O commit local ficou guardado."

if [ "$fyd_usar_gh" -eq 1 ]; then
  gh auth setup-git >/dev/null 2>&1 || true
  git push -u origin main || fyd_erro "o envio falhou. Confira o endereco e a permissao do token/chave."
elif case "$fyd_repo" in https://*) true;; *) false;; esac; then
  # Token so na memoria, prompt oculto, fora da URL e do historico do shell.
  printf 'Usuario do GitHub: '; read -r fyd_usuario || fyd_usuario=""
  [ -n "$fyd_usuario" ] || fyd_erro "usuario vazio."
  printf 'Token (oculto, nao aparece): '
  read -rs fyd_token || fyd_token=""
  echo
  [ -n "$fyd_token" ] || fyd_erro "token vazio."
  # O git pergunta usuario/token pelo askpass temporario; o arquivo some
  # logo depois e o token nunca entra na URL nem na lista de processos.
  fyd_askpass="$(mktemp)"
  chmod 700 "$fyd_askpass"
  cat > "$fyd_askpass" <<'EOF'
#!/bin/sh
case "$1" in
  *Username*) printf '%s' "$FYDELIS_GIT_USUARIO" ;;
  *)          printf '%s' "$FYDELIS_GIT_TOKEN" ;;
esac
EOF
  FYDELIS_GIT_USUARIO="$fyd_usuario" FYDELIS_GIT_TOKEN="$fyd_token" \
    GIT_ASKPASS="$fyd_askpass" GIT_TERMINAL_PROMPT=0 \
    git push -u origin main
  fyd_status=$?
  rm -f "$fyd_askpass"
  unset fyd_token FYDELIS_GIT_TOKEN
  [ "$fyd_status" -eq 0 ] || fyd_erro "o envio falhou. Confira usuario, token e permissao Contents do token."
else
  git push -u origin main || fyd_erro "o envio falhou. Confira a chave SSH cadastrada no GitHub."
fi

echo
echo "Pronto, Adiel: FydelisTechOS enviado para $fyd_repo"
echo "Confira no navegador. ISO e VirtualBox vao como arquivo de"
echo "lancamento (Releases), nao dentro do codigo."
