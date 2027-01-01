/* FydelisTech Office leve: Writer, Calc e Slide em C (fyd_), sem Qt.
 * Estrutura pronta para receber o Office C++/Qt do Adiel (ver OFFICE.md).
 * Salvar/abrir usa o FAT32 real (fs.asm): fs_gravar_arquivo devolve bytes
 * gravados ou -1; so mostramos "Salvo" se o retorno conferir. */
#include "../apps.h"
#include "fyd_office.h"
#include <stddef.h>

/* Ponte com fs.asm (FAT32 real), mesma do FydelNotes. */
extern int     fs_existe(const char *caminho);
extern int64_t fs_ler_arquivo(const char *caminho, void *buf, uint64_t max);
extern int64_t fs_gravar_arquivo(const char *caminho, const void *buf, uint64_t len);

/* ============ utilidades puras ============ */
static int fyd_len(const char *fyd_s) { int fyd_i = 0; while (fyd_s[fyd_i]) fyd_i++; return fyd_i; }
static void fyd_copiar(char *fyd_d, const char *fyd_s, int fyd_tam) {
    int fyd_i = 0;
    if (fyd_tam <= 0) return;
    while (fyd_s[fyd_i] && fyd_i < fyd_tam - 1) { fyd_d[fyd_i] = fyd_s[fyd_i]; fyd_i++; }
    fyd_d[fyd_i] = 0;
}
static int fyd_anexar(char *fyd_d, int fyd_tam, int fyd_pos, const char *fyd_s) {
    int fyd_i = 0;
    while (fyd_s[fyd_i] && fyd_pos < fyd_tam - 1) fyd_d[fyd_pos++] = fyd_s[fyd_i++];
    if (fyd_pos < fyd_tam) fyd_d[fyd_pos] = 0;
    return fyd_pos;
}

/* ============ Writer (logica pura) ============ */
void fyd_writer_limpar(fyd_writer_t *fyd_w) {
    fyd_w->fyd_len = 0; fyd_w->fyd_cursor = 0; fyd_w->fyd_buf[0] = 0;
}
int fyd_writer_inserir(fyd_writer_t *fyd_w, char fyd_c) {
    if (fyd_w->fyd_len >= FYD_WRITER_MAX - 1) return 0;
    for (int fyd_i = fyd_w->fyd_len; fyd_i > fyd_w->fyd_cursor; fyd_i--)
        fyd_w->fyd_buf[fyd_i] = fyd_w->fyd_buf[fyd_i - 1];
    fyd_w->fyd_buf[fyd_w->fyd_cursor++] = fyd_c;
    fyd_w->fyd_len++;
    fyd_w->fyd_buf[fyd_w->fyd_len] = 0;
    return 1;
}
int fyd_writer_apagar(fyd_writer_t *fyd_w) {
    if (fyd_w->fyd_cursor <= 0) return 0;
    for (int fyd_i = fyd_w->fyd_cursor - 1; fyd_i < fyd_w->fyd_len - 1; fyd_i++)
        fyd_w->fyd_buf[fyd_i] = fyd_w->fyd_buf[fyd_i + 1];
    fyd_w->fyd_cursor--; fyd_w->fyd_len--;
    fyd_w->fyd_buf[fyd_w->fyd_len] = 0;
    return 1;
}
void fyd_writer_mover(fyd_writer_t *fyd_w, int fyd_delta) {
    fyd_w->fyd_cursor += fyd_delta;
    if (fyd_w->fyd_cursor < 0) fyd_w->fyd_cursor = 0;
    if (fyd_w->fyd_cursor > fyd_w->fyd_len) fyd_w->fyd_cursor = fyd_w->fyd_len;
}
void fyd_writer_carregar(fyd_writer_t *fyd_w, const char *fyd_txt, int fyd_len) {
    if (fyd_len > FYD_WRITER_MAX - 1) fyd_len = FYD_WRITER_MAX - 1;
    if (fyd_len < 0) fyd_len = 0;
    for (int fyd_i = 0; fyd_i < fyd_len; fyd_i++) {
        char fyd_c = fyd_txt[fyd_i];
        fyd_w->fyd_buf[fyd_i] = (fyd_c == '\r') ? '\n' : fyd_c;
    }
    fyd_w->fyd_len = fyd_len; fyd_w->fyd_buf[fyd_len] = 0;
    fyd_w->fyd_cursor = fyd_len;
}

/* ============ Calc (logica pura) ============ */
void fyd_calc_limpar(fyd_calc_t *fyd_c) {
    for (int fyd_l = 0; fyd_l < FYD_CALC_LINHAS; fyd_l++)
        for (int fyd_k = 0; fyd_k < FYD_CALC_COLS; fyd_k++)
            fyd_c->fyd_cel[fyd_l][fyd_k][0] = 0;
    fyd_c->fyd_lin = 0; fyd_c->fyd_col = 0;
}
int fyd_calc_definir(fyd_calc_t *fyd_c, int fyd_lin, int fyd_col, const char *fyd_txt) {
    if (fyd_lin < 0 || fyd_lin >= FYD_CALC_LINHAS ||
        fyd_col < 0 || fyd_col >= FYD_CALC_COLS) return 0;
    fyd_copiar(fyd_c->fyd_cel[fyd_lin][fyd_col], fyd_txt, FYD_CALC_CELULA_MAX);
    return 1;
}
void fyd_calc_mover(fyd_calc_t *fyd_c, int fyd_dlin, int fyd_dcol) {
    fyd_c->fyd_lin += fyd_dlin; fyd_c->fyd_col += fyd_dcol;
    if (fyd_c->fyd_lin < 0) fyd_c->fyd_lin = 0;
    if (fyd_c->fyd_lin >= FYD_CALC_LINHAS) fyd_c->fyd_lin = FYD_CALC_LINHAS - 1;
    if (fyd_c->fyd_col < 0) fyd_c->fyd_col = 0;
    if (fyd_c->fyd_col >= FYD_CALC_COLS) fyd_c->fyd_col = FYD_CALC_COLS - 1;
}

