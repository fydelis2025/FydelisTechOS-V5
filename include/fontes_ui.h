#ifndef FONTES_UI_H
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
#define FONTE_UI_W          14
#define FONTE_UI_H          20
#define FONTE_UI_GLIFOS     191
#define FONTE_UI_BYTES      140
#define FONTE_PADRAO_ALTURA 20
#define FONTE_TITULO_ALTURA FONTE_PADRAO_ALTURA
#define FONTE_TEXTO_ALTURA  FONTE_PADRAO_ALTURA
#define FONTE_MENU_ALTURA   FONTE_PADRAO_ALTURA
#define FONTE_BOTAO_ALTURA  FONTE_PADRAO_ALTURA
#define FONTE_MONITOR_ALTURA FONTE_PADRAO_ALTURA

extern const uint8_t fonte_ui_alpha[FONTE_UI_GLIFOS][FONTE_UI_BYTES];
extern const uint8_t fonte_ui_bold_alpha[FONTE_UI_GLIFOS][FONTE_UI_BYTES];
extern const uint8_t fonte_ui_avancos[FONTE_UI_GLIFOS];

/* indice do glifo: ASCII 32..126, depois Latin-1 160..255; -1 = espaco */
static inline int fonte_ui_indice(int codigo) {
    if (codigo >= 32 && codigo <= 126) return codigo - 32;
    if (codigo >= 160 && codigo <= 255) return 95 + (codigo - 160);
    return -1;
}

#endif /* FONTES_UI_H */
