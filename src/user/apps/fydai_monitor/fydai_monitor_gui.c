/* ============================================================================
 * FYDAI-MONITOR GUI — Implementacao Visual (Arrastar / Min / Max)
 * Arquivo: fydai_monitor_gui.c
 * Padrao: FydelisTech OS x86_64 (-ffreestanding -nostdlib, sem libc)
 * ============================================================================ */

#include "ui/fydai_monitor_gui.h"

static void fyd_fb_set_u32(uint32_t *dst, uint32_t val, size_t count) {
    for (size_t i = 0; i < count; i++) {
        dst[i] = val;
    }
}

static void fyd_desenhar_retangulo(uint32_t *fb, int32_t fb_w, int32_t fb_h,
                                   int32_t x, int32_t y, int32_t w, int32_t h,
                                   uint32_t cor) {
    if (!fb || w <= 0 || h <= 0 || fb_w <= 0 || fb_h <= 0) return;

    int32_t x0 = (x < 0) ? 0 : x;
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t x1 = (x + w > fb_w) ? fb_w : (x + w);
    int32_t y1 = (y + h > fb_h) ? fb_h : (y + h);

    for (int32_t py = y0; py < y1; py++) {
        uint32_t *linha = &fb[(size_t)py * (size_t)fb_w];
        for (int32_t px = x0; px < x1; px++) {
            linha[px] = cor;
        }
    }
}

static void fyd_desenhar_borda(uint32_t *fb, int32_t fb_w, int32_t fb_h,
                               int32_t x, int32_t y, int32_t w, int32_t h,
                               int32_t espessura, uint32_t cor) {
    if (w <= 0 || h <= 0 || espessura <= 0) return;
    fyd_desenhar_retangulo(fb, fb_w, fb_h, x, y, w, espessura, cor);
    fyd_desenhar_retangulo(fb, fb_w, fb_h, x, y + h - espessura, w, espessura, cor);
    fyd_desenhar_retangulo(fb, fb_w, fb_h, x, y, espessura, h, cor);
    fyd_desenhar_retangulo(fb, fb_w, fb_h, x + w - espessura, y, espessura, h, cor);
}