/* Numero em milesimos: "12", "-3,5", "0.25". Retorna chars consumidos. */
static int fyd_numero(const char *fyd_s, int64_t *fyd_saida) {
    int fyd_i = 0, fyd_neg = 0, fyd_digitos = 0;
    int64_t fyd_v = 0;
    if (fyd_s[fyd_i] == '-' || fyd_s[fyd_i] == '+') { fyd_neg = (fyd_s[fyd_i] == '-'); fyd_i++; }
    while (fyd_s[fyd_i] >= '0' && fyd_s[fyd_i] <= '9') {
        fyd_v = fyd_v * 10 + (fyd_s[fyd_i++] - '0'); fyd_digitos++;
    }
    fyd_v *= 1000;
    if (fyd_s[fyd_i] == '.' || fyd_s[fyd_i] == ',') {
        int fyd_casa = 100; fyd_i++;
        while (fyd_s[fyd_i] >= '0' && fyd_s[fyd_i] <= '9') {
            if (fyd_casa > 0) { fyd_v += (fyd_s[fyd_i] - '0') * fyd_casa; fyd_casa /= 10; }
            fyd_i++; fyd_digitos++;
        }
    }
    if (!fyd_digitos) return 0;
    *fyd_saida = fyd_neg ? -fyd_v : fyd_v;
    return fyd_i;
}

/* Avaliador de formula: =expr; expr = termo {(+|-) termo};
 * termo = fator {(*|/) fator}; fator = numero | A1 | (expr) | -fator.
 * Referencia a celula vazia vale 0; a texto/erro, propaga erro. */
typedef struct { const fyd_calc_t *fyd_c; const char *fyd_s; int fyd_i; int fyd_erro; int fyd_nivel; } fyd_expr_t;
static int64_t fyd_expr_valor(fyd_expr_t *fyd_e);
static int64_t fyd_fator(fyd_expr_t *fyd_e) {
    while (fyd_e->fyd_s[fyd_e->fyd_i] == ' ') fyd_e->fyd_i++;
    char fyd_ch = fyd_e->fyd_s[fyd_e->fyd_i];
    if (fyd_ch == '-') { fyd_e->fyd_i++; return -fyd_fator(fyd_e); }
    if (fyd_ch == '(') {
        fyd_e->fyd_i++;
        int64_t fyd_v = fyd_expr_valor(fyd_e);
        if (fyd_e->fyd_s[fyd_e->fyd_i] == ')') fyd_e->fyd_i++; else fyd_e->fyd_erro = 1;
        return fyd_v;
    }
    if ((fyd_ch >= 'A' && fyd_ch <= 'H') || (fyd_ch >= 'a' && fyd_ch <= 'h')) {
        int fyd_col = (fyd_ch >= 'a') ? fyd_ch - 'a' : fyd_ch - 'A';
        fyd_e->fyd_i++;
        int fyd_lin = 0, fyd_dig = 0;
        while (fyd_e->fyd_s[fyd_e->fyd_i] >= '0' && fyd_e->fyd_s[fyd_e->fyd_i] <= '9') {
            fyd_lin = fyd_lin * 10 + (fyd_e->fyd_s[fyd_e->fyd_i++] - '0'); fyd_dig++;
        }
        fyd_lin--; /* A1 = linha 0 */
        if (!fyd_dig || fyd_lin < 0 || fyd_lin >= FYD_CALC_LINHAS) { fyd_e->fyd_erro = 1; return 0; }
        const char *fyd_cel = fyd_e->fyd_c->fyd_cel[fyd_lin][fyd_col];
        if (!fyd_cel[0]) return 0; /* vazia = 0 */
        int64_t fyd_v = 0;
        /* recursao com nivel: ciclo A1=B1, B1=A1 estoura o nivel -> erro */
        extern int fyd_calc_valor_nivel(const fyd_calc_t *, int, int, int64_t *, int);
        if (!fyd_calc_valor_nivel(fyd_e->fyd_c, fyd_lin, fyd_col, &fyd_v, fyd_e->fyd_nivel + 1)) {
            fyd_e->fyd_erro = 1; return 0;
        }
        return fyd_v;
    }
    int64_t fyd_v = 0;
    int fyd_n = fyd_numero(fyd_e->fyd_s + fyd_e->fyd_i, &fyd_v);
    if (!fyd_n) { fyd_e->fyd_erro = 1; return 0; }
    fyd_e->fyd_i += fyd_n;
    return fyd_v;
}
static int64_t fyd_termo(fyd_expr_t *fyd_e) {
    int64_t fyd_v = fyd_fator(fyd_e);
    for (;;) {
        while (fyd_e->fyd_s[fyd_e->fyd_i] == ' ') fyd_e->fyd_i++;
        char fyd_op = fyd_e->fyd_s[fyd_e->fyd_i];
        if (fyd_op != '*' && fyd_op != '/') return fyd_v;
        fyd_e->fyd_i++;
        int64_t fyd_d = fyd_fator(fyd_e);
        if (fyd_op == '*') fyd_v = (fyd_v * fyd_d) / 1000;
        else {
            if (fyd_d == 0) { fyd_e->fyd_erro = 1; return 0; }
            fyd_v = (fyd_v * 1000) / fyd_d;
        }
    }
}
static int64_t fyd_expr_valor(fyd_expr_t *fyd_e) {
    int64_t fyd_v = fyd_termo(fyd_e);
    for (;;) {
        while (fyd_e->fyd_s[fyd_e->fyd_i] == ' ') fyd_e->fyd_i++;
        char fyd_op = fyd_e->fyd_s[fyd_e->fyd_i];
        if (fyd_op != '+' && fyd_op != '-') return fyd_v;
        fyd_e->fyd_i++;
        int64_t fyd_d = fyd_termo(fyd_e);
        fyd_v = (fyd_op == '+') ? fyd_v + fyd_d : fyd_v - fyd_d;
    }
}
int fyd_calc_valor_nivel(const fyd_calc_t *fyd_c, int fyd_lin, int fyd_col,
                         int64_t *fyd_saida, int fyd_nivel) {
    if (fyd_nivel > 16) return 0; /* ciclo de referencias */
    if (fyd_lin < 0 || fyd_lin >= FYD_CALC_LINHAS ||
        fyd_col < 0 || fyd_col >= FYD_CALC_COLS) return 0;
    const char *fyd_cel = fyd_c->fyd_cel[fyd_lin][fyd_col];
    if (fyd_cel[0] == '=') {
        fyd_expr_t fyd_e = { fyd_c, fyd_cel + 1, 0, 0, fyd_nivel };
        int64_t fyd_v = fyd_expr_valor(&fyd_e);
        while (fyd_e.fyd_s[fyd_e.fyd_i] == ' ') fyd_e.fyd_i++;
        if (fyd_e.fyd_erro || fyd_e.fyd_s[fyd_e.fyd_i] != 0) return 0;
        *fyd_saida = fyd_v;
        return 1;
    }
    int64_t fyd_v = 0;
    int fyd_n = fyd_numero(fyd_cel, &fyd_v);
    if (!fyd_n || fyd_cel[fyd_n] != 0) return 0; /* texto nao e numero */
    *fyd_saida = fyd_v;
    return 1;
}
int fyd_calc_valor(const fyd_calc_t *fyd_c, int fyd_lin, int fyd_col, int64_t *fyd_saida) {
    return fyd_calc_valor_nivel(fyd_c, fyd_lin, fyd_col, fyd_saida, 0);
}
static void fyd_formatar_numero(int64_t fyd_milli, char *fyd_dst, int fyd_tam) {
    int fyd_pos = 0;
    if (fyd_milli < 0) { fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, "-"); fyd_milli = -fyd_milli; }
    int64_t fyd_inteiro = fyd_milli / 1000;
    int fyd_frac = (int)(fyd_milli % 1000);
    char fyd_inv[24]; int fyd_ii = 0;
    if (!fyd_inteiro) fyd_inv[fyd_ii++] = '0';
    while (fyd_inteiro) { fyd_inv[fyd_ii++] = (char)('0' + fyd_inteiro % 10); fyd_inteiro /= 10; }
    while (fyd_ii && fyd_pos < fyd_tam - 1) fyd_dst[fyd_pos++] = fyd_inv[--fyd_ii];
    if (fyd_frac) {
        char fyd_f[5] = { ',', (char)('0' + fyd_frac / 100),
                          (char)('0' + (fyd_frac / 10) % 10), (char)('0' + fyd_frac % 10), 0 };
        int fyd_fim = 4;
        while (fyd_fim > 1 && fyd_f[fyd_fim - 1] == '0') fyd_f[--fyd_fim] = 0;
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, fyd_f);
    }
    if (fyd_pos < fyd_tam) fyd_dst[fyd_pos] = 0;
}
void fyd_calc_exibir(const fyd_calc_t *fyd_c, int fyd_lin, int fyd_col,
                     char *fyd_dst, int fyd_tam) {
    const char *fyd_cel = fyd_c->fyd_cel[fyd_lin][fyd_col];
    if (!fyd_cel[0]) { if (fyd_tam > 0) fyd_dst[0] = 0; return; }
    int64_t fyd_v = 0;
    if (fyd_calc_valor(fyd_c, fyd_lin, fyd_col, &fyd_v)) {
        fyd_formatar_numero(fyd_v, fyd_dst, fyd_tam);
    } else if (fyd_cel[0] == '=') {
        fyd_copiar(fyd_dst, "#ERRO", fyd_tam);
    } else {
        fyd_copiar(fyd_dst, fyd_cel, fyd_tam);
    }
}
int fyd_calc_serializar(const fyd_calc_t *fyd_c, char *fyd_dst, int fyd_tam) {
    int fyd_ultima = -1;
    for (int fyd_l = 0; fyd_l < FYD_CALC_LINHAS; fyd_l++)
        for (int fyd_k = 0; fyd_k < FYD_CALC_COLS; fyd_k++)
            if (fyd_c->fyd_cel[fyd_l][fyd_k][0]) fyd_ultima = fyd_l;
    int fyd_pos = 0;
    for (int fyd_l = 0; fyd_l <= fyd_ultima; fyd_l++) {
        for (int fyd_k = 0; fyd_k < FYD_CALC_COLS; fyd_k++) {
            if (fyd_k) fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, ";");
            fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, fyd_c->fyd_cel[fyd_l][fyd_k]);
        }
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, "\n");
    }
    return (fyd_pos < fyd_tam - 1) ? fyd_pos : -1;
}
int fyd_calc_carregar(fyd_calc_t *fyd_c, const char *fyd_txt, int fyd_len) {
    fyd_calc_limpar(fyd_c);
    int fyd_lin = 0, fyd_col = 0, fyd_i = 0;
    char fyd_campo[FYD_CALC_CELULA_MAX]; int fyd_p = 0;
    while (fyd_i <= fyd_len) {
        char fyd_ch = (fyd_i < fyd_len) ? fyd_txt[fyd_i] : '\n';
        if (fyd_ch == ';' || fyd_ch == '\n' || fyd_ch == '\r') {
            if (fyd_ch != '\r') {
                fyd_campo[fyd_p] = 0;
                if (fyd_lin < FYD_CALC_LINHAS && fyd_col < FYD_CALC_COLS)
                    fyd_calc_definir(fyd_c, fyd_lin, fyd_col, fyd_campo);
                fyd_p = 0;
                if (fyd_ch == ';') fyd_col++;
                else { fyd_lin++; fyd_col = 0; }
            }
        } else if (fyd_p < FYD_CALC_CELULA_MAX - 1) {
            fyd_campo[fyd_p++] = fyd_ch;
        }
        fyd_i++;
        if (fyd_lin >= FYD_CALC_LINHAS) break;
    }
    fyd_c->fyd_lin = 0; fyd_c->fyd_col = 0;
    return 1;
}

