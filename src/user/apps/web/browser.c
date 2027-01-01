#include "../../apps/apps.h"
#include "fyd_versao.h"
#include <stdint.h>
#include <stddef.h>

extern void gui_retangulo(int x, int y, int w, int h, uint32_t cor);
extern void gui_borda(int x, int y, int w, int h, uint32_t cor);
extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
extern int  gui_texto_largura(const char *str);
extern uint64_t rede_ler_status_link(void);
extern const char *rede_ler_ip(void);
extern const char *rede_ler_gateway(void);
extern const char *rede_ler_dns(void);
extern const char *fyd_internet_estado(void);
extern const char *http_erro_msg(void);
extern int http_codigo(void);

extern uint32_t fb_largura;
extern uint32_t fb_altura;

/* ==== LIGAR ao seu HTTP client ==== */
extern int  http_get(const char *url);        /* dispara GET assíncrono */
extern int  http_estado(void);                /* 0=IDLE 1=CONECTANDO 2=BAIXANDO 3=OK -1=ERRO */
extern const char *http_corpo(void);          /* ponteiro para o body recebido */
extern int  http_corpo_len(void);
extern void http_reset(void);                 /* limpa estado p/ nova navegação */

/* ==== Dimensões reais do framebuffer ==== */
#define TELA_W ((int)(fb_largura ? fb_largura : 1024))
#define TELA_H ((int)(fb_altura  ? fb_altura  : 768))

/* Cores */
#define BRW_COR_PAINEL      0xFF1E0E3D
#define BRW_COR_TOPO        0xFF120826
#define BRW_COR_VIEW        0xFF120726
#define BRW_COR_INPUT       0xFF160A2E
#define BRW_COR_BTN         0xFF3B1D75
#define BRW_COR_ROXO        0xFF9D4EDD
#define BRW_COR_CIANO       0xFF00F5D4
#define BRW_COR_VERDE       0xFF00FF9C
#define BRW_COR_AMARELO     0xFFFFD166
#define BRW_COR_VERMELHO    0xFFFF4D6D
#define BRW_COR_TEXTO       0xFFF8FAFC
#define BRW_COR_SUAVE       0xFFCBD5E1

/* Estados da janela */
#define BRW_WIN_NORMAL      0
#define BRW_WIN_MAXIMIZADA  1
#define BRW_WIN_MINIMIZADA  2

#define BRW_URL_MAX 256
#define BRW_HIST_MAX 16

typedef struct {
    char url[BRW_URL_MAX];
    int  len;
} brw_hist_item_t;

/* ---------- Estado interno ---------- */
static char brw_url[BRW_URL_MAX] = "fydelis://home";
static int  brw_url_len = 14;
static int  brw_foco_url = 0;
static int  brw_url_selecionada = 0; /* clique seleciona tudo: 1a tecla substitui */
static int  brw_pagina_id = 0;        /* 0=home 1=rede 2=cve 3=externa */

static int  brw_win_estado = BRW_WIN_NORMAL;
static int  brw_salvo_x = 170, brw_salvo_y = 85, brw_salvo_w = 560, brw_salvo_h = 360;

static int  brw_scroll = 0;           /* offset vertical em px da página externa */
static int  brw_scroll_max = 0;
static int  brw_ver_fonte = 0;
static int  brw_form_foco = 0;

/* Histórico */
static brw_hist_item_t brw_hist[BRW_HIST_MAX];
static int brw_hist_pos = -1;         /* índice atual */
static int brw_hist_count = 0;