/* Glifos simples 5x7 escalados para cabecalhos e rotulos */
static const uint8_t *fyd_glifo_5x7(char c) {
    static const uint8_t glyph_min[7]   = {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
    static const uint8_t glyph_max[7]   = {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1F};
    static const uint8_t glyph_rest[7]  = {0x1E, 0x12, 0x1E, 0x04, 0x0E, 0x0A, 0x0E};
    static const uint8_t glyph_default[7] = {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};

    if (c == '-') return glyph_min;
    if (c == '+') return glyph_max;
    if (c == 'R') return glyph_rest;
    return glyph_default;
}

static void fyd_desenhar_glifo(uint32_t *fb, int32_t fb_w, int32_t fb_h,
                             int32_t x, int32_t y, char c, uint32_t cor) {
    const uint8_t *g = fyd_glifo_5x7(c);
    for (int32_t row = 0; row < 7; row++) {
        uint8_t bits = g[row];
        for (int32_t col = 0; col < 5; col++) {
            if (bits & (1u << (4 - col))) {
                fyd_desenhar_retangulo(fb, fb_w, fb_h, x + col * 2, y + row * 2, 2, 2, cor);
            }
        }
    }
}

static void fyd_desenhar_texto(uint32_t *fb, int32_t fb_w, int32_t fb_h,
                               int32_t x, int32_t y, const char *txt, uint32_t cor) {
    if (!txt) return;
    int32_t cx = x;
    for (size_t i = 0; txt[i] != '\0'; i++) {
        if (txt[i] == '\n') {
            cx = x;
            y += 18;
            continue;
        }
        fyd_desenhar_glifo(fb, fb_w, fb_h, cx, y, txt[i], cor);
        cx += 12;
    }
}

static void fyd_retangulo_botoes(const FydAI_Janela *jan,
                                 int32_t *max_x, int32_t *max_y,
                                 int32_t *min_x, int32_t *min_y) {
    int32_t y_btn = jan->y + ((FYD_ALTURA_BARRA - FYD_TAM_BOTAO) / 2);
    *max_x = jan->x + jan->largura - FYD_TAM_BOTAO - 6;
    *max_y = y_btn;
    *min_x = (*max_x) - FYD_TAM_BOTAO - 6;
    *min_y = y_btn;
}

void fydai_janela_iniciar(FydAI_Janela *jan, int32_t x, int32_t y,
                          int32_t largura, int32_t altura,
                          int32_t tela_largura, int32_t tela_altura) {
    if (!jan) return;
    fyd_fb_set_u32((uint32_t *)jan, 0, sizeof(FydAI_Janela) / sizeof(uint32_t));

    jan->tela_largura = (tela_largura > 0) ? tela_largura : 1280;
    jan->tela_altura  = (tela_altura > 0)  ? tela_altura  : 720;

    jan->largura = (largura >= 240) ? largura : 520;
    jan->altura  = (altura >= 140)  ? altura  : 320;
    jan->x = x;
    jan->y = y;

    jan->x_restaurar = jan->x;
    jan->y_restaurar = jan->y;
    jan->largura_restaurar = jan->largura;
    jan->altura_restaurar = jan->altura;

    jan->visivel = 1u;
}

void fydai_janela_minimizar(FydAI_Janela *jan) {
    if (!jan) return;
    jan->arrastando = 0u;
    if (!jan->minimizada) {
        if (!jan->maximizada) {
            jan->x_restaurar = jan->x;
            jan->y_restaurar = jan->y;
            jan->largura_restaurar = jan->largura;
            jan->altura_restaurar = jan->altura;
        }
        jan->minimizada = 1u;
        jan->largura = 260;
        jan->altura = FYD_ALTURA_BARRA;
        jan->x = 16;
        jan->y = jan->tela_altura - FYD_ALTURA_BARRA - 12;
    } else {
        jan->minimizada = 0u;
        jan->x = jan->x_restaurar;
        jan->y = jan->y_restaurar;
        jan->largura = jan->largura_restaurar;
        jan->altura = jan->altura_restaurar;
    }
}

void fydai_janela_maximizar(FydAI_Janela *jan) {
    if (!jan) return;
    jan->arrastando = 0u;
    jan->minimizada = 0u;

    if (!jan->maximizada) {
        jan->x_restaurar = jan->x;
        jan->y_restaurar = jan->y;
        jan->largura_restaurar = jan->largura;
        jan->altura_restaurar = jan->altura;

        jan->x = 0;
        jan->y = 0;
        jan->largura = jan->tela_largura;
        jan->altura = jan->tela_altura - 36; /* reserva espaço para barra inferior */
        jan->maximizada = 1u;
    } else {
        jan->x = jan->x_restaurar;
        jan->y = jan->y_restaurar;
        jan->largura = jan->largura_restaurar;
        jan->altura = jan->altura_restaurar;
        jan->maximizada = 0u;
    }
}

int fydai_janela_mouse_down(FydAI_Janela *jan, int32_t mx, int32_t my) {
    if (!jan || !jan->visivel) return 0;

    int32_t max_x, max_y, min_x, min_y;
    fyd_retangulo_botoes(jan, &max_x, &max_y, &min_x, &min_y);

    /* Botao Maximizar / Restaurar */
    if (!jan->minimizada &&
        mx >= max_x && mx < max_x + FYD_TAM_BOTAO &&
        my >= max_y && my < max_y + FYD_TAM_BOTAO) {
        fydai_janela_maximizar(jan);
        return 1;
    }

    /* Botao Minimizar / Restaurar */
    if (mx >= min_x && mx < min_x + FYD_TAM_BOTAO &&
        my >= min_y && my < min_y + FYD_TAM_BOTAO) {
        fydai_janela_minimizar(jan);
        return 1;
    }

    /* Arrastar pela barra de titulo */
    if (mx >= jan->x && mx < jan->x + jan->largura &&
        my >= jan->y && my < jan->y + FYD_ALTURA_BARRA) {
        if (jan->maximizada) {
            /* Ao arrastar janela maximizada, restaura mantendo proporcao horizontal */
            int32_t old_w = jan->largura;
            fydai_janela_maximizar(jan);
            if (old_w > 0) {
                jan->x = mx - (jan->largura / 2);
                jan->y = my - (FYD_ALTURA_BARRA / 2);
            }
        }
        jan->arrastando = 1u;
        jan->drag_offset_x = mx - jan->x;
        jan->drag_offset_y = my - jan->y;
        return 1;
    }

    return 0;
}

void fydai_janela_mouse_move(FydAI_Janela *jan, int32_t mx, int32_t my) {
    if (!jan || !jan->visivel || !jan->arrastando) return;

    int32_t novo_x = mx - jan->drag_offset_x;
    int32_t novo_y = my - jan->drag_offset_y;

    if (novo_x < -(jan->largura - 48)) {
        novo_x = -(jan->largura - 48);
    }
    if (novo_x > jan->tela_largura - 48) {
        novo_x = jan->tela_largura - 48;
    }
    if (novo_y < 0) {
        novo_y = 0;
    }
    if (novo_y > jan->tela_altura - FYD_ALTURA_BARRA) {
        novo_y = jan->tela_altura - FYD_ALTURA_BARRA;
    }

    jan->x = novo_x;
    jan->y = novo_y;
}

void fydai_janela_mouse_up(FydAI_Janela *jan) {
    if (!jan) return;
    jan->arrastando = 0u;
}

void fydai_monitor_renderizar_janela(const FydAI_Monitor *mon,
                                     FydAI_Janela *jan,
                                     uint32_t *fb,
                                     int32_t fb_largura,
                                     int32_t fb_altura) {
    if (!mon || !jan || !jan->visivel || !fb) return;

    uint32_t cor_borda = jan->arrastando ? FYD_COR_ROXO_ACCENT : FYD_COR_BORDA_NEON;

    if (jan->minimizada) {
        fyd_desenhar_retangulo(fb, fb_largura, fb_altura,
                               jan->x, jan->y, jan->largura, FYD_ALTURA_BARRA,
                               FYD_COR_BARRA_TOPO);
        fyd_desenhar_borda(fb, fb_largura, fb_altura,
                           jan->x, jan->y, jan->largura, FYD_ALTURA_BARRA,
                           2, cor_borda);
        fyd_desenhar_texto(fb, fb_largura, fb_altura,
                           jan->x + 10, jan->y + 7, "FYDAI-MONITOR [MIN]",
                           FYD_COR_TEXTO_PRIM);
    } else {
        /* Fundo da janela */
        fyd_desenhar_retangulo(fb, fb_largura, fb_altura,
                               jan->x, jan->y, jan->largura, jan->altura,
                               FYD_COR_FUNDO_JANELA);

        /* Barra de titulo FydelisTech OS */
        fyd_desenhar_retangulo(fb, fb_largura, fb_altura,
                               jan->x, jan->y, jan->largura, FYD_ALTURA_BARRA,
                               FYD_COR_BARRA_TOPO);

        /* Borda externa */
        fyd_desenhar_borda(fb, fb_largura, fb_altura,
                           jan->x, jan->y, jan->largura, jan->altura,
                           2, cor_borda);

        /* Faixa inferior roxa caracteristica do tema */
        fyd_desenhar_retangulo(fb, fb_largura, fb_altura,
                               jan->x + 2, jan->y + FYD_ALTURA_BARRA - 2,
                               jan->largura - 4, 2, FYD_COR_ROXO_ACCENT);

        fyd_desenhar_texto(fb, fb_largura, fb_altura,
                           jan->x + 12, jan->y + 7, "FYDAI-MONITOR // CVE GUARD",
                           FYD_COR_BORDA_NEON);
    }

    int32_t max_x, max_y, min_x, min_y;
    fyd_retangulo_botoes(jan, &max_x, &max_y, &min_x, &min_y);

    /* Botao Minimizar */
    fyd_desenhar_retangulo(fb, fb_largura, fb_altura,
                           min_x, min_y, FYD_TAM_BOTAO, FYD_TAM_BOTAO,
                           FYD_COR_BTN_MIN);
    fyd_desenhar_borda(fb, fb_largura, fb_altura,
                       min_x, min_y, FYD_TAM_BOTAO, FYD_TAM_BOTAO,
                       1, FYD_COR_BORDA_NEON);
    fyd_desenhar_glifo(fb, fb_largura, fb_altura,
                       min_x + 5, min_y + 3, '-', FYD_COR_TEXTO_PRIM);

    /* Botao Maximizar / Restaurar */
    if (!jan->minimizada) {
        fyd_desenhar_retangulo(fb, fb_largura, fb_altura,
                               max_x, max_y, FYD_TAM_BOTAO, FYD_TAM_BOTAO,
                               FYD_COR_BTN_MAX);
        fyd_desenhar_borda(fb, fb_largura, fb_altura,
                           max_x, max_y, FYD_TAM_BOTAO, FYD_TAM_BOTAO,
                           1, FYD_COR_BORDA_NEON);
        fyd_desenhar_glifo(fb, fb_largura, fb_altura,
                           max_x + 5, max_y + 3,
                           jan->maximizada ? 'R' : '+',
                           FYD_COR_TEXTO_PRIM);
    }

    if (jan->minimizada) return;

    /* Corpo: status de falhas */
    uint32_t ativas = (mon->falhas_ocorridas >= mon->falhas_resolvidas)
                      ? (mon->falhas_ocorridas - mon->falhas_resolvidas)
                      : 0u;
    uint32_t cor_status = (ativas > 0u) ? FYD_COR_SEV_CRITICA : FYD_COR_SEV_OK;

    int32_t body_x = jan->x + 16;
    int32_t body_y = jan->y + FYD_ALTURA_BARRA + 16;

    fyd_desenhar_texto(fb, fb_largura, fb_altura,
                       body_x, body_y,
                       (ativas > 0u) ? "ALERTA: FALHAS ATIVAS NO MODELO/CVE" : "STATUS: SISTEMA INTEGRO",
                       cor_status);

    int32_t row_y = body_y + 26;
    uint32_t listadas = 0;
    for (uint32_t i = 0; i < FYDAI_MAX_FALHAS_REGISTROS && listadas < 6; i++) {
        if (mon->registro[i].ativo) {
            const FydAI_Falha *f = &mon->registro[i];
            uint32_t c_item = (f->severidade >= FYDAI_SEV_ALTA)
                              ? FYD_COR_SEV_CRITICA
                              : FYD_COR_TEXTO_PRIM;
            fyd_desenhar_texto(fb, fb_largura, fb_altura,
                               body_x, row_y, f->mensagem, c_item);
            row_y += 20;
            listadas++;
        }
    }

    if (listadas == 0) {
        fyd_desenhar_texto(fb, fb_largura, fb_altura,
                           body_x, row_y, "NENHUMA FALHA REGISTRADA",
                           FYD_COR_TEXTO_MUTED);
    }
}