/* ============ Slide (logica pura) ============ */
void fyd_slide_limpar(fyd_slide_t *fyd_s) {
    for (int fyd_i = 0; fyd_i < FYD_SLIDE_MAX; fyd_i++) {
        fyd_s->fyd_paginas[fyd_i].fyd_titulo[0] = 0;
        fyd_s->fyd_paginas[fyd_i].fyd_texto[0] = 0;
    }
    fyd_copiar(fyd_s->fyd_paginas[0].fyd_titulo, "Titulo do slide", FYD_SLIDE_TITULO_MAX);
    fyd_copiar(fyd_s->fyd_paginas[0].fyd_texto, "Texto do slide", FYD_SLIDE_TEXTO_MAX);
    fyd_s->fyd_total = 1; fyd_s->fyd_atual = 0;
}
int fyd_slide_novo(fyd_slide_t *fyd_s) {
    if (fyd_s->fyd_total >= FYD_SLIDE_MAX) return 0;
    int fyd_i = fyd_s->fyd_total++;
    fyd_copiar(fyd_s->fyd_paginas[fyd_i].fyd_titulo, "Novo slide", FYD_SLIDE_TITULO_MAX);
    fyd_s->fyd_paginas[fyd_i].fyd_texto[0] = 0;
    fyd_s->fyd_atual = fyd_i;
    return 1;
}
int fyd_slide_avancar(fyd_slide_t *fyd_s) {
    if (fyd_s->fyd_atual >= fyd_s->fyd_total - 1) return 0;
    fyd_s->fyd_atual++; return 1;
}
int fyd_slide_voltar(fyd_slide_t *fyd_s) {
    if (fyd_s->fyd_atual <= 0) return 0;
    fyd_s->fyd_atual--; return 1;
}
int fyd_slide_editar(fyd_slide_t *fyd_s, int fyd_campo, char fyd_c) {
    fyd_slide_pagina_t *fyd_p = &fyd_s->fyd_paginas[fyd_s->fyd_atual];
    char *fyd_dst = fyd_campo ? fyd_p->fyd_texto : fyd_p->fyd_titulo;
    int fyd_tam = fyd_campo ? FYD_SLIDE_TEXTO_MAX : FYD_SLIDE_TITULO_MAX;
    int fyd_n = fyd_len(fyd_dst);
    if (fyd_c == '\b') {
        if (!fyd_n) return 0;
        fyd_dst[fyd_n - 1] = 0; return 1;
    }
    if (fyd_c == '\n' && !fyd_campo) return 0; /* titulo e uma linha */
    if ((fyd_c < 32 && fyd_c != '\n') || fyd_n >= fyd_tam - 1) return 0;
    fyd_dst[fyd_n] = fyd_c; fyd_dst[fyd_n + 1] = 0;
    return 1;
}
int fyd_slide_serializar(const fyd_slide_t *fyd_s, char *fyd_dst, int fyd_tam) {
    int fyd_pos = 0;
    for (int fyd_i = 0; fyd_i < fyd_s->fyd_total; fyd_i++) {
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, "# ");
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, fyd_s->fyd_paginas[fyd_i].fyd_titulo);
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, "\n");
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, fyd_s->fyd_paginas[fyd_i].fyd_texto);
        fyd_pos = fyd_anexar(fyd_dst, fyd_tam, fyd_pos, "\n---\n");
    }
    return (fyd_pos < fyd_tam - 1) ? fyd_pos : -1;
}
int fyd_slide_carregar(fyd_slide_t *fyd_s, const char *fyd_txt, int fyd_len) {
    fyd_slide_limpar(fyd_s);
    fyd_s->fyd_total = 0;
    int fyd_i = 0;
    while (fyd_i < fyd_len && fyd_s->fyd_total < FYD_SLIDE_MAX) {
        /* linha "# titulo" */
        if (!(fyd_txt[fyd_i] == '#' && fyd_i + 1 < fyd_len && fyd_txt[fyd_i + 1] == ' ')) break;
        fyd_i += 2;
        fyd_slide_pagina_t *fyd_p = &fyd_s->fyd_paginas[fyd_s->fyd_total];
        int fyd_n = 0;
        while (fyd_i < fyd_len && fyd_txt[fyd_i] != '\n') {
            if (fyd_txt[fyd_i] != '\r' && fyd_n < FYD_SLIDE_TITULO_MAX - 1)
                fyd_p->fyd_titulo[fyd_n++] = fyd_txt[fyd_i];
            fyd_i++;
        }
        fyd_p->fyd_titulo[fyd_n] = 0;
        if (fyd_i < fyd_len) fyd_i++; /* pula \n */
        /* texto ate linha "---" */
        fyd_n = 0;
        while (fyd_i < fyd_len) {
            if (fyd_txt[fyd_i] == '-' && fyd_i + 2 < fyd_len &&
                fyd_txt[fyd_i + 1] == '-' && fyd_txt[fyd_i + 2] == '-' &&
                (fyd_i == 0 || fyd_txt[fyd_i - 1] == '\n')) {
                while (fyd_i < fyd_len && fyd_txt[fyd_i] != '\n') fyd_i++;
                if (fyd_i < fyd_len) fyd_i++;
                break;
            }
            if (fyd_txt[fyd_i] != '\r' && fyd_n < FYD_SLIDE_TEXTO_MAX - 1)
                fyd_p->fyd_texto[fyd_n++] = fyd_txt[fyd_i];
            fyd_i++;
        }
        while (fyd_n > 0 && fyd_p->fyd_texto[fyd_n - 1] == '\n') fyd_n--;
        fyd_p->fyd_texto[fyd_n] = 0;
        fyd_s->fyd_total++;
    }
    if (!fyd_s->fyd_total) { fyd_slide_limpar(fyd_s); return 0; }
    fyd_s->fyd_atual = 0;
    return 1;
}