/* ---------- Utilidades ---------- */
static int brw_str_eq(const char *a, const char *b) {
    int i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static void brw_str_cpy(char *dst, const char *src, int max) {
    int i = 0;
    if (!dst || !src || max <= 0) {
        if (dst && max > 0) {
            dst[0] = '\0';
        }
        return;
    }

    while (i < max - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void brw_set_url(const char *nova) {
    brw_str_cpy(brw_url, nova, BRW_URL_MAX);
    brw_url_len = 0;
    while (brw_url[brw_url_len]) brw_url_len++;
}

/* ---------- Histórico ---------- */
static void brw_hist_push(const char *url) {
    if (brw_hist_pos + 1 < BRW_HIST_MAX) {
        brw_hist_count = brw_hist_pos + 1;
    } else {
        for (int i = 0; i < BRW_HIST_MAX - 1; i++) brw_hist[i] = brw_hist[i + 1];
        brw_hist_count = BRW_HIST_MAX - 1;
    }
    brw_hist_pos = brw_hist_count;
    brw_str_cpy(brw_hist[brw_hist_pos].url, url, BRW_URL_MAX);
    brw_hist[brw_hist_pos].len = brw_url_len;
    brw_hist_count++;
}

static int brw_pode_voltar(void)  { return brw_hist_pos > 0; }
static int brw_pode_avancar(void) { return brw_hist_pos >= 0 && brw_hist_pos < brw_hist_count - 1; }

/* ---------- Geometria e Estados da Janela ---------- */
static void brw_geom(int *x, int *y, int *w, int *h) {
    if (brw_win_estado == BRW_WIN_MAXIMIZADA) {
        *x = 0;
        *y = 34;
        *w = TELA_W;
        *h = TELA_H - 72;
        app_browser.x = *x;
        app_browser.y = *y;
        app_browser.w = *w;
        app_browser.h = *h;
    } else {
        *x = app_browser.x;
        *y = app_browser.y;
        *w = app_browser.w;
        *h = app_browser.h;
    }
}

/* ---------- Navegação ---------- */
static void browser_navegar(void) {
    brw_scroll = 0;
    brw_ver_fonte = 0;
    brw_form_foco = 0;

    if (brw_str_eq(brw_url, "fydelis://home") || brw_str_eq(brw_url, "home")) {
        brw_pagina_id = 0;
    } else if (brw_str_eq(brw_url, "fydelis://rede") || brw_str_eq(brw_url, "rede")) {
        brw_pagina_id = 1;
    } else if (brw_str_eq(brw_url, "fydelis://cve") || brw_str_eq(brw_url, "cve")) {
        brw_pagina_id = 2;
    } else {
        brw_pagina_id = 3;
        http_reset();
        http_get(brw_url);
    }
}

static void browser_ir_para(const char *url) {
    brw_set_url(url);
    brw_foco_url = 0;
    browser_navegar();
    brw_hist_push(url);
}

static void browser_voltar(void) {
    if (!brw_pode_voltar()) return;
    brw_hist_pos--;
    brw_set_url(brw_hist[brw_hist_pos].url);
    brw_foco_url = 0;
    browser_navegar();
}

static void browser_avancar(void) {
    if (!brw_pode_avancar()) return;
    brw_hist_pos++;
    brw_set_url(brw_hist[brw_hist_pos].url);
    brw_foco_url = 0;
    browser_navegar();
}

static void browser_abrir(void) {
    app_browser.aberta = 1;
    if (brw_win_estado == BRW_WIN_MINIMIZADA) {
        app_browser.x = brw_salvo_x;
        app_browser.y = brw_salvo_y;
        app_browser.w = brw_salvo_w;
        app_browser.h = brw_salvo_h;
        brw_win_estado = BRW_WIN_NORMAL;
    }
    if (brw_hist_pos < 0) {
        brw_hist_push("fydelis://home");
        browser_navegar();
    }
}

void browser_alternar_minimizar(void) {
    if (!app_browser.aberta) {
        browser_abrir();
        return;
    }
    if (brw_win_estado == BRW_WIN_MINIMIZADA) {
        app_browser.x = brw_salvo_x;
        app_browser.y = brw_salvo_y;
        app_browser.w = brw_salvo_w;
        app_browser.h = brw_salvo_h;
        brw_win_estado = BRW_WIN_NORMAL;
    } else {
        if (brw_win_estado == BRW_WIN_NORMAL) {
            brw_salvo_x = app_browser.x;
            brw_salvo_y = app_browser.y;
            brw_salvo_w = app_browser.w;
            brw_salvo_h = app_browser.h;
        }
        brw_win_estado = BRW_WIN_MINIMIZADA;
    }
}

int browser_esta_minimizado(void) {
    return (app_browser.aberta && brw_win_estado == BRW_WIN_MINIMIZADA);
}

/* ---------- Botões da barra de título ---------- */
/* Layout na barra (direita p/ esquerda): [X][+][_] */
#define BRW_BTN_FECHAR(_x,_w) ((_x) + (_w) - 24)
#define BRW_BTN_MAX(_x,_w)    ((_x) + (_w) - 46)
#define BRW_BTN_MIN(_x,_w)    ((_x) + (_w) - 68)

/* ---------- Desenho ---------- */
static void brw_btn(int x, int y, int w, int h, uint32_t fundo, uint32_t borda,
                    const char *label, int lx, int ly, uint32_t cor_label) {
    gui_retangulo(x, y, w, h, fundo);
    gui_borda(x, y, w, h, borda);
    if (label) gui_texto(x + lx, y + ly, label, cor_label);
}


/* ---------- Renderizador HTML/CSS basico e seguro ----------
   Sem JavaScript: script/style nao executam. Titulo, textos, links
   clicaveis, botoes/formulario simples, cores principais, imagem
   como caixa com alt (sub-recurso nao e baixado nesta fase) e
   rolagem. Codigo-fonte so no modo Ver fonte. */
#define BRW_MAX_LINKS 32
#define BRW_MAX_CLASSES 16
typedef struct { int x, y, w, h; char url[BRW_URL_MAX]; } BrwLink;
typedef struct { char nome[32]; uint32_t fundo, texto; int tem_fundo, tem_texto; } BrwClasse;
static BrwLink brw_links[BRW_MAX_LINKS];
static int brw_links_n = 0;
static char brw_form_acao[BRW_URL_MAX] = "";
static char brw_form_campo[64] = "q";
static char brw_form_valor[128] = "";
static int brw_input_x, brw_input_y, brw_input_w, brw_input_h;
static uint32_t brw_pagina_fundo = BRW_COR_VIEW;
static uint32_t brw_pagina_texto = BRW_COR_TEXTO;

static int brw_lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int brw_starts_i(const char *s, const char *p) {
    int i = 0; while (p[i]) { if (brw_lower((uint8_t)s[i]) != brw_lower((uint8_t)p[i])) return 0; i++; }
    return 1;
}
static int brw_contains_i(const char *s, int n, const char *p) {
    for (int i = 0; i < n; i++) if (brw_starts_i(s + i, p)) return 1;
    return 0;
}
static uint32_t brw_cor_hex(const char *s) {
    if (!s || s[0] != '#') return 0;
    uint32_t v = 0; int n = 0;
    for (int i = 1; s[i] && n < 6; i++) {
        int c = brw_lower((uint8_t)s[i]); int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else break;
        v = (v << 4) | (uint32_t)d; n++;
    }
    if (n == 3) v = ((v & 0xF00) << 8) | ((v & 0xF00) << 4) | ((v & 0x0F0) << 4) |
                    (v & 0x0F0) | ((v & 0x00F) << 4) | (v & 0x00F);
    else if (n != 6) return 0;
    return 0xFF000000u | v;
}
static uint32_t brw_cor_css(const char *trecho, const char *prop) {
    for (int i = 0; trecho[i]; i++) {
        if (brw_starts_i(trecho + i, prop)) {
            const char *p = trecho + i;
            while (*p && *p != ':' && *p != ';' && *p != '}') p++;
            if (*p != ':') continue;
            p++; while (*p == ' ') p++;
            if (*p == '#') return brw_cor_hex(p);
            if (brw_starts_i(p, "white")) return 0xFFFFFFFFu;
            if (brw_starts_i(p, "black")) return 0xFF000000u;
            if (brw_starts_i(p, "red")) return 0xFFFF0000u;
            if (brw_starts_i(p, "green")) return 0xFF008000u;
            if (brw_starts_i(p, "blue")) return 0xFF0000FFu;
        }
    }
    return 0;
}
static void brw_resolver_url(const char *href, char *saida, int max) {
    if (!href || !href[0] || href[0] == '#') { brw_str_cpy(saida, brw_url, max); return; }
    if (brw_starts_i(href, "http://") || brw_starts_i(href, "https://") ||
        brw_starts_i(href, "fydelis://")) { brw_str_cpy(saida, href, max); return; }
    int n = 0;
    if (href[0] == '/' && href[1] == '/') {
        const char *esq = brw_starts_i(brw_url, "https:") ? "https:" : "http:";
        for (int i = 0; esq[i] && n < max - 1; i++) saida[n++] = esq[i];
        for (int i = 0; href[i] && n < max - 1; i++) saida[n++] = href[i];
        saida[n] = 0; return;
    }
    /* base = esquema://host[/caminho] */
    int fim_host = 0, barras = 0;
    for (int i = 0; brw_url[i]; i++) {
        if (brw_url[i] == '/') { barras++; if (barras == 3) { fim_host = i; break; } }
    }
    if (!fim_host) { while (brw_url[fim_host]) fim_host++; }
    int base = (href[0] == '/') ? fim_host : fim_host;
    if (href[0] != '/') {
        int ultimo = fim_host;
        for (int i = fim_host; brw_url[i]; i++) if (brw_url[i] == '/') ultimo = i;
        base = (ultimo > fim_host) ? ultimo + 1 : fim_host;
        if (base == fim_host && brw_url[fim_host] == '/') base = fim_host + 1;
    }
    for (int i = 0; i < base && n < max - 1; i++) saida[n++] = brw_url[i];
    if (href[0] == '/' && n == 0) { /* sem base */ }
    if (href[0] != '/' && n > 0 && saida[n - 1] != '/') saida[n++] = '/';
    for (int i = 0; href[i] && n < max - 1; i++) saida[n++] = href[i];
    saida[n] = 0;
}
static int brw_attr(const char *tag, const char *nome, char *saida, int max) {
    int nl = 0; while (nome[nl]) nl++;
    for (int i = 0; tag[i]; i++) {
        if ((i == 0 || tag[i-1] == ' ' || tag[i-1] == '\t') &&
            brw_starts_i(tag + i, nome)) {
            const char *p = tag + i + nl;
            while (*p == ' ') p++;
            if (*p != '=') continue;
            p++; while (*p == ' ') p++;
            char aspas = (*p == '"' || *p == 39) ? *p++ : 0;
            int n = 0;
            while (*p && n < max - 1 && (aspas ? *p != aspas : (*p != ' ' && *p != '>')))
                saida[n++] = *p++;
            saida[n] = 0; return 1;
        }
    }
    saida[0] = 0; return 0;
}
static char brw_utf8_base(const uint8_t *s, int *avanco) {
    *avanco = 1;
    if (s[0] < 0x80) return (char)s[0];
    if (s[0] == 0xC3 && s[1]) {
        *avanco = 2; uint8_t c = s[1];
        if ((c >= 0x80 && c <= 0x85) || (c >= 0xA0 && c <= 0xA5)) return (c < 0xA0) ? 'A' : 'a';
        if (c == 0x87 || c == 0xA7) return (c < 0xA0) ? 'C' : 'c';
        if ((c >= 0x88 && c <= 0x8B) || (c >= 0xA8 && c <= 0xAB)) return (c < 0xA0) ? 'E' : 'e';
        if ((c >= 0x8C && c <= 0x8F) || (c >= 0xAC && c <= 0xAF)) return (c < 0xA0) ? 'I' : 'i';
        if (c == 0x91 || c == 0xB1) return (c < 0xA0) ? 'N' : 'n';
        if ((c >= 0x92 && c <= 0x96) || (c >= 0xB2 && c <= 0xB6)) return (c < 0xA0) ? 'O' : 'o';
        if ((c >= 0x99 && c <= 0x9C) || (c >= 0xB9 && c <= 0xBC)) return (c < 0xA0) ? 'U' : 'u';
    }
    if ((s[0] & 0xE0) == 0xC0) *avanco = 2;
    else if ((s[0] & 0xF0) == 0xE0) *avanco = 3;
    else if ((s[0] & 0xF8) == 0xF0) *avanco = 4;
    return '?';
}
typedef struct {
    int view_x, view_y, view_w, area_h, desenhar;
    int cx, cy, altura_linha, titulo;
    uint32_t cor;
    char link[BRW_URL_MAX];
    int em_botao;
} BrwRender;
static void brw_render_nova_linha(BrwRender *r, int extra) {
    r->cx = r->view_x + 14;
    r->cy += r->altura_linha + extra;
    r->altura_linha = r->titulo ? 26 : 20;
}
static void brw_render_palavra(BrwRender *r, const char *palavra) {
    if (!palavra[0]) return;
    int largura = gui_texto_largura(palavra);
    if (largura < 7) largura = 7;
    int limite = r->view_x + r->view_w - 22;
    if (r->cx > r->view_x + 14 && r->cx + largura > limite)
        brw_render_nova_linha(r, 0);
    int y_tela = r->cy - brw_scroll;
    int visivel = r->desenhar && y_tela >= r->view_y - 4 &&
                  y_tela < r->view_y + r->area_h - 18;
    if (visivel) {
        if (r->em_botao) {
            gui_retangulo(r->cx - 4, y_tela - 2, largura + 12, 24, BRW_COR_BTN);
            gui_borda(r->cx - 4, y_tela - 2, largura + 12, 24, BRW_COR_CIANO);
        }
        if (r->titulo) gui_texto_titulo(r->cx, y_tela, palavra, r->cor);
        else gui_texto(r->cx, y_tela, palavra, r->cor);
        if (r->link[0]) {
            gui_retangulo(r->cx, y_tela + 16, largura, 2, BRW_COR_CIANO);
            if (brw_links_n < BRW_MAX_LINKS) {
                BrwLink *l = &brw_links[brw_links_n++];
                l->x = r->cx; l->y = y_tela; l->w = largura; l->h = 20;
                brw_str_cpy(l->url, r->link, BRW_URL_MAX);
            }
        }
        if (r->em_botao && brw_links_n < BRW_MAX_LINKS) {
            BrwLink *l = &brw_links[brw_links_n++];
            l->x = r->cx - 4; l->y = y_tela - 2; l->w = largura + 12; l->h = 24;
            brw_resolver_url(brw_form_acao, l->url, BRW_URL_MAX);
        }
    }
    r->cx += largura + 7;
    if (r->titulo && r->altura_linha < 26) r->altura_linha = 26;
}
static void brw_render_texto(BrwRender *r, const char *s, int n) {
    char palavra[96]; int pn = 0;
    for (int i = 0; i <= n; i++) {
        char ch = 0; int avanco = 1;
        if (i < n) {
            if (s[i] == '&') {
                if (brw_starts_i(s + i, "&amp;")) { ch = '&'; i += 4; }
                else if (brw_starts_i(s + i, "&lt;")) { ch = '<'; i += 3; }
                else if (brw_starts_i(s + i, "&gt;")) { ch = '>'; i += 3; }
                else if (brw_starts_i(s + i, "&quot;")) { ch = '"'; i += 5; }
                else if (brw_starts_i(s + i, "&nbsp;")) { ch = ' '; i += 5; }
                else if (brw_starts_i(s + i, "&#39;")) { ch = 39; i += 4; }
                else ch = '&';
            } else {
                ch = brw_utf8_base((const uint8_t *)s + i, &avanco);
                i += avanco - 1;
            }
        }
        if (i >= n || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            if (pn) { palavra[pn] = 0; brw_render_palavra(r, palavra); pn = 0; }
        } else if (ch >= 32 && ch < 127 && pn < 95) {
            palavra[pn++] = ch;
        }
    }
}
static int brw_tag_nome(const char *tag, char *nome, int max, int *fechando) {
    int i = 0; *fechando = 0;
    if (tag[i] == '/') { *fechando = 1; i++; }
    int n = 0;
    while (tag[i] && ((tag[i] >= 'a' && tag[i] <= 'z') ||
           (tag[i] >= 'A' && tag[i] <= 'Z') || (tag[i] >= '0' && tag[i] <= '9'))) {
        if (n < max - 1) nome[n++] = (char)brw_lower((uint8_t)tag[i]);
        i++;
    }
    nome[n] = 0; return n;
}
static int brw_render_html(const char *corpo, int total,
                           int view_x, int view_y, int view_w, int area_h,
                           int desenhar) {
    BrwClasse classes[BRW_MAX_CLASSES]; int classes_n = 0;
    brw_pagina_fundo = BRW_COR_VIEW; brw_pagina_texto = BRW_COR_TEXTO;
    /* CSS principal: body e .classe com background/color */
    for (int i = 0; i + 6 < total; i++) {
        if (!brw_starts_i(corpo + i, "<style")) continue;
        int ini = i; while (ini < total && corpo[ini] != '>') ini++;
        int fim = ini; while (fim + 7 < total && !brw_starts_i(corpo + fim, "</style")) fim++;
        char css[4096]; int cn = fim - ini - 1; if (cn > 4095) cn = 4095;
        for (int k = 0; k < cn; k++) css[k] = corpo[ini + 1 + k];
        css[cn] = 0;
        for (int k = 0; css[k]; k++) {
            if (brw_starts_i(css + k, "body") || css[k] == '.') {
                int eh_body = brw_starts_i(css + k, "body");
                char nome[32]; int nn = 0;
                if (!eh_body) {
                    int j = k + 1;
                    while (css[j] && nn < 31 && css[j] != ' ' && css[j] != '{' &&
                           css[j] != '.' && css[j] != ',') nome[nn++] = css[j++];
                    nome[nn] = 0;
                }
                int abre = k; while (css[abre] && css[abre] != '{') abre++;
                int fecha = abre; while (css[fecha] && css[fecha] != '}') fecha++;
                if (!css[abre] || !css[fecha]) continue;
                char regra[512]; int rn = fecha - abre - 1; if (rn > 511) rn = 511;
                for (int j = 0; j < rn; j++) regra[j] = css[abre + 1 + j];
                regra[rn] = 0;
                uint32_t fundo = brw_cor_css(regra, "background");
                if (!fundo) fundo = brw_cor_css(regra, "background-color");
                uint32_t texto = brw_cor_css(regra, "color");
                if (eh_body) {
                    if (fundo) brw_pagina_fundo = fundo;
                    if (texto) brw_pagina_texto = texto;
                } else if (nn && classes_n < BRW_MAX_CLASSES) {
                    BrwClasse *c = &classes[classes_n++];
                    brw_str_cpy(c->nome, nome, 32);
                    c->fundo = fundo; c->texto = texto;
                    c->tem_fundo = fundo != 0; c->tem_texto = texto != 0;
                }
                k = fecha;
            }
        }
        break;
    }
    if (desenhar) gui_retangulo(view_x + 2, view_y + 2, view_w - 4, area_h - 4, brw_pagina_fundo);
    BrwRender r; r.view_x = view_x; r.view_y = view_y; r.view_w = view_w;
    r.area_h = area_h; r.desenhar = desenhar;
    r.cx = view_x + 14; r.cy = view_y + 12; r.altura_linha = 20;
    r.titulo = 0; r.cor = brw_pagina_texto; r.link[0] = 0; r.em_botao = 0;
    int pular = 0; /* script/style/head sem title */
    for (int i = 0; i < total; ) {
        if (corpo[i] != '<') {
            int ini = i; while (i < total && corpo[i] != '<') i++;
            if (!pular) brw_render_texto(&r, corpo + ini, i - ini);
            continue;
        }
        int fim = i + 1; while (fim < total && corpo[fim] != '>') fim++;
        char tag[512]; int tn = fim - i - 1; if (tn > 511) tn = 511;
        for (int k = 0; k < tn; k++) tag[k] = corpo[i + 1 + k];
        tag[tn] = 0; i = fim + 1;
        char nome[24]; int fechando = 0;
        if (!brw_tag_nome(tag, nome, 24, &fechando)) continue;
        if (brw_str_eq(nome, "script") || brw_str_eq(nome, "style")) {
            pular = fechando ? 0 : 1; continue;
        }
        if (brw_str_eq(nome, "head")) { pular = fechando ? 0 : 1; continue; }
        if (brw_str_eq(nome, "title")) {
            if (!fechando) { pular = 0; r.titulo = 1; r.cor = BRW_COR_CIANO;
                             brw_render_nova_linha(&r, 2); }
            else { r.titulo = 0; r.cor = brw_pagina_texto; brw_render_nova_linha(&r, 8); pular = 1; }
            continue;
        }
        if (pular) continue;
        if (brw_str_eq(nome, "br")) { brw_render_nova_linha(&r, 0); continue; }
        if (brw_str_eq(nome, "h1") || brw_str_eq(nome, "h2") || brw_str_eq(nome, "h3")) {
            if (!fechando) { brw_render_nova_linha(&r, 6); r.titulo = 1; r.cor = BRW_COR_CIANO; }
            else { r.titulo = 0; r.cor = brw_pagina_texto; brw_render_nova_linha(&r, 8); }
            continue;
        }
        if (brw_str_eq(nome, "a")) {
            if (!fechando) {
                char href[BRW_URL_MAX];
                if (brw_attr(tag, "href", href, BRW_URL_MAX))
                    brw_resolver_url(href, r.link, BRW_URL_MAX);
                r.cor = BRW_COR_CIANO;
            } else { r.link[0] = 0; r.cor = brw_pagina_texto; }
            continue;
        }
        if (brw_str_eq(nome, "form") && !fechando) {
            brw_attr(tag, "action", brw_form_acao, BRW_URL_MAX);
            brw_render_nova_linha(&r, 4); continue;
        }
        if (brw_str_eq(nome, "button")) {
            if (!fechando) { brw_render_nova_linha(&r, 4); r.em_botao = 1; r.cor = BRW_COR_TEXTO; }
            else { r.em_botao = 0; r.cor = brw_pagina_texto; brw_render_nova_linha(&r, 8); }
            continue;
        }
        if (brw_str_eq(nome, "input") && !fechando) {
            char tipo[24], rotulo[96];
            brw_attr(tag, "type", tipo, 24);
            brw_attr(tag, "name", brw_form_campo, 64);
            if (!brw_attr(tag, "placeholder", rotulo, 96))
                brw_attr(tag, "value", rotulo, 96);
            brw_render_nova_linha(&r, 4);
            int y_tela = r.cy - brw_scroll;
            if (desenhar && y_tela >= view_y && y_tela < view_y + area_h - 30) {
                int iw = view_w - 60; if (iw > 420) iw = 420;
                gui_retangulo(r.cx, y_tela, iw, 28, 0xFFFFFFFFu);
                gui_borda(r.cx, y_tela, iw, 28, brw_form_foco ? BRW_COR_CIANO : BRW_COR_ROXO);
                gui_texto_limite(r.cx + 8, y_tela + 5,
                                 brw_form_valor[0] ? brw_form_valor : rotulo,
                                 brw_form_valor[0] ? 0xFF111111u : 0xFF666666u, iw - 16);
                brw_input_x = r.cx; brw_input_y = y_tela;
                brw_input_w = iw; brw_input_h = 28;
            }
            r.cy += 36; r.cx = view_x + 14;
            continue;
        }
        if (brw_str_eq(nome, "img") && !fechando) {
            char alt[96]; if (!brw_attr(tag, "alt", alt, 96)) brw_str_cpy(alt, "imagem", 96);
            brw_render_nova_linha(&r, 4);
            int y_tela = r.cy - brw_scroll;
            if (desenhar && y_tela >= view_y && y_tela < view_y + area_h - 50) {
                gui_retangulo(r.cx, y_tela, 180, 54, BRW_COR_TOPO);
                gui_borda(r.cx, y_tela, 180, 54, BRW_COR_ROXO);
                gui_texto_limite(r.cx + 8, y_tela + 6, "[Imagem]", BRW_COR_CIANO, 164);
                gui_texto_limite(r.cx + 8, y_tela + 26, alt, BRW_COR_SUAVE, 164);
            }
            r.cy += 62; r.cx = view_x + 14;
            continue;
        }
        if (brw_str_eq(nome, "li") && !fechando) {
            brw_render_nova_linha(&r, 0); brw_render_palavra(&r, "-"); continue;
        }
        if (brw_str_eq(nome, "p") || brw_str_eq(nome, "div") ||
            brw_str_eq(nome, "section") || brw_str_eq(nome, "article") ||
            brw_str_eq(nome, "header") || brw_str_eq(nome, "footer") ||
            brw_str_eq(nome, "main") || brw_str_eq(nome, "tr") ||
            brw_str_eq(nome, "ul") || brw_str_eq(nome, "ol")) {
            if (!fechando) {
                char classe[64], estilo[192];
                uint32_t fundo = 0, texto = 0;
                if (brw_attr(tag, "class", classe, 64)) {
                    for (int k = 0; k < classes_n; k++)
                        if (brw_str_eq(classe, classes[k].nome)) {
                            if (classes[k].tem_fundo) fundo = classes[k].fundo;
                            if (classes[k].tem_texto) texto = classes[k].texto;
                        }
                }
                if (brw_attr(tag, "style", estilo, 192)) {
                    uint32_t f2 = brw_cor_css(estilo, "background");
                    uint32_t t2 = brw_cor_css(estilo, "color");
                    if (f2) fundo = f2; if (t2) texto = t2;
                }
                brw_render_nova_linha(&r, 4);
                if (fundo && desenhar) {
                    int y_tela = r.cy - brw_scroll;
                    if (y_tela >= view_y && y_tela < view_y + area_h - 30)
                        gui_retangulo(view_x + 8, y_tela - 4, view_w - 24, 30, fundo);
                }
                if (texto) r.cor = texto;
            } else {
                r.cor = brw_pagina_texto;
                brw_render_nova_linha(&r, 4);
            }
            continue;
        }
    }
    return (r.cy + r.altura_linha) - (view_y + 12);
}

static void browser_desenhar(void) {
    if (!app_browser.aberta) return;
    if (brw_win_estado == BRW_WIN_MINIMIZADA) return;

    int x, y, w, h;
    brw_geom(&x, &y, &w, &h);

    /* Moldura */
    gui_retangulo(x, y, w, h, BRW_COR_PAINEL);
    gui_borda(x, y, w, h, BRW_COR_CIANO);

    /* Barra de título */
    gui_retangulo(x + 2, y + 2, w - 4, 26, BRW_COR_TOPO);
    gui_texto_titulo(x + 12, y + 6, "Fydelis-Web - navegador oficial", BRW_COR_CIANO);

    /* [X] fechar */
    brw_btn(BRW_BTN_FECHAR(x, w), y + 4, 20, 20, BRW_COR_VERMELHO, BRW_COR_VERMELHO, "X", 6, 2, BRW_COR_TEXTO);
    /* [+] maximizar/restaurar */
    if (brw_win_estado == BRW_WIN_MAXIMIZADA)
        brw_btn(BRW_BTN_MAX(x, w), y + 4, 20, 20, BRW_COR_BTN, BRW_COR_AMARELO, "r", 6, 2, BRW_COR_AMARELO);
    else
        brw_btn(BRW_BTN_MAX(x, w), y + 4, 20, 20, BRW_COR_BTN, BRW_COR_VERDE, "+", 6, 2, BRW_COR_VERDE);
    /* [_] minimizar */
    brw_btn(BRW_BTN_MIN(x, w), y + 4, 20, 20, BRW_COR_BTN, BRW_COR_SUAVE, "_", 6, 6, BRW_COR_SUAVE);

    /* Barra de navegação: [<][>] [Home] [URL] [Ir] */
    int nav_y = y + 34;
    brw_btn(x + 10, nav_y, 26, 24, BRW_COR_BTN, brw_pode_voltar() ? BRW_COR_ROXO : 0xFF333333,
            "<", 8, 4, brw_pode_voltar() ? BRW_COR_TEXTO : 0xFF666666);
    brw_btn(x + 38, nav_y, 26, 24, BRW_COR_BTN, brw_pode_avancar() ? BRW_COR_ROXO : 0xFF333333,
            ">", 8, 4, brw_pode_avancar() ? BRW_COR_TEXTO : 0xFF666666);
    brw_btn(x + 68, nav_y, 46, 24, BRW_COR_BTN, BRW_COR_ROXO, "Home", 8, 4, BRW_COR_TEXTO);

    int url_x = x + 118;
    int url_w = w - 174;
    gui_retangulo(url_x, nav_y, url_w, 24, BRW_COR_INPUT);
    gui_borda(url_x, nav_y, url_w, 24, brw_foco_url ? BRW_COR_CIANO : BRW_COR_ROXO);

    /* mostra a porção final da URL se não couber */
    int vis_chars = (url_w - 16) / 7;
    const char *mostra = brw_url;
    int mostra_len = brw_url_len;
    if (brw_url_len > vis_chars) {
        mostra = brw_url + (brw_url_len - vis_chars);
        mostra_len = vis_chars;
    }
    gui_texto(url_x + 8, nav_y + 4, mostra, BRW_COR_TEXTO);
    if (brw_foco_url) gui_texto(url_x + 8 + gui_texto_largura(mostra), nav_y + 4, "_", BRW_COR_CIANO);

    int go_x = x + w - 50;
    brw_btn(go_x, nav_y, 40, 24, BRW_COR_BTN, BRW_COR_CIANO, "Ir", 12, 4, BRW_COR_CIANO);

    /* Favoritos */
    int fav_y = nav_y + 28;
    gui_texto(x + 12, fav_y + 2, "Favoritos:", BRW_COR_SUAVE);
    gui_texto(x + 84, fav_y + 2, "[Inicio]", BRW_COR_CIANO);
    gui_texto(x + 152, fav_y + 2, "[Status Rede]", BRW_COR_VERDE);
    gui_texto(x + 252, fav_y + 2, "[CVE Guard]", BRW_COR_AMARELO);
    gui_texto(x + 342, fav_y + 2, "[fydelistechos.com.br]", BRW_COR_VERDE);
    gui_texto(x + 520, fav_y + 2, brw_ver_fonte ? "[Pagina]" : "[Ver fonte]", BRW_COR_SUAVE);

    /* Viewport */
    int view_x = x + 10;
    int view_y = fav_y + 22;
    int view_w = w - 20;
    int area_h = h - (view_y - y) - 22;

    gui_retangulo(view_x, view_y, view_w, area_h, BRW_COR_VIEW);
    gui_borda(view_x, view_y, view_w, area_h, 0xFF4C2889);

    int tx = view_x + 14;
    int ty = view_y + 12 - brw_scroll;

    if (brw_pagina_id == 0) {
        const char *ip = rede_ler_ip();
        gui_texto_titulo(tx, ty, "Fydelis-Web - navegador oficial do FydelisTechOS " FYD_VERSAO_CURTA, BRW_COR_CIANO); ty += 26;
        gui_texto_limite(tx, ty, "HTTPS/TLS 1.3 ativo: digite o site e aperte ENTER.", BRW_COR_VERDE, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "Privado por padrao: sem historico gravado, sem favoritos na nuvem,", BRW_COR_TEXTO, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "nada do que voce digita aqui sai da maquina sem voce mandar.", BRW_COR_TEXTO, view_w - 28); ty += 26;
        gui_texto_limite(tx, ty, rede_ler_status_link() ? "Rede cabeada: link ativo" : "Rede cabeada: sem link", BRW_COR_VERDE, view_w - 28); ty += 20;
        gui_texto(tx, ty, "IP: ", BRW_COR_SUAVE);
        gui_texto_limite(tx + gui_texto_largura("IP: "), ty,
                         (ip && ip[0]) ? ip : "aguardando DHCP", BRW_COR_VERDE, view_w - 80); ty += 20;
        { const char *gw = rede_ler_gateway(); const char *dns = rede_ler_dns();
          char buf[160]; int n = 0;
          const char *partes[5] = { "Gateway: ", (gw && gw[0]) ? gw : "-",
                                    "   DNS: ", (dns && dns[0]) ? dns : "-", 0 };
          for (int k = 0; partes[k]; k++)
              for (int i = 0; partes[k][i] && n < 159; i++) buf[n++] = partes[k][i];
          buf[n] = 0;
          gui_texto_limite(tx, ty, buf, BRW_COR_TEXTO, view_w - 28); ty += 20; }
        gui_texto_limite(tx, ty, fyd_internet_estado(), BRW_COR_VERDE, view_w - 28); ty += 26;
        gui_texto_limite(tx, ty, "Tor: nao ativo nesta versao - sem circuito provado,", BRW_COR_AMARELO, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "nao prometemos anonimato. A rota Tor entra quando for provada.", BRW_COR_AMARELO, view_w - 28); ty += 26;
        gui_texto_limite(tx, ty, "Digite fydelistechos.com.br e aperte ENTER (HTTPS), ou use os favoritos:", BRW_COR_SUAVE, view_w - 28); ty += 22;
        gui_texto_limite(tx, ty, "> fydelis://home  - esta pagina", BRW_COR_VERDE, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "> fydelis://rede  - diagnostico de rede", BRW_COR_VERDE, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "> fydelis://cve   - assinaturas do CVE Guard", BRW_COR_VERDE, view_w - 28);
        brw_scroll_max = 0;
    } else if (brw_pagina_id == 1) {
        const char *ip = rede_ler_ip();
        gui_texto_titulo(tx, ty, "Diagnostico de rede", BRW_COR_VERDE); ty += 26;
        gui_texto_limite(tx, ty, rede_ler_status_link() ? "Rede cabeada (E1000): link ativo" : "Rede cabeada (E1000): sem link", BRW_COR_TEXTO, view_w - 28); ty += 20;
        gui_texto(tx, ty, "IP: ", BRW_COR_SUAVE);
        gui_texto_limite(tx + gui_texto_largura("IP: "), ty,
                         (ip && ip[0]) ? ip : "aguardando DHCP", BRW_COR_VERDE, view_w - 80); ty += 20;
        { const char *gw = rede_ler_gateway(); const char *dns = rede_ler_dns();
          gui_texto(tx, ty, "Gateway: ", BRW_COR_SUAVE);
          gui_texto_limite(tx + gui_texto_largura("Gateway: "), ty,
                           (gw && gw[0]) ? gw : "-", BRW_COR_VERDE, view_w - 120); ty += 20;
          gui_texto(tx, ty, "DNS: ", BRW_COR_SUAVE);
          gui_texto_limite(tx + gui_texto_largura("DNS: "), ty,
                           (dns && dns[0]) ? dns : "-", BRW_COR_VERDE, view_w - 120); ty += 20; }
        gui_texto_limite(tx, ty, fyd_internet_estado(), BRW_COR_VERDE, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "Wi-Fi: ver estado no icone da bandeja (sem adaptador = honesto)", BRW_COR_TEXTO, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "Pilha: Ethernet / ARP / IPv4 / ICMP / UDP(DNS) / TCP / HTTP / HTTPS", BRW_COR_CIANO, view_w - 28); ty += 20;
        gui_texto_limite(tx, ty, "HTTPS: TLS 1.3 real, certificado validado (erro claro por etapa)", BRW_COR_AMARELO, view_w - 28);
        brw_scroll_max = 0;
    } else if (brw_pagina_id == 2) {
        gui_texto(tx, ty, "FYDELIS CVE GUARD - ESCUDO ATIVO DO KERNEL", BRW_COR_AMARELO); ty += 24;
        gui_texto(tx, ty, "[ATIVO] CVE-2024-3094  - Bloqueio de payload XZ Backdoor", BRW_COR_TEXTO); ty += 20;
        gui_texto(tx, ty, "[ATIVO] CVE-2021-44228 - Filtro JNDI/LDAP Log4Shell", BRW_COR_TEXTO); ty += 20;
        gui_texto(tx, ty, "[ATIVO] FYD-MEM-001    - Deteccao de NOP sled 0x90909090", BRW_COR_TEXTO);
        brw_scroll_max = 0;
    } else {
        int est = http_estado();
        if (est == 0 || est == 1) {
            gui_texto(tx, ty, "CONECTANDO...", BRW_COR_AMARELO); ty += 20;
            gui_texto(tx, ty, brw_url, BRW_COR_CIANO);
        } else if (est == -1) {
            gui_texto(tx, ty, "FALHA DE CONEXAO", BRW_COR_VERMELHO); ty += 20;
            gui_texto_limite(tx, ty, "Fydelis-Web " FYD_VERSAO " - HTTPS/TLS ativo", BRW_COR_CIANO, view_w - 28); ty += 20;
            gui_texto_limite(tx, ty, http_erro_msg(), BRW_COR_AMARELO, view_w - 28); ty += 20;
            gui_texto_limite(tx, ty, fyd_internet_estado(), BRW_COR_SUAVE, view_w - 28);
        } else if (est == 3 || est == 2) {
            const char *corpo = http_corpo();
            int total = http_corpo_len();
            int eh_html = brw_contains_i(corpo, total < 1024 ? total : 1024, "<html") ||
                          brw_contains_i(corpo, total < 1024 ? total : 1024, "<!doctype") ||
                          brw_contains_i(corpo, total < 1024 ? total : 1024, "<body");
            brw_links_n = 0;
            if (eh_html && !brw_ver_fonte) {
                int altura = brw_render_html(corpo, total, view_x, view_y,
                                             view_w, area_h, 0);
                brw_scroll_max = altura > area_h - 24 ? altura - (area_h - 24) : 0;
                if (brw_scroll > brw_scroll_max) brw_scroll = brw_scroll_max;
                brw_links_n = 0;
                brw_render_html(corpo, total, view_x, view_y, view_w, area_h, 1);
            } else {
                int chars_por_linha = (view_w - 28) / 7;
                int max_linhas = (area_h - 24) / 20;
                int linha_atual = 0, col = 0, buf_i = 0;
                char linha_buf[128];
                int linhas_total = 0;
                for (int i = 0; i < total; i++) {
                    if (corpo[i] == '\n' || col >= chars_por_linha) { linhas_total++; col = 0; }
                    else col++;
                }
                if (col > 0) linhas_total++;
                brw_scroll_max = linhas_total * 20 > area_h ? linhas_total * 20 - area_h : 0;
                if (brw_scroll > brw_scroll_max) brw_scroll = brw_scroll_max;
                int primeira_visivel = brw_scroll / 20;
                col = 0; linha_atual = 0; buf_i = 0;
                for (int i = 0; i <= total; i++) {
                    char ch = (i < total) ? corpo[i] : '\n';
                    int quebra = (ch == '\n' || col >= chars_por_linha || i == total);
                    if (quebra) {
                        if (linha_atual >= primeira_visivel &&
                            linha_atual < primeira_visivel + max_linhas) {
                            linha_buf[buf_i] = '\0';
                            gui_texto(tx, view_y + 12 + (linha_atual - primeira_visivel) * 20,
                                      linha_buf, BRW_COR_TEXTO);
                        }
                        linha_atual++; col = 0; buf_i = 0;
                        if (linha_atual >= primeira_visivel + max_linhas) break;
                    } else {
                        if (ch >= 32 && ch < 127 && buf_i < 127) linha_buf[buf_i++] = ch;
                        col++;
                    }
                }
            }
            if (brw_scroll_max > 0) {
                int sb_x = view_x + view_w - 8;
                gui_retangulo(sb_x, view_y + 2, 6, area_h - 4, BRW_COR_TOPO);
                int prop = (area_h - 4) * area_h / (area_h + brw_scroll_max);
                int off  = brw_scroll * (area_h - 4 - prop) / brw_scroll_max;
                gui_retangulo(sb_x, view_y + 2 + off, 6, prop, BRW_COR_ROXO);
            }
        }
    }

    /* Barra de status */
    const char *st = "Pronto";
    int est = http_estado();
    if (brw_pagina_id == 3) {
        if (est == 0 || est == 1) st = "Conectando...";
        else if (est == 2)        st = "Baixando...";
        else if (est == 3)        st = "Carregado";
        else if (est == -1)       st = "Erro de rede";
    }
    gui_retangulo(x + 2, y + h - 20, w - 4, 18, BRW_COR_TOPO);
    gui_texto(x + 10, y + h - 18, st, BRW_COR_VERDE);
    gui_texto(x + w - 150, y + h - 18, FYD_VERSAO_CURTA " HTTPS", BRW_COR_SUAVE);
}

/* ---------- Cliques ---------- */
static void browser_on_click(int rel_x, int rel_y) {
    if (brw_win_estado == BRW_WIN_MINIMIZADA) return;

    int x, y, w, h;
    brw_geom(&x, &y, &w, &h);

    /* Barra de título */
    if (rel_y >= 2 && rel_y <= 28) {
        if (rel_x >= BRW_BTN_FECHAR(x, w) - x && rel_x <= BRW_BTN_FECHAR(x, w) - x + 20) {
            app_browser.aberta = 0;
            brw_win_estado = BRW_WIN_NORMAL;
            brw_hist_pos = -1;
            brw_hist_count = 0;
            return;
        }
        if (rel_x >= BRW_BTN_MAX(x, w) - x && rel_x <= BRW_BTN_MAX(x, w) - x + 20) {
            if (brw_win_estado == BRW_WIN_MAXIMIZADA) {
                app_browser.x = brw_salvo_x;
                app_browser.y = brw_salvo_y;
                app_browser.w = brw_salvo_w;
                app_browser.h = brw_salvo_h;
                brw_win_estado = BRW_WIN_NORMAL;
            } else {
                brw_salvo_x = app_browser.x;
                brw_salvo_y = app_browser.y;
                brw_salvo_w = app_browser.w;
                brw_salvo_h = app_browser.h;
                app_browser.x = 0;
                app_browser.y = 34;
                app_browser.w = TELA_W;
                app_browser.h = TELA_H - 72;
                brw_win_estado = BRW_WIN_MAXIMIZADA;
            }
            return;
        }
        if (rel_x >= BRW_BTN_MIN(x, w) - x && rel_x <= BRW_BTN_MIN(x, w) - x + 20) {
            browser_alternar_minimizar();
            return;
        }
        return;
    }

    int nav_y = 34;
    int fav_y = nav_y + 28;
    int view_y = fav_y + 22;

    /* [<][>] */
    if (rel_y >= nav_y && rel_y <= nav_y + 24) {
        if (rel_x >= 10 && rel_x <= 36)  { browser_voltar(); return; }
        if (rel_x >= 38 && rel_x <= 64)  { browser_avancar(); return; }
        if (rel_x >= 68 && rel_x <= 114) { browser_ir_para("fydelis://home"); return; }
        if (rel_x >= 68 + 50 && rel_x <= w - 56) { brw_foco_url = 1; brw_url_selecionada = 1; return; }
        if (rel_x >= w - 50 && rel_x <= w - 10) { brw_foco_url = 0; browser_navegar(); brw_hist_push(brw_url); return; }
        brw_foco_url = 0;
        return;
    }

    /* Favoritos */
    if (rel_y >= fav_y && rel_y <= fav_y + 18) {
        if (rel_x >= 84 && rel_x <= 144)       browser_ir_para("fydelis://home");
        else if (rel_x >= 152 && rel_x <= 244) browser_ir_para("fydelis://rede");
        else if (rel_x >= 252 && rel_x <= 332) browser_ir_para("fydelis://cve");
        else if (rel_x >= 342 && rel_x <= 512) browser_ir_para("fydelistechos.com.br");
        else if (rel_x >= 520 && rel_x <= 610) { brw_ver_fonte = !brw_ver_fonte; brw_scroll = 0; }
        brw_foco_url = 0;
        return;
    }

    /* Área de conteúdo: link/botao, campo, rolagem metade/metade */
    if (rel_y >= view_y && rel_y <= h - 22) {
        int px = x + rel_x, py = y + rel_y;
        if (px >= brw_input_x && px < brw_input_x + brw_input_w &&
            py >= brw_input_y && py < brw_input_y + brw_input_h) {
            brw_form_foco = 1; brw_foco_url = 0; return;
        }
        for (int i = 0; i < brw_links_n; i++) {
            if (px >= brw_links[i].x && px < brw_links[i].x + brw_links[i].w &&
                py >= brw_links[i].y && py < brw_links[i].y + brw_links[i].h) {
                char destino[BRW_URL_MAX];
                brw_str_cpy(destino, brw_links[i].url, BRW_URL_MAX);
                browser_ir_para(destino);
                return;
            }
        }
        if (rel_y > view_y + (h - 22 - view_y) / 2) {
            brw_scroll += 80;
            if (brw_scroll > brw_scroll_max) brw_scroll = brw_scroll_max;
        } else {
            brw_scroll -= 80;
            if (brw_scroll < 0) brw_scroll = 0;
        }
        return;
    }

    brw_foco_url = 0;
}

/* ---------- Teclado ---------- */
static void browser_on_key(char tecla) {
    if (brw_win_estado == BRW_WIN_MINIMIZADA) return;
    if (brw_form_foco) {
        int n = 0; while (brw_form_valor[n]) n++;
        if (tecla == '\n') {
            char destino[BRW_URL_MAX]; int m = 0;
            brw_resolver_url(brw_form_acao, destino, BRW_URL_MAX);
            while (destino[m]) m++;
            if (m < BRW_URL_MAX - 1) destino[m++] = '?';
            for (int i = 0; brw_form_campo[i] && m < BRW_URL_MAX - 1; i++) destino[m++] = brw_form_campo[i];
            if (m < BRW_URL_MAX - 1) destino[m++] = '=';
            for (int i = 0; brw_form_valor[i] && m < BRW_URL_MAX - 1; i++)
                destino[m++] = brw_form_valor[i] == ' ' ? '+' : brw_form_valor[i];
            destino[m] = 0;
            brw_form_foco = 0;
            browser_ir_para(destino);
        } else if (tecla == '\b') {
            if (n > 0) brw_form_valor[n - 1] = 0;
        } else if (tecla >= 32 && tecla <= 126 && n < 127) {
            brw_form_valor[n] = tecla; brw_form_valor[n + 1] = 0;
        }
        return;
    }
    if (!brw_foco_url) {
        /* Janela ativa: digitar ja vai para a URL (selecionada). */
        if (tecla < 32 || tecla > 126) return;
        brw_foco_url = 1; brw_url_selecionada = 1;
    }
    if (brw_url_selecionada && tecla >= 32 && tecla <= 126) {
        brw_url_len = 0; brw_url[0] = '\0'; brw_url_selecionada = 0;
    } else if (tecla == '\b') brw_url_selecionada = 0;

    if (tecla == '\n') {
        brw_foco_url = 0;
        browser_navegar();
        brw_hist_push(brw_url);
    } else if (tecla == '\b') {
        if (brw_url_len > 0) brw_url[--brw_url_len] = '\0';
    } else if (tecla >= 32 && tecla <= 126 && brw_url_len < BRW_URL_MAX - 1) {
        brw_url[brw_url_len++] = tecla;
        brw_url[brw_url_len] = '\0';
    }
}

FydelisApp app_browser = {
    .nome     = "Fydelis-Web",
    .categoria = CAT_REDE,
    .aberta   = 0,
    .x        = 150,
    .y        = 70,
    .w        = 760,
    .h        = 520,
    .abrir    = browser_abrir,
    .desenhar = browser_desenhar,
    .on_click = browser_on_click,
    .on_key   = browser_on_key
};
