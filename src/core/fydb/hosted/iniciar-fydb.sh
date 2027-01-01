#!/usr/bin/env bash
# iniciar-fydb.sh — sobe o fydb_server e abre o FYDB Workbench com um comando.
# Autor: Adiel Santos Fontes · Muse coautor
# Conectando ideias. Dominando sistemas.
#
# Uso:
#   ./iniciar-fydb.sh              porta 48291, banco banco.fydb
#   ./iniciar-fydb.sh 48291        porta escolhida
#   ./iniciar-fydb.sh 48291 meu.fydb
#   ./iniciar-fydb.sh --verificar  testa servidor + GUI e fecha limpo
#   ./iniciar-fydb.sh --ajuda
#
# O servidor continua localhost e sem autenticação nesta fase:
# não exponha a porta na rede.
set -u

fyd_versao="FYDB Workbench 3.0 (Fase 3 Capacidade)"
fyd_porta=48291
fyd_banco="banco.fydb"
fyd_verificar=0
fyd_pid_servidor=""
fyd_reaproveitou=0

# Descobre a pasta do próprio script, funcione de onde funcionar.
fyd_script="$0"
if command -v readlink >/dev/null 2>&1; then
    fyd_resolvido="$(readlink -f "$fyd_script" 2>/dev/null || true)"
    [ -n "$fyd_resolvido" ] && fyd_script="$fyd_resolvido"
fi
fyd_pasta="$(CDPATH= cd -- "$(dirname -- "$fyd_script")" && pwd)"
cd "$fyd_pasta" || { echo "Erro: não consegui entrar na pasta do FYDB: $fyd_pasta"; exit 1; }

fyd_ajuda() {
    cat <<'EOF'
FYDB Workbench 3.0 — iniciar com um comando

  ./iniciar-fydb.sh              sobe o servidor e abre a tela
  ./iniciar-fydb.sh 48291        usa a porta escolhida
  ./iniciar-fydb.sh 48291 meu.fydb
  ./iniciar-fydb.sh --verificar  testa servidor + GUI e fecha limpo
  ./iniciar-fydb.sh --ajuda      mostra esta ajuda

Ao fechar a tela do Workbench, o script para só o servidor que ele
mesmo iniciou. Se o servidor Fase 3 já estiver rodando, ele reaproveita.
EOF
}

for fyd_arg in "$@"; do
    case "$fyd_arg" in
        --ajuda|-h) fyd_ajuda; exit 0 ;;
        --verificar) fyd_verificar=1 ;;
        ''|*[!0-9]*)
            case "$fyd_arg" in
                *.fydb) fyd_banco="$fyd_arg" ;;
                *) echo "Não entendi o argumento: $fyd_arg"; fyd_ajuda; exit 2 ;;
            esac
            ;;
        *) fyd_porta="$fyd_arg" ;;
    esac
done

echo "== $fyd_versao =="
echo "Pasta: $fyd_pasta"
echo "Banco: $fyd_banco · Porta: $fyd_porta (localhost, sem autenticação)"

# --- Dependências básicas -------------------------------------------------
fyd_faltando=""
command -v python3 >/dev/null 2>&1 || fyd_faltando="$fyd_faltando python3"
if command -v python3 >/dev/null 2>&1; then
    python3 -c "import tkinter" >/dev/null 2>&1 || fyd_faltando="$fyd_faltando python3-tk"
fi
if [ -n "$fyd_faltando" ]; then
    echo
    echo "Falta instalar:$fyd_faltando"
    echo "No Debian/Ubuntu, rode você mesmo:"
    echo "  sudo apt update && sudo apt install -y$fyd_faltando"
    echo "O script não executa sudo sozinho."
    exit 1
fi

# --- Compila se o servidor não existe ou está desatualizado ---------------
fyd_precisa_compilar=0
if [ ! -x ./fydb_server ]; then
    fyd_precisa_compilar=1
else
    for fyd_fonte in Makefile src/fydb.asm src/fydb_server.c src/fs_posix.c \
                     src/fydperm.c src/fyd_journal.c src/fyd_capacidade.c src/fyd_senha.c; do
        if [ "$fyd_fonte" -nt ./fydb_server ]; then
            fyd_precisa_compilar=1
            break
        fi
    done
fi

if [ "$fyd_precisa_compilar" -eq 1 ]; then
    fyd_faltando=""
    command -v make >/dev/null 2>&1 || fyd_faltando="$fyd_faltando make"
    command -v gcc  >/dev/null 2>&1 || fyd_faltando="$fyd_faltando gcc"
    command -v nasm >/dev/null 2>&1 || fyd_faltando="$fyd_faltando nasm"
    if [ -n "$fyd_faltando" ]; then
        echo
        echo "Para compilar o fydb_server falta:$fyd_faltando"
        echo "No Debian/Ubuntu, rode você mesmo:"
        echo "  sudo apt update && sudo apt install -y build-essential nasm python3-tk"
        echo "O script não executa sudo sozinho."
        exit 1
    fi
    echo "Compilando o fydb_server (make)..."
    if ! make fydb_server; then
        echo "Erro: a compilação falhou. Veja a mensagem acima e me mande foto."
        exit 1
    fi
fi

# --- Pergunta PING ao servidor da porta ------------------------------------
# Imprime a resposta, ou nada se ninguém responder.
fyd_ping() {
    FYD_PORTA="$fyd_porta" python3 - <<'PYEOF' 2>/dev/null
import os, socket
try:
    fyd_s = socket.create_connection(("127.0.0.1", int(os.environ["FYD_PORTA"])), timeout=2)
    fyd_s.sendall(b"PING\n")
    fyd_dados = fyd_s.recv(4096)
    fyd_s.close()
    print(fyd_dados.decode("utf-8", "replace").strip())
except OSError:
    pass
PYEOF
}