/* ============ Estado dos apps + salvar/abrir real ============ */
#define FYD_OFF_BG     0xFF140B29
#define FYD_OFF_TIT    0xFF2A1050
#define FYD_OFF_BORDA  0xFF9D4EDD
#define FYD_OFF_TXT    0xFFF0E6FF
#define FYD_OFF_SUAVE  0xFFCBD5E1
#define FYD_OFF_CIANO  0xFF00F5D4
#define FYD_OFF_VERDE  0xFF00FF9C
#define FYD_OFF_VERM   0xFFFF4D6D
#define FYD_OFF_BTN    0xFF5A189A
#define FYD_OFF_PAPEL  0xFFFFFFFF
#define FYD_OFF_TINTA  0xFF0F172A

static fyd_writer_t fyd_doc;
static fyd_calc_t   fyd_planilha;
static fyd_slide_t  fyd_apresentacao;
static int fyd_office_iniciado = 0;
static char fyd_msg_writer[96] = "", fyd_msg_calc[96] = "", fyd_msg_slide[96] = "";

#define FYD_PATH_WRITER "/fyd/usuario/documentos/documento.txt"
#define FYD_PATH_CALC   "/fyd/usuario/documentos/planilha.csv"
#define FYD_PATH_SLIDE  "/fyd/usuario/documentos/apresentacao.txt"

static void fyd_office_iniciar(void) {
    if (fyd_office_iniciado) return;
    fyd_office_iniciado = 1;
    fyd_writer_limpar(&fyd_doc);
    fyd_calc_limpar(&fyd_planilha);
    fyd_slide_limpar(&fyd_apresentacao);
}
/* Grava e CONFERE o retorno: so e sucesso se bytes gravados == len. */
static int fyd_gravar_conferido(const char *fyd_path, const char *fyd_buf,
                                int fyd_len, char *fyd_msg) {
    int64_t fyd_n = fs_gravar_arquivo(fyd_path, fyd_buf, (uint64_t)fyd_len);
    if (fyd_n != fyd_len) {
        fyd_copiar(fyd_msg, "ERRO ao gravar no disco (nada foi salvo)", 96);
        return 0;
    }
    int fyd_pos = fyd_anexar(fyd_msg, 96, 0, "Salvo: ");
    fyd_pos = fyd_anexar(fyd_msg, 96, fyd_pos, fyd_path);
    (void)fyd_pos;
    return 1;
}
static int fyd_ler_conferido(const char *fyd_path, char *fyd_buf, int fyd_max,
                             char *fyd_msg) {
    if (!fs_existe(fyd_path)) {
        int fyd_pos = fyd_anexar(fyd_msg, 96, 0, "Ainda nao existe: ");
        fyd_anexar(fyd_msg, 96, fyd_pos, fyd_path);
        return -1;
    }
    int64_t fyd_n = fs_ler_arquivo(fyd_path, fyd_buf, (uint64_t)fyd_max);
    if (fyd_n < 0) {
        fyd_copiar(fyd_msg, "ERRO ao ler do disco", 96);
        return -1;
    }
    int fyd_pos = fyd_anexar(fyd_msg, 96, 0, "Aberto: ");
    fyd_anexar(fyd_msg, 96, fyd_pos, fyd_path);
    return (int)fyd_n;
}

