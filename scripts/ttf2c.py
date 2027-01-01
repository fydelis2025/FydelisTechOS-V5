#!/usr/bin/env python3
"""Gera a FONTE PADRAO do FydelisTechOS: Noto Sans leve e bonita.

Familia unica para toda a interface: Regular no texto/menu/botoes/monitor,
SemiBold nos titulos. Glifos ASCII + Latin-1 (acentos do portugues),
proporcionais, alpha de 4 bits empacotado para caber no kernel.
Saida: include/fontes_ui.h + src/ui/desktop/fontes_ui.c
Autor do sistema: Adiel Santos Fontes (fyd_). Fonte: Noto Sans (OFL).
"""
import os
from PIL import Image, ImageDraw, ImageFont

W, H = 14, 20            # celula do glifo
TAMANHO = 14             # tamanho de desenho (leve, legivel a 1280px)
CODIGOS = list(range(32, 127)) + list(range(160, 256))   # ASCII + Latin-1
REGULAR = "assets/fontes/NotoSans-Regular.ttf"
SEMIBOLD = "assets/fontes/NotoSans-SemiBold.ttf"
OUT_H = "include/fontes_ui.h"
OUT_C = "src/ui/desktop/fontes_ui.c"


def carregar(caminho):
    if os.path.isfile(caminho):
        return ImageFont.truetype(caminho, TAMANHO)
    # reserva: fonte do sistema, para nao quebrar o build
    return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", TAMANHO)


def glifo_alpha(fonte, codigo):
    img = Image.new("L", (W, H), 0)
    ImageDraw.Draw(img).text((0, 0), chr(codigo), fill=255, font=fonte)
    return list(img.getdata())


def empacotar_4bits(pixels):
    saida = []
    for i in range(0, len(pixels), 2):
        alto = pixels[i] >> 4
        baixo = (pixels[i + 1] >> 4) if i + 1 < len(pixels) else 0
        saida.append((alto << 4) | baixo)
    return saida


def main():
    regular = carregar(REGULAR)
    semibold = carregar(SEMIBOLD)
    avancos = []
    for codigo in CODIGOS:
        avanco = max(regular.getlength(chr(codigo)), semibold.getlength(chr(codigo)))
        avancos.append(max(3, min(W, round(avanco))))

    with open(OUT_H, "w") as f:
        f.write(f'''#ifndef FONTES_UI_H
#define FONTES_UI_H

#include <stdint.h>

/* ============================================================================
 * FONTE PADRAO UNICA DO FYDELISTECHOS: "Fydelis UI" = Noto Sans leve
 * (Regular no texto, SemiBold nos titulos; OFL, ver assets/fontes/).
 * Uma so familia e uma so escala para titulo, texto, menu, botoes e
 * monitor. Glifos proporcionais ASCII + Latin-1 (acentos), alpha 4 bits.
 * Quem desenha mede antes com gui_texto_largura() e corta com
 * gui_texto_limite() para nada sair da caixa. Nao criar fonte nova
 * sem registrar aqui. Gerado por scripts/ttf2c.py -- nao editar a mao.
 * ========================================================================== */
#define FONTE_PADRAO_NOME   "Fydelis UI (Noto Sans)"
#define FONTE_UI_W          {W}
#define FONTE_UI_H          {H}
#define FONTE_UI_GLIFOS     {len(CODIGOS)}
#define FONTE_UI_BYTES      {(W * H) // 2}
#define FONTE_PADRAO_ALTURA {H}
#define FONTE_TITULO_ALTURA FONTE_PADRAO_ALTURA
#define FONTE_TEXTO_ALTURA  FONTE_PADRAO_ALTURA
#define FONTE_MENU_ALTURA   FONTE_PADRAO_ALTURA
#define FONTE_BOTAO_ALTURA  FONTE_PADRAO_ALTURA
#define FONTE_MONITOR_ALTURA FONTE_PADRAO_ALTURA

extern const uint8_t fonte_ui_alpha[FONTE_UI_GLIFOS][FONTE_UI_BYTES];
extern const uint8_t fonte_ui_bold_alpha[FONTE_UI_GLIFOS][FONTE_UI_BYTES];
extern const uint8_t fonte_ui_avancos[FONTE_UI_GLIFOS];

/* indice do glifo: ASCII 32..126, depois Latin-1 160..255; -1 = espaco */
static inline int fonte_ui_indice(int codigo) {{
    if (codigo >= 32 && codigo <= 126) return codigo - 32;
    if (codigo >= 160 && codigo <= 255) return 95 + (codigo - 160);
    return -1;
}}

#endif /* FONTES_UI_H */
''')

    os.makedirs(os.path.dirname(OUT_C), exist_ok=True)
    with open(OUT_C, "w") as f:
        f.write("/* Fonte padrao Fydelis UI (Noto Sans leve, OFL) - gerado por scripts/ttf2c.py */\n")
        f.write('#include "fontes_ui.h"\n\n')
        for nome, fonte in (("fonte_ui_alpha", regular), ("fonte_ui_bold_alpha", semibold)):
            f.write(f"const uint8_t {nome}[FONTE_UI_GLIFOS][FONTE_UI_BYTES] = {{\n")
            for codigo in CODIGOS:
                dados = empacotar_4bits(glifo_alpha(fonte, codigo))
                f.write("    { " + ", ".join(str(v) for v in dados) + " },\n")
            f.write("};\n\n")
        f.write("const uint8_t fonte_ui_avancos[FONTE_UI_GLIFOS] = {\n    ")
        f.write(", ".join(str(v) for v in avancos))
        f.write("\n};\n")
    print(f"fonte padrao gerada: {len(CODIGOS)} glifos, celula {W}x{H}")


if __name__ == "__main__":
    main()