fyd_parar_meu_servidor() {
    if [ -n "$fyd_pid_servidor" ] && kill -0 "$fyd_pid_servidor" 2>/dev/null; then
        echo "Parando o fydb_server que este script iniciou (pid $fyd_pid_servidor)..."
        kill "$fyd_pid_servidor" 2>/dev/null
        wait "$fyd_pid_servidor" 2>/dev/null
    fi
    fyd_pid_servidor=""
}
trap fyd_parar_meu_servidor EXIT INT TERM

fyd_resposta="$(fyd_ping)"
case "$fyd_resposta" in
    *"fase=3"*)
        echo "Servidor Fase 3 já rodando na porta $fyd_porta — reaproveitando."
        fyd_reaproveitou=1
        ;;
    *PONG*)
        echo
        echo "A porta $fyd_porta está ocupada por um fydb_server ANTIGO (Fase 1 ou 2)."
        echo "Ele responde ao teste, mas não tem a capacidade nem o login da Fase 3."
        fyd_pid_antigo=""
        if command -v ss >/dev/null 2>&1; then
            fyd_pid_antigo="$(ss -ltnp 2>/dev/null | grep ":$fyd_porta " \
                | grep -o 'pid=[0-9]*' | head -1 | cut -d= -f2)"
        fi
        if [ -t 0 ] && [ -n "$fyd_pid_antigo" ]; then
            printf "Parar o servidor antigo (pid %s) e subir o novo? [s/N] " "$fyd_pid_antigo"
            read -r fyd_confirma
            case "$fyd_confirma" in
                s|S|sim|SIM)
                    kill "$fyd_pid_antigo" 2>/dev/null
                    sleep 1
                    ;;
                *)
                    echo "Sem problema: nada foi parado. Feche o servidor antigo e rode de novo."
                    exit 1
                    ;;
            esac
        else
            echo "Pare o servidor antigo você mesmo (Ctrl+C no terminal dele)"
            [ -n "$fyd_pid_antigo" ] && echo "ou: kill $fyd_pid_antigo"
            echo "e rode ./iniciar-fydb.sh de novo. Seu banco não é apagado."
            exit 1
        fi
        ;;
    "")
        # Sem resposta ao PING: confere se algo está escutando mesmo assim.
        if command -v ss >/dev/null 2>&1 && ss -ltn 2>/dev/null | grep -q ":$fyd_porta "; then
            echo
            echo "A porta $fyd_porta está ocupada por um programa que não responde como FYDB."
            echo "O script não para programa desconhecido. Escolha outra porta, ex.:"
            echo "  ./iniciar-fydb.sh 48292"
            exit 1
        fi
        : # porta livre, sobe o servidor abaixo
        ;;
    *)
        echo
        echo "A porta $fyd_porta está ocupada por outro programa (resposta: $fyd_resposta)."
        echo "O script não para programa desconhecido. Escolha outra porta, ex.:"
        echo "  ./iniciar-fydb.sh 48292"
        exit 1
        ;;
esac

# --- Sobe o servidor --------------------------------------------------------
if [ "$fyd_reaproveitou" -eq 0 ]; then
    echo "Subindo ./fydb_server $fyd_banco $fyd_porta (log: fydb_server.log)..."
    ./fydb_server "$fyd_banco" "$fyd_porta" >>fydb_server.log 2>&1 &
    fyd_pid_servidor=$!

    fyd_tentativas=0
    while [ "$fyd_tentativas" -lt 50 ]; do
        case "$(fyd_ping)" in
            *"fase=3"*) break ;;
        esac
        if ! kill -0 "$fyd_pid_servidor" 2>/dev/null; then
            echo "Erro: o fydb_server caiu ao subir. Últimas linhas do log:"
            tail -5 fydb_server.log 2>/dev/null
            exit 1
        fi
        fyd_tentativas=$((fyd_tentativas + 1))
        sleep 0.2
    done
    case "$(fyd_ping)" in
        *"fase=3"*) echo "Servidor respondendo em 127.0.0.1:$fyd_porta." ;;
        *)
            echo "Erro: o servidor não respondeu a tempo. Veja fydb_server.log."
            exit 1
            ;;
    esac
fi

# --- Abre a tela ------------------------------------------------------------
if [ "$fyd_verificar" -eq 1 ]; then
    echo "Verificação: abrindo a GUI por alguns segundos..."
    python3 gui/fydb_workbench.py 127.0.0.1 "$fyd_porta" >/dev/null 2>&1 &
    fyd_pid_gui=$!
    sleep 3
    if kill -0 "$fyd_pid_gui" 2>/dev/null; then
        echo "GUI abriu e ficou viva. Fechando limpo."
        kill "$fyd_pid_gui" 2>/dev/null
        wait "$fyd_pid_gui" 2>/dev/null
        echo "Verificação OK: servidor + GUI funcionam."
        exit 0
    fi
    echo "Erro: a GUI fechou sozinha. Rode sem --verificar para ver o erro na tela."
    exit 1
fi

echo "Abrindo o Workbench. Na tela: Testar conexão, depois Conectar."
echo "Ao fechar a tela, o servidor iniciado aqui é parado."
python3 gui/fydb_workbench.py 127.0.0.1 "$fyd_porta"
fyd_codigo_gui=$?
echo "Workbench fechado."
exit "$fyd_codigo_gui"