int fyd_writer_salvar(void) {
    fyd_office_iniciar();
    return fyd_gravar_conferido(FYD_PATH_WRITER, fyd_doc.fyd_buf,
                                fyd_doc.fyd_len, fyd_msg_writer);
}
int fyd_writer_abrir(void) {
    fyd_office_iniciar();
    static char fyd_tmp[FYD_WRITER_MAX];
    int fyd_n = fyd_ler_conferido(FYD_PATH_WRITER, fyd_tmp, FYD_WRITER_MAX - 1, fyd_msg_writer);
    if (fyd_n < 0) return 0;
    fyd_writer_carregar(&fyd_doc, fyd_tmp, fyd_n);
    return 1;
}
int fyd_calc_salvar(void) {
    fyd_office_iniciar();
    static char fyd_tmp[8192];
    int fyd_n = fyd_calc_serializar(&fyd_planilha, fyd_tmp, (int)sizeof(fyd_tmp));
    if (fyd_n < 0) { fyd_copiar(fyd_msg_calc, "ERRO: planilha grande demais", 96); return 0; }
    return fyd_gravar_conferido(FYD_PATH_CALC, fyd_tmp, fyd_n, fyd_msg_calc);
}
int fyd_calc_abrir(void) {
    fyd_office_iniciar();
    static char fyd_tmp[8192];
    int fyd_n = fyd_ler_conferido(FYD_PATH_CALC, fyd_tmp, (int)sizeof(fyd_tmp) - 1, fyd_msg_calc);
    if (fyd_n < 0) return 0;
    fyd_tmp[fyd_n] = 0;
    return fyd_calc_carregar(&fyd_planilha, fyd_tmp, fyd_n);
}
int fyd_slide_salvar(void) {
    fyd_office_iniciar();
    static char fyd_tmp[8192];
    int fyd_n = fyd_slide_serializar(&fyd_apresentacao, fyd_tmp, (int)sizeof(fyd_tmp));
    if (fyd_n < 0) { fyd_copiar(fyd_msg_slide, "ERRO: apresentacao grande demais", 96); return 0; }
    return fyd_gravar_conferido(FYD_PATH_SLIDE, fyd_tmp, fyd_n, fyd_msg_slide);
}
int fyd_slide_abrir(void) {
    fyd_office_iniciar();
    static char fyd_tmp[8192];
    int fyd_n = fyd_ler_conferido(FYD_PATH_SLIDE, fyd_tmp, (int)sizeof(fyd_tmp) - 1, fyd_msg_slide);
    if (fyd_n < 0) return 0;
    fyd_tmp[fyd_n] = 0;
    if (!fyd_slide_carregar(&fyd_apresentacao, fyd_tmp, fyd_n)) {
        fyd_copiar(fyd_msg_slide, "ERRO: formato nao reconhecido", 96);
        return 0;
    }
    return 1;
}

/* ============ Desenho comum ============ */
static void fyd_moldura(FydelisApp *fyd_a, const char *fyd_titulo) {
    gui_retangulo(fyd_a->x, fyd_a->y, fyd_a->w, fyd_a->h, FYD_OFF_BG);
    gui_borda(fyd_a->x, fyd_a->y, fyd_a->w, fyd_a->h, FYD_OFF_BORDA);
    gui_retangulo(fyd_a->x + 1, fyd_a->y + 1, fyd_a->w - 2, 26, FYD_OFF_TIT);
    gui_texto_titulo(fyd_a->x + 12, fyd_a->y + 6, fyd_titulo, FYD_OFF_CIANO);
    gui_retangulo(fyd_a->x + fyd_a->w - 24, fyd_a->y + 3, 20, 20, 0xFF9D0208);
    gui_texto_titulo(fyd_a->x + fyd_a->w - 19, fyd_a->y + 6, "X", FYD_OFF_TXT);
}
static void fyd_botao(FydelisApp *fyd_a, int fyd_x, int fyd_y, int fyd_w, const char *fyd_s) {
    gui_retangulo(fyd_a->x + fyd_x, fyd_a->y + fyd_y, fyd_w, 24, FYD_OFF_BTN);
    gui_borda(fyd_a->x + fyd_x, fyd_a->y + fyd_y, fyd_w, 24, FYD_OFF_BORDA);
    int fyd_tw = gui_texto_largura(fyd_s);
    if (fyd_tw > fyd_w - 8) fyd_tw = fyd_w - 8;
    gui_texto_limite(fyd_a->x + fyd_x + (fyd_w - fyd_tw) / 2, fyd_a->y + fyd_y + 5,
                     fyd_s, FYD_OFF_TXT, fyd_w - 8);
}
static int fyd_clicou(int fyd_rx, int fyd_ry, int fyd_x, int fyd_y, int fyd_w, int fyd_h) {
    return fyd_rx >= fyd_x && fyd_rx < fyd_x + fyd_w &&
           fyd_ry >= fyd_y && fyd_ry < fyd_y + fyd_h;
}
static void fyd_status(FydelisApp *fyd_a, const char *fyd_msg, const char *fyd_ajuda) {
    gui_retangulo(fyd_a->x + 2, fyd_a->y + fyd_a->h - 40, fyd_a->w - 4, 38, FYD_OFF_TIT);
    gui_texto_limite(fyd_a->x + 12, fyd_a->y + fyd_a->h - 36,
                     fyd_msg[0] ? fyd_msg : fyd_ajuda, FYD_OFF_VERDE, fyd_a->w - 24);
    if (fyd_msg[0])
        gui_texto_limite(fyd_a->x + 12, fyd_a->y + fyd_a->h - 18, fyd_ajuda,
                         FYD_OFF_SUAVE, fyd_a->w - 24);
}

