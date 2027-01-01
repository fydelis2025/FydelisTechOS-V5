#!/usr/bin/env python3
import os
import sys

def main():
    if len(sys.argv) < 3:
        print("Uso: menu2c.py <entrada.fydmenu> <saida.h>", file=sys.stderr)
        sys.exit(1)

    entrada = sys.argv[1]
    saida = sys.argv[2]

    with open(entrada, "r", encoding="utf-8", errors="replace") as f:
        conteudo = f.read()

    # Escapa caracteres especiais para literal C seguro
    escapado = []
    for ch in conteudo:
        if ch == "\\":
            escapado.append("\\\\")
        elif ch == '"':
            escapado.append('\\"')
        elif ch == "\r":
            continue
        elif ch == "\n":
            escapado.append('\\n"\n    "')
        else:
            escapado.append(ch)

    corpo_c = '    "' + "".join(escapado) + '"'

    out_dir = os.path.dirname(saida)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)

    header = f"""#ifndef FYDELIS_MENU_PRINCIPAL_DATA_H
#define FYDELIS_MENU_PRINCIPAL_DATA_H

static const char g_menu_principal_fydmenu[] =
{corpo_c};

#endif /* FYDELIS_MENU_PRINCIPAL_DATA_H */
"""

    with open(saida, "w", encoding="utf-8") as f:
        f.write(header)

if __name__ == "__main__":
    main()