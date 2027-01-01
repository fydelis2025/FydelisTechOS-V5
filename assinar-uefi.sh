#!/usr/bin/env bash
# Assina o loader UEFI do FydelisTechOS com um comando: ./assinar-uefi.sh
# A chave privada fica FORA do projeto (~/.fydelis_keys, permissao 600),
# nunca entra no Git/zip e nunca e mostrada na tela.
set -euo pipefail
cd "$(dirname "$0")"

FYD_KEYS_DIR="${FYD_KEYS_DIR:-$HOME/.fydelis_keys}"
FYD_KEY="$FYD_KEYS_DIR/fydelis_db.key"
FYD_CRT="$FYD_KEYS_DIR/fydelis_db.crt"
FYD_CER="$FYD_KEYS_DIR/fydelis_db.cer"
FYD_UNSIGNED="build/BOOTX64_unsigned.EFI"
FYD_SIGNED="build/BOOTX64.EFI"

for fyd_cmd in openssl sbsign sbverify; do
    if ! command -v "$fyd_cmd" >/dev/null 2>&1; then
        echo "[!] Falta '$fyd_cmd'. Instale com:"
        echo "    sudo apt install openssl sbsigntool"
        echo "    Depois rode de novo: ./assinar-uefi.sh"
        exit 1
    fi
done

mkdir -p "$FYD_KEYS_DIR" build
chmod 700 "$FYD_KEYS_DIR"

fyd_par_combina() {
    [ -f "$FYD_KEY" ] && [ -f "$FYD_CRT" ] || return 1
    local fyd_mod_key fyd_mod_crt
    fyd_mod_key="$(openssl rsa -in "$FYD_KEY" -noout -modulus 2>/dev/null | openssl md5)" || return 1
    fyd_mod_crt="$(openssl x509 -in "$FYD_CRT" -noout -modulus 2>/dev/null | openssl md5)" || return 1
    [ "$fyd_mod_key" = "$fyd_mod_crt" ]
}

if fyd_par_combina; then
    echo "[OK] Par chave/certificado existente e compativel em $FYD_KEYS_DIR"
else
    if [ -f "$FYD_KEY" ] || [ -f "$FYD_CRT" ]; then
        echo "[!] Chave e certificado nao combinam (foi o erro do build)."
        echo "    Gerando par novo; o antigo fica guardado com sufixo .bak"
        for fyd_f in "$FYD_KEY" "$FYD_CRT" "$FYD_CER"; do
            [ -f "$fyd_f" ] && mv "$fyd_f" "$fyd_f.bak-$(date +%Y%m%d%H%M%S)"
        done
    fi
    echo "[*] Gerando par novo de chave/certificado UEFI..."
    openssl req -newkey rsa:2048 -nodes -keyout "$FYD_KEY" \
        -new -x509 -sha256 -days 3650 \
        -subj "/CN=FydelisTechOS Secure Boot/" -out "$FYD_CRT" >/dev/null 2>&1
    openssl x509 -in "$FYD_CRT" -outform DER -out "$FYD_CER"
    chmod 600 "$FYD_KEY"
    echo "[OK] Par novo criado. Guarde backup seguro de $FYD_KEYS_DIR"
    echo "     A chave antiga que vazou no .7z deve ser rotacionada e nao usada."
fi
chmod 600 "$FYD_KEY"
fyd_par_combina || { echo "[ERRO] Par gerado nao confere. Apague $FYD_KEYS_DIR e rode de novo."; exit 1; }

if [ ! -f "$FYD_UNSIGNED" ]; then
    echo "[*] Compilando o loader UEFI..."
    make "$FYD_UNSIGNED"
fi

echo "[*] Assinando $FYD_UNSIGNED -> $FYD_SIGNED"
sbsign --key "$FYD_KEY" --cert "$FYD_CRT" --output "$FYD_SIGNED" "$FYD_UNSIGNED"
sbverify --cert "$FYD_CRT" "$FYD_SIGNED"
echo "[OK] Assinatura UEFI pronta e verificada: $FYD_SIGNED"
echo "     Para o Secure Boot aceitar, cadastre $FYD_CER no firmware (db)."