/* ============ Writer (tela) ============ */
extern FydelisApp app_writer, app_calc, app_slide;
#define FYD_W_CW 9
#define FYD_W_LH 20
static void fyd_writer_abrir_app(void) { fyd_office_iniciar(); app_writer.aberta = 1; }
static void fyd_writer_desenhar(void) {
    if (!app_writer.aberta) return;
    fyd_moldura(&app_writer, "Fydelis Writer");
    fyd_botao(&app_writer, 10, 34, 70, "Salvar");
    fyd_botao(&app_writer, 88, 34, 70, "Abrir");
    fyd_botao(&app_writer, 166, 34, 70, "Novo");
    int fyd_ex = app_writer.x + 10, fyd_ey = app_writer.y + 66;
    int fyd_ew = app_writer.w - 20, fyd_eh = app_writer.h - 66 - 48;
    gui_retangulo(fyd_ex, fyd_ey, fyd_ew, fyd_eh, FYD_OFF_PAPEL);
    gui_borda(fyd_ex, fyd_ey, fyd_ew, fyd_eh, FYD_OFF_BORDA);
    int fyd_cols = (fyd_ew - 16) / FYD_W_CW;
    int fyd_linhas = (fyd_eh - 12) / FYD_W_LH;
    if (fyd_cols < 8) fyd_cols = 8;
    /* quebra visual: linha logica longa continua na linha seguinte */
    int fyd_vis = 0, fyd_i = 0, fyd_cursor_vis = -1, fyd_cursor_col = 0;
    while (fyd_vis < fyd_linhas) {
        char fyd_linha[128]; int fyd_n = 0;
        int fyd_inicio = fyd_i;
        while (fyd_i < fyd_doc.fyd_len && fyd_doc.fyd_buf[fyd_i] != '\n' && fyd_n < fyd_cols) {
            char fyd_c = fyd_doc.fyd_buf[fyd_i++];
            fyd_linha[fyd_n++] = (fyd_c == '\t') ? ' ' : fyd_c;
        }
        if (fyd_doc.fyd_cursor >= fyd_inicio && fyd_doc.fyd_cursor <= fyd_i) {
            fyd_cursor_vis = fyd_vis; fyd_cursor_col = fyd_doc.fyd_cursor - fyd_inicio;
        }
        fyd_linha[fyd_n] = 0;
        if (fyd_n) gui_texto_fixo(fyd_ex + 8, fyd_ey + 6 + fyd_vis * FYD_W_LH,
                                  fyd_linha, FYD_OFF_TINTA, FYD_W_CW);
        fyd_vis++;
        if (fyd_i >= fyd_doc.fyd_len) break;
        if (fyd_doc.fyd_buf[fyd_i] == '\n') fyd_i++;
    }
    if (fyd_cursor_vis >= 0)
        gui_texto_fixo(fyd_ex + 8 + fyd_cursor_col * FYD_W_CW,
                       fyd_ey + 6 + fyd_cursor_vis * FYD_W_LH, "_", 0xFF7B2CBF, FYD_W_CW);
    fyd_status(&app_writer, fyd_msg_writer,
               "Digite para escrever. Ctrl+S salva em documentos/documento.txt");
}
static void fyd_writer_clique(int fyd_rx, int fyd_ry) {
    if (fyd_clicou(fyd_rx, fyd_ry, app_writer.w - 24, 3, 20, 20)) { app_writer.aberta = 0; return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 10, 34, 70, 24)) { fyd_writer_salvar(); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 88, 34, 70, 24)) { fyd_writer_abrir(); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 166, 34, 70, 24)) {
        fyd_writer_limpar(&fyd_doc);
        fyd_copiar(fyd_msg_writer, "Documento novo (nao salvo)", 96);
        return;
    }
}
static void fyd_writer_tecla(char fyd_t) {
    if (fyd_t == 3) { fyd_writer_salvar(); return; }       /* Ctrl+S */
    if (fyd_t == 19) { fyd_writer_mover(&fyd_doc, -1); return; }
    if (fyd_t == 20) { fyd_writer_mover(&fyd_doc, 1); return; }
    if (fyd_t == 17 || fyd_t == 18) { /* cima/baixo: pula uma linha logica */
        int fyd_dir = (fyd_t == 17) ? -1 : 1, fyd_n = 0;
        while (fyd_n < 200) {
            int fyd_antes = fyd_doc.fyd_cursor;
            fyd_writer_mover(&fyd_doc, fyd_dir);
            if (fyd_doc.fyd_cursor == fyd_antes) break;
            if (fyd_doc.fyd_buf[fyd_doc.fyd_cursor] == '\n' && fyd_n > 0) break;
            fyd_n++;
        }
        return;
    }
    if (fyd_t == '\n' || fyd_t == '\r') { fyd_writer_inserir(&fyd_doc, '\n'); return; }
    if (fyd_t == '\b') { fyd_writer_apagar(&fyd_doc); return; }
    if (fyd_t == '\t') { for (int fyd_i = 0; fyd_i < 4; fyd_i++) fyd_writer_inserir(&fyd_doc, ' '); return; }
    if (fyd_t >= 32 && fyd_t <= 126) fyd_writer_inserir(&fyd_doc, fyd_t);
}
FydelisApp app_writer = { "Fydelis Writer", CAT_ACESSORIOS, 0, 110, 60, 640, 440,
                          fyd_writer_abrir_app, fyd_writer_desenhar,
                          fyd_writer_clique, fyd_writer_tecla };

/* ============ Calc (tela) ============ */
#define FYD_C_CW 72
#define FYD_C_LH 22
#define FYD_C_X0 46
#define FYD_C_Y0 92
static char fyd_calc_edicao[FYD_CALC_CELULA_MAX] = "";
static int fyd_calc_editando = 0;
static void fyd_calc_abrir_app(void) { fyd_office_iniciar(); app_calc.aberta = 1; }
static void fyd_calc_confirmar(void) {
    if (!fyd_calc_editando) return;
    fyd_calc_definir(&fyd_planilha, fyd_planilha.fyd_lin, fyd_planilha.fyd_col, fyd_calc_edicao);
    fyd_calc_editando = 0;
}
static void fyd_calc_desenhar(void) {
    if (!app_calc.aberta) return;
    fyd_moldura(&app_calc, "Fydelis Calc");
    fyd_botao(&app_calc, 10, 34, 70, "Salvar");
    fyd_botao(&app_calc, 88, 34, 70, "Abrir");
    fyd_botao(&app_calc, 166, 34, 70, "Limpar");
    /* barra de formula: conteudo cru da celula selecionada */
    char fyd_barra[64]; int fyd_pos = 0;
    fyd_barra[fyd_pos++] = (char)('A' + fyd_planilha.fyd_col);
    if (fyd_planilha.fyd_lin + 1 >= 10) fyd_barra[fyd_pos++] = (char)('0' + (fyd_planilha.fyd_lin + 1) / 10);
    fyd_barra[fyd_pos++] = (char)('0' + (fyd_planilha.fyd_lin + 1) % 10);
    fyd_pos = fyd_anexar(fyd_barra, 64, fyd_pos, ": ");
    fyd_anexar(fyd_barra, 64, fyd_pos, fyd_calc_editando ? fyd_calc_edicao
               : fyd_planilha.fyd_cel[fyd_planilha.fyd_lin][fyd_planilha.fyd_col]);
    gui_texto_limite(app_calc.x + 248, app_calc.y + 40, fyd_barra, FYD_OFF_CIANO, app_calc.w - 260);
    for (int fyd_k = 0; fyd_k < FYD_CALC_COLS; fyd_k++) {
        char fyd_letra[2] = { (char)('A' + fyd_k), 0 };
        gui_texto(app_calc.x + FYD_C_X0 + fyd_k * FYD_C_CW + 30, app_calc.y + 70,
                  fyd_letra, FYD_OFF_CIANO);
    }
    for (int fyd_l = 0; fyd_l < FYD_CALC_LINHAS; fyd_l++) {
        char fyd_num[4]; int fyd_p = 0;
        if (fyd_l + 1 >= 10) fyd_num[fyd_p++] = (char)('0' + (fyd_l + 1) / 10);
        fyd_num[fyd_p++] = (char)('0' + (fyd_l + 1) % 10);
        fyd_num[fyd_p] = 0;
        gui_texto(app_calc.x + 18, app_calc.y + FYD_C_Y0 + fyd_l * FYD_C_LH + 4,
                  fyd_num, FYD_OFF_CIANO);
        for (int fyd_k = 0; fyd_k < FYD_CALC_COLS; fyd_k++) {
            int fyd_cx = app_calc.x + FYD_C_X0 + fyd_k * FYD_C_CW;
            int fyd_cy = app_calc.y + FYD_C_Y0 + fyd_l * FYD_C_LH;
            int fyd_sel = (fyd_l == fyd_planilha.fyd_lin && fyd_k == fyd_planilha.fyd_col);
            gui_retangulo(fyd_cx, fyd_cy, FYD_C_CW - 2, FYD_C_LH - 2,
                          fyd_sel ? 0xFF3B1D75 : FYD_OFF_PAPEL);
            gui_borda(fyd_cx, fyd_cy, FYD_C_CW - 2, FYD_C_LH - 2,
                      fyd_sel ? FYD_OFF_CIANO : 0xFF4C2889);
            char fyd_txt[40];
            if (fyd_sel && fyd_calc_editando) fyd_copiar(fyd_txt, fyd_calc_edicao, 40);
            else fyd_calc_exibir(&fyd_planilha, fyd_l, fyd_k, fyd_txt, 40);
            if (fyd_txt[0])
                gui_texto_limite(fyd_cx + 5, fyd_cy + 4, fyd_txt,
                                 fyd_sel ? FYD_OFF_TXT : FYD_OFF_TINTA, FYD_C_CW - 12);
        }
    }
    fyd_status(&app_calc, fyd_msg_calc,
               "Setas navegam, digite valor ou =A1+A2, Enter confirma. Ctrl+S salva");
}
static void fyd_calc_clique(int fyd_rx, int fyd_ry) {
    if (fyd_clicou(fyd_rx, fyd_ry, app_calc.w - 24, 3, 20, 20)) { fyd_calc_confirmar(); app_calc.aberta = 0; return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 10, 34, 70, 24)) { fyd_calc_confirmar(); fyd_calc_salvar(); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 88, 34, 70, 24)) { fyd_calc_editando = 0; fyd_calc_abrir(); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 166, 34, 70, 24)) {
        fyd_calc_editando = 0; fyd_calc_limpar(&fyd_planilha);
        fyd_copiar(fyd_msg_calc, "Planilha limpa (nao salva)", 96);
        return;
    }
    int fyd_k = (fyd_rx - FYD_C_X0) / FYD_C_CW;
    int fyd_l = (fyd_ry - FYD_C_Y0) / FYD_C_LH;
    if (fyd_rx >= FYD_C_X0 && fyd_ry >= FYD_C_Y0 &&
        fyd_k >= 0 && fyd_k < FYD_CALC_COLS && fyd_l >= 0 && fyd_l < FYD_CALC_LINHAS) {
        fyd_calc_confirmar();
        fyd_planilha.fyd_lin = fyd_l; fyd_planilha.fyd_col = fyd_k;
    }
}
static void fyd_calc_tecla(char fyd_t) {
    if (fyd_t == 3) { fyd_calc_confirmar(); fyd_calc_salvar(); return; }
    if (fyd_t >= 17 && fyd_t <= 20) {
        fyd_calc_confirmar();
        if (fyd_t == 17) fyd_calc_mover(&fyd_planilha, -1, 0);
        if (fyd_t == 18) fyd_calc_mover(&fyd_planilha, 1, 0);
        if (fyd_t == 19) fyd_calc_mover(&fyd_planilha, 0, -1);
        if (fyd_t == 20) fyd_calc_mover(&fyd_planilha, 0, 1);
        return;
    }
    if (fyd_t == '\n' || fyd_t == '\r') {
        fyd_calc_confirmar();
        fyd_calc_mover(&fyd_planilha, 1, 0);
        return;
    }
    if (fyd_t == '\b') {
        if (!fyd_calc_editando) {
            fyd_copiar(fyd_calc_edicao,
                       fyd_planilha.fyd_cel[fyd_planilha.fyd_lin][fyd_planilha.fyd_col],
                       FYD_CALC_CELULA_MAX);
            fyd_calc_editando = 1;
        }
        int fyd_n = fyd_len(fyd_calc_edicao);
        if (fyd_n) fyd_calc_edicao[fyd_n - 1] = 0;
        return;
    }
    if (fyd_t >= 32 && fyd_t <= 126) {
        if (!fyd_calc_editando) { fyd_calc_edicao[0] = 0; fyd_calc_editando = 1; }
        int fyd_n = fyd_len(fyd_calc_edicao);
        if (fyd_n < FYD_CALC_CELULA_MAX - 1) {
            fyd_calc_edicao[fyd_n] = fyd_t; fyd_calc_edicao[fyd_n + 1] = 0;
        }
    }
}
FydelisApp app_calc = { "Fydelis Calc", CAT_ACESSORIOS, 0, 90, 50, 640, 500,
                        fyd_calc_abrir_app, fyd_calc_desenhar,
                        fyd_calc_clique, fyd_calc_tecla };

/* ============ Slide (tela) ============ */
static int fyd_slide_campo = -1; /* -1 apresentando, 0 titulo, 1 texto */
static void fyd_slide_abrir_app(void) { fyd_office_iniciar(); app_slide.aberta = 1; }
static void fyd_slide_desenhar(void) {
    if (!app_slide.aberta) return;
    fyd_moldura(&app_slide, "Fydelis Slide");
    fyd_botao(&app_slide, 10, 34, 70, "Salvar");
    fyd_botao(&app_slide, 88, 34, 70, "Abrir");
    fyd_botao(&app_slide, 166, 34, 80, "Novo slide");
    fyd_botao(&app_slide, 254, 34, 60, "< Ant");
    fyd_botao(&app_slide, 322, 34, 60, "Prox >");
    int fyd_sx = app_slide.x + 30, fyd_sy = app_slide.y + 74;
    int fyd_sw = app_slide.w - 60, fyd_sh = app_slide.h - 74 - 56;
    gui_retangulo(fyd_sx, fyd_sy, fyd_sw, fyd_sh, FYD_OFF_PAPEL);
    gui_borda(fyd_sx, fyd_sy, fyd_sw, fyd_sh,
              fyd_slide_campo >= 0 ? FYD_OFF_CIANO : FYD_OFF_BORDA);
    fyd_slide_pagina_t *fyd_p = &fyd_apresentacao.fyd_paginas[fyd_apresentacao.fyd_atual];
    gui_texto_titulo(fyd_sx + 24, fyd_sy + 22, fyd_p->fyd_titulo, FYD_OFF_TINTA);
    if (fyd_slide_campo == 0)
        gui_texto(fyd_sx + 24 + gui_texto_largura(fyd_p->fyd_titulo), fyd_sy + 22, "_", 0xFF7B2CBF);
    /* texto com quebra por linha logica e limite de largura */
    int fyd_ty = fyd_sy + 70, fyd_i = 0;
    while (fyd_i <= fyd_len(fyd_p->fyd_texto) && fyd_ty < fyd_sy + fyd_sh - 24) {
        char fyd_linha[FYD_SLIDE_TEXTO_MAX]; int fyd_n = 0;
        while (fyd_p->fyd_texto[fyd_i] && fyd_p->fyd_texto[fyd_i] != '\n')
            fyd_linha[fyd_n++] = fyd_p->fyd_texto[fyd_i++];
        fyd_linha[fyd_n] = 0;
        gui_texto_limite(fyd_sx + 24, fyd_ty, fyd_linha, FYD_OFF_TINTA, fyd_sw - 48);
        fyd_ty += 22;
        if (!fyd_p->fyd_texto[fyd_i]) break;
        fyd_i++;
    }
    if (fyd_slide_campo == 1)
        gui_texto_limite(fyd_sx + 24, fyd_ty, "_ (editando texto)", 0xFF7B2CBF, fyd_sw - 48);
    char fyd_contador[32]; int fyd_pos = 0;
    fyd_pos = fyd_anexar(fyd_contador, 32, fyd_pos, "Slide ");
    fyd_contador[fyd_pos++] = (char)('0' + (fyd_apresentacao.fyd_atual + 1) / 10);
    fyd_contador[fyd_pos++] = (char)('0' + (fyd_apresentacao.fyd_atual + 1) % 10);
    fyd_pos = fyd_anexar(fyd_contador, 32, fyd_pos, " de ");
    fyd_contador[fyd_pos++] = (char)('0' + fyd_apresentacao.fyd_total / 10);
    fyd_contador[fyd_pos++] = (char)('0' + fyd_apresentacao.fyd_total % 10);
    fyd_contador[fyd_pos] = 0;
    gui_texto(app_slide.x + app_slide.w - 130, app_slide.y + 40, fyd_contador, FYD_OFF_SUAVE);
    fyd_status(&app_slide, fyd_msg_slide,
               "Setas trocam. E edita titulo, T edita texto, Enter titulo->texto, Home sai");
}
static void fyd_slide_clique(int fyd_rx, int fyd_ry) {
    if (fyd_clicou(fyd_rx, fyd_ry, app_slide.w - 24, 3, 20, 20)) { app_slide.aberta = 0; return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 10, 34, 70, 24)) { fyd_slide_salvar(); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 88, 34, 70, 24)) { fyd_slide_abrir(); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 166, 34, 80, 24)) {
        if (!fyd_slide_novo(&fyd_apresentacao))
            fyd_copiar(fyd_msg_slide, "Limite de slides atingido", 96);
        fyd_slide_campo = 0;
        return;
    }
    if (fyd_clicou(fyd_rx, fyd_ry, 254, 34, 60, 24)) { fyd_slide_voltar(&fyd_apresentacao); return; }
    if (fyd_clicou(fyd_rx, fyd_ry, 322, 34, 60, 24)) { fyd_slide_avancar(&fyd_apresentacao); return; }
    /* clique no slide: metade de cima edita titulo, resto edita texto */
    if (fyd_ry >= 74 && fyd_ry < 140) fyd_slide_campo = 0;
    else if (fyd_ry >= 140) fyd_slide_campo = 1;
}
static void fyd_slide_tecla(char fyd_t) {
    if (fyd_t == 3) { fyd_slide_salvar(); return; }
    if (fyd_slide_campo < 0) {
        if (fyd_t == 20 || fyd_t == 18 || fyd_t == ' ') fyd_slide_avancar(&fyd_apresentacao);
        else if (fyd_t == 19 || fyd_t == 17) fyd_slide_voltar(&fyd_apresentacao);
        else if (fyd_t == 'e' || fyd_t == 'E') fyd_slide_campo = 0;
        else if (fyd_t == 't' || fyd_t == 'T') fyd_slide_campo = 1;
        return;
    }
    if (fyd_t == '\n' || fyd_t == '\r') {
        if (fyd_slide_campo == 0) fyd_slide_campo = 1;      /* titulo -> texto */
        else fyd_slide_editar(&fyd_apresentacao, 1, '\n');  /* quebra no texto */
        return;
    }
    if (fyd_t == 1) { fyd_slide_campo = -1; return; } /* Home sai da edicao */
    if (fyd_t == '\b') { fyd_slide_editar(&fyd_apresentacao, fyd_slide_campo, '\b'); return; }
    if (fyd_t >= 32 && fyd_t <= 126)
        fyd_slide_editar(&fyd_apresentacao, fyd_slide_campo, fyd_t);
}
FydelisApp app_slide = { "Fydelis Slide", CAT_ACESSORIOS, 0, 130, 70, 640, 440,
                         fyd_slide_abrir_app, fyd_slide_desenhar,
                         fyd_slide_clique, fyd_slide_tecla };
