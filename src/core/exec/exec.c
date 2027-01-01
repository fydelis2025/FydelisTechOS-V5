#include "core/exec.h"
#include "ui/desktop_top_bar.h"
#include "ui/desktop_widgets.h"
#include "ui/taskbar.h"
#include "drivers/fyd_uvc.h"
#include "ui/start_menu.h"
#include "ui/login_screen.h"
#include "ui/control_panel.h"
#include "fyd_formatos.h"
#include "fydlog.h"
#include "fyd_auth.h"
#include "gpu.h"
#include "icones.h"
#include "fontes_ui.h"
#include "user/apps/apps.h"  /* FydelisApp: definicao unica dos apps */
#include "fydelis_core.h"
#include "fyd_versao.h"
#include <stdint.h>
#include <stddef.h>

/* ============================================================================
- CORES E CONSTANTES DO AMBIENTE GRAFICO
- ============================================================================ */
#define COR_FUNDO_ESCURO     0xFF120826
#define COR_PAINEL           0xFF1E0E3D
#define COR_PAINEL_SEC       0xFF160A2E
#define COR_CARD             0xFF281352
#define COR_INPUT_BG         0xFF160A2E
#define COR_HOVER            0xFF3B1D75
#define COR_ROXO_NEON        0xFF9D4EDD
#define COR_ROXO_CLARO       0xFFC77DFF
#define COR_CIANO_NEON       0xFF00F5D4
#define COR_VERDE_NEON       0xFF00FF9C
#define COR_AMARELO_AVISO    0xFFFFD166
#define COR_VERMELHO_ALERTA  0xFFFF4D6D
#define COR_TEXTO_BRANCO     0xFFF8FAFC
#define COR_TEXTO_SUAVE      0xFFCBD5E1
#define COR_BORDA_SUTIL      0xFF4C2889

#define MODO_JANELA_SISTEMA  1
#define MODO_JANELA_APPS     3
#define MODO_JANELA_CONFIG   4

#define BG_W                 640
#define BG_H                 512
#define BG_SETORES           2560
#define LBA_BG_SPLASH        8192
#define LBA_BG_DESKTOP       13312

#define MAX_REDES_WIFI       16
#define WIFI_POP_W           280
#define WIFI_POP_H           260
#define WIFI_MAX_VISIVEIS    6

#define ETH_POP_W            296
#define ETH_POP_H            256

typedef struct {
    char     ssid[32];
    int      sinal;
    int      seguranca;
} RedeWifiItem;

/* FydelisApp vem de user/apps/apps.h (definicao unica). A copia local que
   existia aqui nao tinha nome/categoria: abrir() lia largura|altura da
   janela como ponteiro de funcao -> kernel panic 0x1A400000280 no clique. */
#include "exec_externs.h"

static uint32_t * const bg_buffer_ram = (uint32_t *)0x01400000;
static uint32_t lba_bg_carregado = 0;

/* ============================================================================
- HELPERS FREESTANDING (MEMORIA, STRINGS, E/S E GEOMETRIA)
- ============================================================================ */
static inline uint8_t inb(uint16_t porta) {
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(porta));
    return val;
}

static inline void outb(uint16_t porta, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(porta));
}

static inline void descansar_cpu_hlt(void) {
    __asm__ volatile ("hlt");
}

static inline void pausar_cpu_pause(void) {
    __asm__ volatile ("pause");
}

static inline uint64_t ler_tsc(void) {
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static size_t str_len(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static void str_copy(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!dst || !src || max_len == 0) return;
    while (i < max_len - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void num_para_str(int valor, char *buf, size_t tam) {
    if (tam < 2) return;
    char tmp[16];
    int i = 0;
    if (valor == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    if (valor < 0) {
        buf[0] = '-';
        buf[1] = '\0';
        return;
    }
    while (valor > 0 && i < 15) {
        tmp[i++] = (char)('0' + (valor % 10));
        valor /= 10;
    }
    size_t j = 0;
    while (i > 0 && j < tam - 1) buf[j++] = tmp[--i];
    buf[j] = '\0';
}

static int clamp_int(int val, int min_v, int max_v) {
    if (max_v < min_v) return min_v;
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

static int ponto_no_retangulo(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < (rx + rw) && py >= ry && py < (ry + rh));
}

static void obter_resolucao_atual(int *out_l, int *out_a) {
    int l = (fb_largura > 0) ? (int)fb_largura : 640;
    int a = (fb_altura  > 0) ? (int)fb_altura  : 512;
    if (l < 320) l = 320;
    if (a < 240) a = 240;
    *out_l = l;
    *out_a = a;
}

/* Arraste unificado (fyd_): uma janela por vez, pela barra de titulo,
   com clamp na tela e acima da barra de tarefas. Soltar fora encerra. */
typedef struct {
    int ativo;
    int *x, *y;
    int w, h, off_x, off_y;
} FydArraste;
static FydArraste fyd_arraste;
static void fyd_arraste_iniciar(int *x, int *y, int w, int h, int mx, int my) {
    fyd_arraste.ativo = 1; fyd_arraste.x = x; fyd_arraste.y = y;
    fyd_arraste.w = w; fyd_arraste.h = h;
    fyd_arraste.off_x = mx - *x; fyd_arraste.off_y = my - *y;
}
static void fyd_arraste_cancelar(void) { fyd_arraste.ativo = 0; }
static void fyd_arraste_atualizar(int mx, int my, int botao_esq, int L,
                                  int taskbar_y, int *redesenhar) {
    if (!fyd_arraste.ativo) return;
    if (!botao_esq) { fyd_arraste.ativo = 0; *redesenhar = 1; return; }
    int nx = clamp_int(mx - fyd_arraste.off_x, 0, L - fyd_arraste.w);
    int ny = clamp_int(my - fyd_arraste.off_y, 34, taskbar_y - fyd_arraste.h);
    if (nx != *fyd_arraste.x || ny != *fyd_arraste.y) {
        *fyd_arraste.x = nx; *fyd_arraste.y = ny; *redesenhar = 1;
    }
}

/* Posicao lembrada dos popups de rede (0=eth, 1=wifi): arrastaveis. */
static int fyd_pop_x[2] = { -1, -1 };
static int fyd_pop_y[2] = { -1, -1 };
static void calcular_popup_pos(int idx, int pop_w, int pop_h, int *out_x, int *out_y) {
    int L, A;
    obter_resolucao_atual(&L, &A);
    int min_x = 8;
    int max_x = L - pop_w - 8;
    if (max_x < min_x) max_x = min_x;
    int min_y = 36;
    int max_y = A - TASKBAR_ALTURA - pop_h - 4;
    if (max_y < min_y) max_y = min_y;
    if (fyd_pop_x[idx] < 0) {
        fyd_pop_x[idx] = clamp_int(L - pop_w - 14, min_x, max_x);
        fyd_pop_y[idx] = clamp_int(A - TASKBAR_ALTURA - pop_h - 4, min_y, max_y);
    }
    fyd_pop_x[idx] = clamp_int(fyd_pop_x[idx], 0, L - pop_w);
    fyd_pop_y[idx] = clamp_int(fyd_pop_y[idx], 34, A - TASKBAR_ALTURA - pop_h);
    *out_x = fyd_pop_x[idx];
    *out_y = fyd_pop_y[idx];
}

static void obter_estado_mouse(int *x, int *y, int *botoes) {
    uint32_t mx, my, mb;
    __asm__ volatile (
        "call mouse_ler_posicao"
        : "=D"(mx), "=S"(my), "=a"(mb)
        :
        : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory"
    );
    *x = (int)mx;
    *y = (int)my;
    *botoes = (int)mb;
}

static int ler_tecla_ps2(void) {
    static int shift_ativo  = 0;
    static int caps_ativo   = 0;
    static int estendido_e0 = 0;

    static const char mapa_normal[128] = {
        0,  27, '1','2','3','4','5','6','7','8','9','0','-','=', '\b',
        '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n', 0,
        'a','s','d','f','g','h','j','k','l',';','\'','`', 0, '\\',
        'z','x','c','v','b','n','m',',','.','/', 0, '*', 0, ' '
    };

    static const char mapa_shift[128] = {
        0,  27, '!','@','#','$','%','^','&','*','(',')','_','+', '\b',
        '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n', 0,
        'A','S','D','F','G','H','J','K','L',':','"','~', 0, '|',
        'Z','X','C','V','B','N','M','<','>','?', 0, '*', 0, ' '
    };

    while (1) {
        uint8_t status = inb(0x64);
        if ((status & 0x01) == 0) return 0;
        if (status & 0x20) return 0;

        uint8_t sc = inb(0x60);
        if (sc == 0xE0) { estendido_e0 = 1; continue; }
        if (estendido_e0) {
            estendido_e0 = 0;
            if (sc & 0x80) continue;
            if (sc == 0x48) return 0x81;
            if (sc == 0x50) return 0x82;
            if (sc == 0x4B) return 0x83;
            if (sc == 0x4D) return 0x84;
            if (sc == 0x1C) return '\n';
            continue;
        }
        if (sc == 0x3A) { caps_ativo = !caps_ativo; continue; }
        if (sc == 0x3B) return 0x91; /* F1 menu */
        if (sc == 0x3D) return 0x92; /* F3 fydelisbot */
        if (sc == 0x2A || sc == 0x36) { shift_ativo = 1; continue; }
        if (sc == 0xAA || sc == 0xB6) { shift_ativo = 0; continue; }
        if (sc & 0x80) continue;

        if (sc < sizeof(mapa_normal)) {
            char ch = shift_ativo ? mapa_shift[sc] : mapa_normal[sc];
            if (caps_ativo && ch >= 'a' && ch <= 'z') ch -= 32;
            else if (caps_ativo && ch >= 'A' && ch <= 'Z') ch += 32;
            if (ch != 0) return ch;
        }
    }
}

/* ============================================================================
- PRIMITIVAS GRAFICAS EXPORTADAS (core/exec.h)
- ============================================================================ */
void gpu_desenhar_icone(const uint32_t *pixels, int x, int y, int w, int h) {
    if (!pixels || !fb_base || w <= 0 || h <= 0) return;

    int L = (int)fb_largura;
    int A = (int)fb_altura;
    uint32_t pitch_bytes = fb_pitch ? fb_pitch : ((uint32_t)L * 4U);

    for (int py = 0; py < h; py++) {
        int dy = y + py;
        if (dy < 0 || dy >= A) continue;
        uint32_t *linha_dst = (uint32_t *)((uint8_t *)fb_base + (uint64_t)dy * pitch_bytes);
        const uint32_t *linha_src = pixels + ((size_t)py * (size_t)w);

        for (int px = 0; px < w; px++) {
            int dx = x + px;
            if (dx < 0 || dx >= L) continue;
            uint32_t cor = linha_src[px];
            if ((cor & 0xFF000000U) != 0) {
                linha_dst[dx] = 0xFF000000U | (cor & 0x00FFFFFFU);
            }
        }
    }
}

void gpu_escrever_texto(const char *texto, int x, int y, uint32_t cor) {
    gui_texto(x, y, texto, cor);
}

void gui_retangulo(int x, int y, int w, int h, uint32_t cor) {
    if (!fb_base || w <= 0 || h <= 0) return;

    int L = (int)fb_largura;
    int A = (int)fb_altura;
    int x0 = clamp_int(x, 0, L);
    int y0 = clamp_int(y, 0, A);
    int x1 = clamp_int(x + w, 0, L);
    int y1 = clamp_int(y + h, 0, A);
    if (x1 <= x0 || y1 <= y0) return;

    uint32_t pitch_bytes = fb_pitch ? fb_pitch : ((uint32_t)L * 4U);
    uint32_t pixel = 0xFF000000U | (cor & 0x00FFFFFFU);

    for (int py = y0; py < y1; py++) {
        uint32_t *linha = (uint32_t *)((uint8_t *)fb_base + (uint64_t)py * pitch_bytes);
        for (int px = x0; px < x1; px++) {
            linha[px] = pixel;
        }
    }
}

void gui_borda(int x, int y, int w, int h, uint32_t cor) {
    if (w <= 0 || h <= 0) return;
    gui_retangulo(x, y, w, 1, cor);
    gui_retangulo(x, y + h - 1, w, 1, cor);
    gui_retangulo(x, y, 1, h, cor);
    gui_retangulo(x + w - 1, y, 1, h, cor);
}

/* Fonte padrao unica Fydelis UI = Noto Sans leve (ver fontes_ui.h).
   gui_texto = Regular; gui_texto_titulo = SemiBold. Proporcional, com
   acentos (UTF-8 de 2 bytes e Latin-1). Medir com gui_texto_largura(),
   cortar com gui_texto_limite(): nada sai da caixa. Antes gui_texto
   chamava um stub vazio e o texto dos aplicativos nao aparecia. */
static int fonte_proximo_codigo(const char *str, size_t *pos) {
    unsigned char c = (unsigned char)str[*pos];
    if (c == 0) return 0;
    if ((c == 0xC2 || c == 0xC3) && (unsigned char)str[*pos + 1] >= 0x80 &&
        (unsigned char)str[*pos + 1] <= 0xBF) {
        int codigo = ((c & 0x1F) << 6) | ((unsigned char)str[*pos + 1] & 0x3F);
        *pos += 2;
        return codigo;
    }
    *pos += 1;
    return c;
}

static int fonte_avanco_codigo(int codigo) {
    int idx = fonte_ui_indice(codigo);
    return idx >= 0 ? fonte_ui_avancos[idx] : 4;
}

int gui_texto_largura(const char *str) {
    if (!str) return 0;
    int largura = 0, linha = 0;
    size_t pos = 0;
    int codigo;
    while ((codigo = fonte_proximo_codigo(str, &pos)) != 0) {
        if (codigo == '\n') {
            if (linha > largura) largura = linha;
            linha = 0;
        } else {
            linha += fonte_avanco_codigo(codigo);
        }
    }
    return linha > largura ? linha : largura;
}

static void desenhar_glifo_padrao(int x, int y, int codigo, uint32_t cor, int negrito) {
    int idx = fonte_ui_indice(codigo);
    if (!fb_base || idx < 0) return;
    int L = (int)fb_largura;
    int A = (int)fb_altura;
    uint32_t pitch_bytes = fb_pitch ? fb_pitch : ((uint32_t)L * 4U);
    uint32_t rgb = cor & 0x00FFFFFFU;
    const uint8_t *glifo = (negrito ? fonte_ui_bold_alpha : fonte_ui_alpha)[idx];

    for (int py = 0; py < FONTE_UI_H; py++) {
        int dy = y + py;
        if (dy < 0 || dy >= A) continue;
        uint32_t *linha_dst = (uint32_t *)((uint8_t *)fb_base + (uint64_t)dy * pitch_bytes);
        for (int px = 0; px < FONTE_UI_W; px++) {
            int dx = x + px;
            if (dx < 0 || dx >= L) continue;
            int bit = py * FONTE_UI_W + px;
            uint8_t pacote = glifo[bit / 2];
            uint32_t alpha = ((bit & 1) ? (pacote & 0x0F) : (pacote >> 4)) * 17U;
            if (alpha == 0) continue;
            if (alpha >= 240) {
                linha_dst[dx] = 0xFF000000U | rgb;
            } else {
                uint32_t dst = linha_dst[dx];
                uint32_t inv = 255U - alpha;
                uint32_t rr = (((rgb >> 16) & 0xFFU) * alpha + ((dst >> 16) & 0xFFU) * inv) / 255U;
                uint32_t rg = (((rgb >> 8) & 0xFFU) * alpha + ((dst >> 8) & 0xFFU) * inv) / 255U;
                uint32_t rb = ((rgb & 0xFFU) * alpha + (dst & 0xFFU) * inv) / 255U;
                linha_dst[dx] = 0xFF000000U | (rr << 16) | (rg << 8) | rb;
            }
        }
    }
}

static void desenhar_texto_padrao(int x, int y, const char *str, uint32_t cor,
                                  int negrito, int largura_max) {
    if (!str || !fb_base) return;
    int cx = x, cy = y;
    size_t pos = 0;
    int codigo;
    while ((codigo = fonte_proximo_codigo(str, &pos)) != 0) {
        if (codigo == '\n') { cy += FONTE_PADRAO_ALTURA; cx = x; continue; }
        int avanco = fonte_avanco_codigo(codigo);
        if (largura_max > 0 && (cx - x) + avanco > largura_max) break;
        desenhar_glifo_padrao(cx, cy, codigo, cor, negrito);
        cx += avanco;
    }
}

void gui_texto(int x, int y, const char *str, uint32_t cor) {
    desenhar_texto_padrao(x, y, str, cor, 0, 0);
}

void gui_texto_titulo(int x, int y, const char *str, uint32_t cor) {
    desenhar_texto_padrao(x, y, str, cor, 1, 0);
}

void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max) {
    desenhar_texto_padrao(x, y, str, cor, 0, largura_max);
}

void gui_texto_titulo_limite(int x, int y, const char *str, uint32_t cor, int largura_max) {
    desenhar_texto_padrao(x, y, str, cor, 1, largura_max);
}

/* Editor/colunas: cada caractere numa coluna fixa de passo px. */
void gui_texto_fixo(int x, int y, const char *str, uint32_t cor, int passo) {
    if (!str || !fb_base || passo < 4) return;
    int cx = x;
    size_t pos = 0;
    int codigo;
    while ((codigo = fonte_proximo_codigo(str, &pos)) != 0) {
        desenhar_glifo_padrao(cx, y, codigo, cor, 0);
        cx += passo;
    }
}

static void gui_texto_estilo(int x, int y, const char *str, uint32_t cor, int negrito) {
    desenhar_texto_padrao(x, y, str, cor, negrito, 0);
}

static void gui_texto_estilo_limite(int x, int y, const char *str, uint32_t cor,
                                    int negrito, int largura_max) {
    desenhar_texto_padrao(x, y, str, cor, negrito, largura_max);
}

//FUNÇÃO PARA ALTERAR A RESOLUÇÃO DA TELA
static int exec_aplicar_resolucao(int novo_l, int novo_a,
                                  int *out_l, int *out_a,
                                  StartMenuGeometria *menu_geo,
                                  TelemetriaSistema *telemetria,
                                  int *precisa_redesenhar) {
    if (novo_l < 640 || novo_a < 480 || novo_l > 4096 || novo_a > 4096) {
        return 0;
    }

    if (fb_redimensionar((uint32_t)novo_l, (uint32_t)novo_a)) {
        int l_atual = 0, a_atual = 0;
        obter_resolucao_atual(&l_atual, &a_atual);

        if (out_l) *out_l = l_atual;
        if (out_a) *out_a = a_atual;
        if (menu_geo) {
            start_menu_calcular_geometria(l_atual, a_atual - TASKBAR_ALTURA, menu_geo);
        }
        if (telemetria) {
            desktop_widgets_inicializar(telemetria, l_atual, a_atual);
        }
        if (precisa_redesenhar) {
            *precisa_redesenhar = 1;
        }
        return 1;
    }

    /* Sem suporte real a troca de modo neste hardware: mantem a
       resolucao detectada no boot e avisa falha (nada de fingir). */
    (void)menu_geo; (void)telemetria; (void)precisa_redesenhar;
    obter_resolucao_atual(out_l, out_a);
    return 0;
}

/* ============================================================================
- WALLPAPER ATA PIO28 E SPLASH DE CARREGAMENTO
- ============================================================================ */
static int ata_ler_setor_pio28(uint32_t lba, uint16_t *destino) {
    for (int t = 100000; t > 0 && (inb(0x1F7) & 0x80); t--) pausar_cpu_pause();

    outb(0x1F6, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    outb(0x1F2, 1);
    outb(0x1F3, (uint8_t)(lba & 0xFF));
    outb(0x1F4, (uint8_t)((lba >> 8) & 0xFF));
    outb(0x1F5, (uint8_t)((lba >> 16) & 0xFF));
    outb(0x1F7, 0x20);

    inb(0x3F6); inb(0x3F6); inb(0x3F6); inb(0x3F6);

    int pronto = 0;
    for (int t = 100000; t > 0; t--) {
        uint8_t st = inb(0x1F7);
        if (st & 0x01) return -1;
        if (!(st & 0x80) && (st & 0x08)) { pronto = 1; break; }
        pausar_cpu_pause();
    }
    if (!pronto) return -1;

    for (int i = 0; i < 256; i++) {
        uint16_t w;
        __asm__ volatile ("inw %1, %0" : "=a"(w) : "Nd"((uint16_t)0x1F0));
        destino[i] = w;
    }
    return 0;
}

static int carregar_wallpaper_ata(uint32_t lba_inicial) {
    if (lba_bg_carregado == lba_inicial) return 1;

    uint32_t total_px = BG_W * BG_H;
    for (uint32_t i = 0; i < total_px; i++) bg_buffer_ram[i] = COR_FUNDO_ESCURO;

    if (detectar_disco(0) == 0) {
        lba_bg_carregado = 0;
        return 0;
    }

    uint8_t *ptr = (uint8_t *)bg_buffer_ram;
    for (uint32_t s = 0; s < BG_SETORES; s++) {
        uint8_t *setor_ptr = ptr + ((size_t)s * 512u);
        if (ata_ler_setor_pio28(lba_inicial + s, (uint16_t *)setor_ptr) != 0) {
            lba_bg_carregado = 0;
            return 0;
        }
    }
    lba_bg_carregado = lba_inicial;
    return 1;
}

static void desenhar_background_ata(uint32_t lba_inicial, int L, int A) {
    static int map_x[4096];

    if (!fb_base || L <= 0 || A <= 0) return;

    uintptr_t fb_addr = (uintptr_t)fb_base;
    if (fb_addr < 0x100000ULL || fb_addr >= 0x100000000ULL || !carregar_wallpaper_ata(lba_inicial)) {
        gui_retangulo(0, 0, L, A, COR_FUNDO_ESCURO);
        return;
    }

    uint32_t pitch_bytes = fb_pitch ? fb_pitch : ((uint32_t)L * 4U);
    int max_w = (L < 4096) ? L : 4096;

    for (int px = 0; px < max_w; px++) map_x[px] = (px * BG_W) / L;

    for (int py = 0; py < A; py++) {
        int sy = (py * BG_H) / A;
        if (sy >= BG_H) sy = BG_H - 1;
        const uint32_t *src_linha = bg_buffer_ram + (sy * BG_W);
        uint32_t *dst_linha = (uint32_t *)((uint8_t *)fb_base + (uint64_t)py * pitch_bytes);

        for (int px = 0; px < max_w; px++) {
            uint32_t cor = src_linha[map_x[px]];
            dst_linha[px] = 0xFF000000u | (cor & 0x00FFFFFFu);
        }
    }
}

static void exibir_splash_carregamento(int L, int A) {
    int box_w = clamp_int((L * 46) / 100, 340, 520);
    int box_h = 156;
    int box_x = (L - box_w) / 2;
    int box_y = (A - box_h) / 2;
    int bar_x = box_x + 24;
    int bar_y = box_y + 92;
    int bar_w = box_w - 48;
    int bar_h = 20;

    cursor_restaurar_fundo();
    desenhar_background_ata(LBA_BG_SPLASH, L, A);

    gui_retangulo(box_x, box_y, box_w, box_h, COR_ROXO_NEON);
    gui_retangulo(box_x + 2, box_y + 2, box_w - 4, box_h - 4, COR_CARD);

    const char *titulo = "FYDELISTECH OS " FYD_VERSAO;
    int passo_bold = 0; (void)passo_bold;
    int titulo_x = box_x + (box_w - gui_texto_largura(titulo)) / 2;
    if (titulo_x < box_x + 12) titulo_x = box_x + 12;
    gui_texto_estilo(titulo_x, box_y + 22, titulo, COR_CIANO_NEON, 1);

    const char *sub = "Inicializando subsistemas graficos e sessao...";
    gui_texto(box_x + (box_w - gui_texto_largura(sub)) / 2, box_y + 54, sub, COR_TEXTO_SUAVE);

    gui_retangulo(bar_x, bar_y, bar_w, bar_h, COR_BORDA_SUTIL);
    gui_retangulo(bar_x + 1, bar_y + 1, bar_w - 2, bar_h - 2, COR_INPUT_BG);

    for (int passo = 1; passo <= 100; passo += 5) {
        int fill = ((bar_w - 4) * passo) / 100;
        if (fill > 0) gui_retangulo(bar_x + 2, bar_y + 2, fill, bar_h - 4, COR_CIANO_NEON);
        for (volatile uint32_t d = 0; d < 250000U; d++) pausar_cpu_pause();
    }
}

/* ============================================================================
- RTC E POPUPS DE REDE (WI-FI & ETH0)
- ============================================================================ */
static uint8_t bcd_para_bin(uint8_t val) {
    return (uint8_t)((val & 0x0F) + ((val >> 4) * 10));
}

static void ler_rtc_data_hora(TaskbarDataHora *dt) {
    if (!dt) return;
    while (1) {
        outb(0x70, 0x0A);
        if ((inb(0x71) & 0x80) == 0) break;
        pausar_cpu_pause();
    }

    outb(0x70, 0x00); uint8_t seg  = inb(0x71);
    outb(0x70, 0x02); uint8_t min  = inb(0x71);
    outb(0x70, 0x04); uint8_t hora = inb(0x71);
    outb(0x70, 0x07); uint8_t dia  = inb(0x71);
    outb(0x70, 0x08); uint8_t mes  = inb(0x71);
    outb(0x70, 0x09); uint8_t ano  = inb(0x71);
    outb(0x70, 0x0B); uint8_t regb = inb(0x71);

    if ((regb & 0x04) == 0) {
        seg  = bcd_para_bin(seg);
        min  = bcd_para_bin(min);
        hora = bcd_para_bin((uint8_t)(hora & 0x7F)) | (hora & 0x80);
        dia  = bcd_para_bin(dia);
        mes  = bcd_para_bin(mes);
        ano  = bcd_para_bin(ano);
    }
    if ((regb & 0x02) == 0 && (hora & 0x80)) {
        hora = (uint8_t)(((hora & 0x7F) + 12) % 24);
    }

    dt->seg  = seg;
    dt->min  = min;
    dt->hora = hora;
    dt->dia  = dia;
    dt->mes  = mes;
    dt->ano  = ano;
}

static int  wifi_popup_aberto = 0;
static int  wifi_indice_selecionado = -1;
static char wifi_status_msg[64] = "Pronto para escanear";
static int  wifi_pedindo_senha = 0;
static char wifi_senha_buf[64] = ""; /* nunca mostrada nem registrada */

static int  eth_popup_aberto = 0;
static int  eth_campo_ativo  = 0;
static char eth_ip_str[20]     = "10.0.2.15";
static char eth_mask_str[20]   = "255.255.255.0";
static char eth_gw_str[20]     = "10.0.2.2";
static char eth_status_msg[44] = "Modo: DHCP Automatico";

static void eth_popup_alternar(void) {
    eth_popup_aberto = !eth_popup_aberto;
    if (eth_popup_aberto) wifi_popup_aberto = 0;
}

static void eth_popup_desenhar(void) {
    if (!eth_popup_aberto) return;

    int px, py;
    calcular_popup_pos(0, ETH_POP_W, ETH_POP_H, &px, &py);

    gui_retangulo(px, py, ETH_POP_W, ETH_POP_H, COR_PAINEL_SEC);
    gui_borda(px, py, ETH_POP_W, ETH_POP_H, COR_CIANO_NEON);
    gui_retangulo(px + 2, py + 2, ETH_POP_W - 4, 24, COR_CARD);
    gui_texto_estilo(px + 10, py + 6, "Rede Cabeada (eth0 - E1000)", COR_CIANO_NEON, 1);

    gui_retangulo(px + ETH_POP_W - 26, py + 4, 20, 20, COR_VERMELHO_ALERTA);
    gui_texto_estilo(px + ETH_POP_W - 22, py + 5, "X", COR_TEXTO_BRANCO, 1);

    const char *labels[3] = { "Endereco IP:", "Mascara Rede:", "Gateway:" };
    char *campos[3] = { eth_ip_str, eth_mask_str, eth_gw_str };

    int cy = py + 34;
    for (int i = 0; i < 3; i++) {
        gui_texto_estilo(px + 12, cy, labels[i], COR_TEXTO_SUAVE, 1);
        cy += 16;

        int box_x = px + 12;
        int box_w = ETH_POP_W - 24;
        gui_retangulo(box_x, cy, box_w, 22, COR_INPUT_BG);
        gui_borda(box_x, cy, box_w, 22, (eth_campo_ativo == i) ? COR_CIANO_NEON : COR_BORDA_SUTIL);
        gui_texto_estilo(box_x + 8, cy + 4, campos[i], COR_TEXTO_BRANCO, 1);

        if (eth_campo_ativo == i) {
            int len = (int)str_len(campos[i]);
            gui_texto_estilo(box_x + 8 + gui_texto_largura(campos[i]), cy + 4, "_", COR_CIANO_NEON, 1);
        }
        cy += 28;
    }

    int btn_y = py + 196;
    gui_retangulo(px + 12, btn_y, 144, 24, COR_HOVER);
    gui_borda(px + 12, btn_y, 144, 24, COR_VERDE_NEON);
    gui_texto_estilo(px + 20, btn_y + 4, "Aplicar IP Fixo", COR_VERDE_NEON, 1);

    gui_retangulo(px + 164, btn_y, 120, 24, COR_HOVER);
    gui_borda(px + 164, btn_y, 120, 24, COR_CIANO_NEON);
    gui_texto_estilo(px + 184, btn_y + 4, "Usar DHCP", COR_CIANO_NEON, 1);

    gui_retangulo(px + 2, py + ETH_POP_H - 22, ETH_POP_W - 4, 20, COR_CARD);
    gui_texto_estilo(px + 10, py + ETH_POP_H - 18, eth_status_msg, COR_VERDE_NEON, 1);
}

static int eth_popup_processar_clique(int mx, int my) {
    if (!eth_popup_aberto) return 0;

    int px, py;
    calcular_popup_pos(0, ETH_POP_W, ETH_POP_H, &px, &py);

    if (!ponto_no_retangulo(mx, my, px, py, ETH_POP_W, ETH_POP_H)) {
        eth_popup_aberto = 0;
        return 0;
    }

    int rx = mx - px;
    int ry = my - py;

    if (rx >= ETH_POP_W - 26 && rx < ETH_POP_W - 6 && ry >= 4 && ry < 24) {
        eth_popup_aberto = 0;
        return 1;
    }
    if (ry >= 2 && ry < 26) {
        fyd_arraste_iniciar(&fyd_pop_x[0], &fyd_pop_y[0], ETH_POP_W, ETH_POP_H, mx, my);
        return 1;
    }

    int cy = 50;
    for (int i = 0; i < 3; i++) {
        if (rx >= 12 && rx <= ETH_POP_W - 12 && ry >= cy && ry <= cy + 22) {
            eth_campo_ativo = i;
            return 1;
        }
        cy += 44;
    }

    if (rx >= 12 && rx <= 156 && ry >= 196 && ry <= 220) {
        str_copy(eth_status_msg, "IP Fixo: ", sizeof(eth_status_msg));
        size_t p = str_len(eth_status_msg);
        str_copy(eth_status_msg + p, eth_ip_str, sizeof(eth_status_msg) - p);
        return 1;
    }

    if (rx >= 164 && rx <= 284 && ry >= 196 && ry <= 220) {
        dhcp_cliente_resetar();
        dhcp_cliente_iniciar();
        str_copy(eth_status_msg, "DHCP solicitado na eth0", sizeof(eth_status_msg));
        return 1;
    }

    return 1;
}

static void eth_popup_on_key(char tecla) {
    char *alvo = (eth_campo_ativo == 0) ? eth_ip_str :
                 (eth_campo_ativo == 1) ? eth_mask_str : eth_gw_str;
    size_t len = str_len(alvo);

    if (tecla == 27) {
        eth_popup_aberto = 0;
    } else if (tecla == '\t' || tecla == '\n') {
        eth_campo_ativo = (eth_campo_ativo + 1) % 3;
    } else if (tecla == '\b') {
        if (len > 0) alvo[len - 1] = '\0';
    } else if (((tecla >= '0' && tecla <= '9') || tecla == '.') && len < 15) {
        alvo[len] = tecla;
        alvo[len + 1] = '\0';
    }
}

static void wifi_popup_alternar(void) {
    wifi_popup_aberto = !wifi_popup_aberto;
    if (wifi_popup_aberto) {
        if (!wifi_detectar_placa()) {
            str_copy(wifi_status_msg, "Sem adaptador Wi-Fi PCI neste hardware/VM", sizeof(wifi_status_msg));
            return;
        }
        wifi_inicializar();
        sys_wifi_scan();
        str_copy(wifi_status_msg, "Busca concluida (driver generico)", sizeof(wifi_status_msg));
    }
}

static void wifi_popup_desenhar(void) {
    if (!wifi_popup_aberto) return;

    int px, py;
    calcular_popup_pos(1, WIFI_POP_W, WIFI_POP_H, &px, &py);

    gui_retangulo(px, py, WIFI_POP_W, WIFI_POP_H, COR_PAINEL_SEC);
    gui_borda(px, py, WIFI_POP_W, WIFI_POP_H, COR_ROXO_NEON);
    gui_retangulo(px + 2, py + 2, WIFI_POP_W - 4, 24, COR_CARD);
    gui_texto_estilo(px + 10, py + 6, "Wi-Fi FydelisNet", COR_CIANO_NEON, 1);

    gui_retangulo(px + WIFI_POP_W - 26, py + 4, 20, 20, COR_VERMELHO_ALERTA);
    gui_texto_estilo(px + WIFI_POP_W - 22, py + 5, "X", COR_TEXTO_BRANCO, 1);

    gui_retangulo(px + 10, py + 32, 92, 22, COR_HOVER);
    gui_borda(px + 10, py + 32, 92, 22, COR_CIANO_NEON);
    gui_texto_estilo(px + 20, py + 36, "Escanear", COR_CIANO_NEON, 1);

    gui_retangulo(px + WIFI_POP_W - 112, py + 32, 102, 22, COR_HOVER);
    gui_borda(px + WIFI_POP_W - 112, py + 32, 102, 22, COR_AMARELO_AVISO);
    gui_texto_estilo(px + WIFI_POP_W - 104, py + 36, "Desconectar", COR_AMARELO_AVISO, 1);

    int ly = py + 62;
    int exibidas = 0;

    for (int i = 0; i < MAX_REDES_WIFI && exibidas < WIFI_MAX_VISIVEIS; i++) {
        if (wifi_scan_lista[i].ssid[0] == '\0') continue;

        uint32_t bg = (i == wifi_indice_selecionado) ? COR_HOVER : COR_INPUT_BG;
        gui_retangulo(px + 10, ly, WIFI_POP_W - 20, 24, bg);
        gui_borda(px + 10, ly, WIFI_POP_W - 20, 24, COR_BORDA_SUTIL);
        gui_texto_estilo(px + 16, ly + 5, wifi_scan_lista[i].ssid, COR_TEXTO_BRANCO, 1);

        if (wifi_scan_lista[i].seguranca == 0) {
            gui_texto_estilo(px + WIFI_POP_W - 72, ly + 5, "Aberta", COR_VERDE_NEON, 1);
        } else {
            gui_texto_estilo(px + WIFI_POP_W - 60, ly + 5, "WPA2", COR_AMARELO_AVISO, 1);
        }
        ly += 27;
        exibidas++;
    }

    if (exibidas == 0) {
        gui_texto_estilo(px + 16, py + 80, "Nenhuma rede Wi-Fi encontrada.", COR_TEXTO_SUAVE, 1);
    }

    if (wifi_pedindo_senha) {
        int sy = py + WIFI_POP_H - 64;
        gui_texto_estilo(px + 10, sy, "Senha da rede (oculta):", COR_TEXTO_SUAVE, 1);
        gui_retangulo(px + 10, sy + 16, WIFI_POP_W - 20, 22, COR_INPUT_BG);
        gui_borda(px + 10, sy + 16, WIFI_POP_W - 20, 22, COR_CIANO_NEON);
        char mascara[40]; size_t mn = str_len(wifi_senha_buf); if (mn > 36) mn = 36;
        for (size_t i = 0; i < mn; i++) mascara[i] = '*'; mascara[mn] = 0;
        gui_texto_estilo(px + 18, sy + 20, mascara, COR_TEXTO_BRANCO, 1);
    }
    gui_retangulo(px + 2, py + WIFI_POP_H - 22, WIFI_POP_W - 4, 20, COR_CARD);
    gui_texto_estilo(px + 10, py + WIFI_POP_H - 18, wifi_status_msg, COR_VERDE_NEON, 1);
}

static int wifi_popup_processar_clique(int mx, int my) {
    if (!wifi_popup_aberto) return 0;

    int px, py;
    calcular_popup_pos(1, WIFI_POP_W, WIFI_POP_H, &px, &py);

    if (!ponto_no_retangulo(mx, my, px, py, WIFI_POP_W, WIFI_POP_H)) {
        wifi_popup_aberto = 0;
        return 0;
    }

    int rx = mx - px;
    int ry = my - py;

    if (rx >= WIFI_POP_W - 26 && rx < WIFI_POP_W - 6 && ry >= 4 && ry < 24) {
        wifi_popup_aberto = 0;
        return 1;
    }
    if (ry >= 2 && ry < 26) {
        fyd_arraste_iniciar(&fyd_pop_x[1], &fyd_pop_y[1], WIFI_POP_W, WIFI_POP_H, mx, my);
        return 1;
    }

    if (rx >= 10 && rx <= 102 && ry >= 32 && ry <= 54) {
        if (wifi_detectar_placa()) {
            wifi_inicializar();
            sys_wifi_scan();
            str_copy(wifi_status_msg, "Escaneamento concluido", sizeof(wifi_status_msg));
        } else {
            str_copy(wifi_status_msg, "Sem placa Wi-Fi PCI", sizeof(wifi_status_msg));
        }
        return 1;
    }

    if (rx >= WIFI_POP_W - 112 && rx <= WIFI_POP_W - 10 && ry >= 32 && ry <= 54) {
        sys_wifi_desconectar();
        wifi_indice_selecionado = -1;
        str_copy(wifi_status_msg, "Desconectado", sizeof(wifi_status_msg));
        return 1;
    }

    int ly = 62;
    int exibidas = 0;
    for (int i = 0; i < MAX_REDES_WIFI && exibidas < WIFI_MAX_VISIVEIS; i++) {
        if (wifi_scan_lista[i].ssid[0] == '\0') continue;
        if (rx >= 10 && rx <= WIFI_POP_W - 10 && ry >= ly && ry <= ly + 24) {
            wifi_indice_selecionado = i;
            if (wifi_scan_lista[i].seguranca != 0) {
                wifi_pedindo_senha = 1;
                wifi_senha_buf[0] = 0;
                str_copy(wifi_status_msg, "Digite a senha e Enter", sizeof(wifi_status_msg));
            } else if (sys_wifi_conectar(wifi_scan_lista[i].ssid)) {
                dhcp_cliente_iniciar();
                str_copy(wifi_status_msg, "Conectado, pedindo IP (DHCP)", sizeof(wifi_status_msg));
            } else {
                str_copy(wifi_status_msg, "Falha ao conectar na rede", sizeof(wifi_status_msg));
            }
            return 1;
        }
        ly += 27;
        exibidas++;
    }

    return 1;
}

static void wifi_popup_on_key(int tecla) {
    if (tecla == 27) { wifi_popup_aberto = 0; wifi_pedindo_senha = 0; wifi_senha_buf[0]=0; return; }
    if (!wifi_pedindo_senha) return;
    size_t len = str_len(wifi_senha_buf);
    if (tecla == '\b') { if (len) wifi_senha_buf[len-1]=0; return; }
    if (tecla == '\n' || tecla == '\r') {
        wifi_definir_senha(wifi_senha_buf);
        for (size_t i=0;i<sizeof(wifi_senha_buf);i++) wifi_senha_buf[i]=0;
        wifi_pedindo_senha = 0;
        if (wifi_indice_selecionado >= 0 &&
            sys_wifi_conectar(wifi_scan_lista[wifi_indice_selecionado].ssid)) {
            dhcp_cliente_iniciar();
            str_copy(wifi_status_msg, "Conectado, pedindo IP (DHCP)", sizeof(wifi_status_msg));
        } else {
            str_copy(wifi_status_msg, "Nao conectou: senha ou driver", sizeof(wifi_status_msg));
        }
        return;
    }
    if (tecla >= 32 && tecla < 127 && len < sizeof(wifi_senha_buf)-1) {
        wifi_senha_buf[len]=(char)tecla; wifi_senha_buf[len+1]=0;
    }
}

/* ============================================================================
- DESPACHO DE ACOES DO MENU INICIAR E ARRASTE COM CLAMP
- ============================================================================ */

/* ================= fydelisbot: systray + monitor + canal Neuralese =================
   Sobe carregado apos o login (icone no systray). Monitora com fontes
   reais; sem fonte, mostra estado honesto. Nunca altera o sistema sozinho. */
static int  fyd_bot_janela_aberta = 0;
static int  fyd_bot_pausado = 0;
static int  fyd_bot_alerta = 0;
static char fyd_bot_ultimo_evento[72] = "monitor iniciado apos o login";
static char fyd_bot_canal_msg[72] = "canal Neuralese pronto";
static int  fyd_bot_aviso_ativo = 0;   /* aviso "fydelisbot ativo" pos-login */
static int  fyd_bot_aviso_seg0  = -1;  /* segundo do RTC em que apareceu */
static int  fyd_bot_link_ant = -1;
static int  fyd_bot_x = -1, fyd_bot_y = -1; /* posicao lembrada (arrastavel) */
/* Geometria unica do fydelisbot: desenho e clique usam os MESMOS numeros.
   (O botao Fechar nao funcionava porque o clique calculava 22*6 linhas e
   o desenho avancava 7 linhas: a area clicavel ficava 22px acima.) */
#define FYD_BOT_W 500
#define FYD_BOT_H 486
static void fyd_bot_geometria(int L, int taskbar_y, int *x, int *y,
                              int *w, int *h, int *botoes_y, int *bw) {
    *w = FYD_BOT_W; if (*w > L - 16) *w = L - 16;
    *h = FYD_BOT_H; if (*h > taskbar_y - 44) *h = taskbar_y - 44;
    if (fyd_bot_x < 0) { fyd_bot_x = L - *w - 10; fyd_bot_y = taskbar_y - *h - 8; }
    fyd_bot_x = clamp_int(fyd_bot_x, 0, L - *w);
    fyd_bot_y = clamp_int(fyd_bot_y, 34, taskbar_y - *h);
    *x = fyd_bot_x; *y = fyd_bot_y;
    *botoes_y = *y + *h - 40;
    *bw = (*w - 44) / 3;
}

static int fyd_bot_estado_systray(void) {
    if (fyd_bot_pausado) return 2;
    if (fyd_bot_alerta) return 3;
    return 1;
}
static void fyd_bot_evento(const char *msg, int alerta) {
    str_copy(fyd_bot_ultimo_evento, msg, sizeof(fyd_bot_ultimo_evento));
    fyd_bot_alerta = alerta;
    audit_registrar(19 /*AUDIT_FYDAI*/, alerta ? 2 : 0, "fydelisbot", msg);
}
static void fyd_bot_monitor_tick(int link_rede, int disco_ok) {
    if (fyd_bot_pausado) return;
    if (fyd_bot_link_ant >= 0 && link_rede != fyd_bot_link_ant) {
        fyd_bot_evento(link_rede ? "rede cabeada conectou" : "rede cabeada caiu", !link_rede);
    }
    if (!disco_ok && fyd_bot_link_ant >= 0 && !fyd_bot_alerta)
        fyd_bot_evento("disco ATA nao respondeu", 1);
    fyd_bot_link_ant = link_rede;
}
static void fyd_bot_desenhar(int L, int taskbar_y, int cpu_pct, int link_rede,
                             const char *usuario, int eh_admin) {
    if (!fyd_bot_janela_aberta) return;
    int x, y, w, h, botoes_y, bw_geom;
    fyd_bot_geometria(L, taskbar_y, &x, &y, &w, &h, &botoes_y, &bw_geom);
    gui_retangulo(x, y, w, h, COR_PAINEL_SEC);
    gui_borda(x, y, w, h, COR_CIANO_NEON);
    gui_retangulo(x + 2, y + 2, w - 4, 28, COR_CARD);
    gui_texto_estilo(x + 12, y + 8, "fydelisbot - IA do FydelisTechOS", COR_CIANO_NEON, 1);
    gui_retangulo(x + w - 26, y + 5, 20, 20, COR_VERMELHO_ALERTA);
    gui_texto_estilo(x + w - 22, y + 6, "X", COR_TEXTO_BRANCO, 1);
    int cy = y + 42;
    char linha[96]; char num[16];
    str_copy(linha, fyd_bot_pausado ? "Estado: monitor PAUSADO" : "Estado: monitor ATIVO", sizeof(linha));
    gui_texto_estilo(x + 14, cy, linha, fyd_bot_pausado ? COR_AMARELO_AVISO : COR_VERDE_NEON, 1); cy += 22;
    str_copy(linha, "Usuario: ", sizeof(linha));
    { size_t q = str_len(linha); str_copy(linha+q, usuario ? usuario : "-", sizeof(linha)-q); }
    { size_t q = str_len(linha); str_copy(linha+q, eh_admin ? " (admin)" : " (usuario)", sizeof(linha)-q); }
    gui_texto_estilo(x + 14, cy, linha, COR_TEXTO_BRANCO, 1); cy += 22;
    str_copy(linha, "CPU estimada: ", sizeof(linha));
    num_para_str(cpu_pct, num, sizeof(num));
    { size_t q = str_len(linha); str_copy(linha+q, num, sizeof(linha)-q); }
    { size_t q = str_len(linha); str_copy(linha+q, "%", sizeof(linha)-q); }
    gui_texto_estilo(x + 14, cy, linha, COR_TEXTO_SUAVE, 1); cy += 22;
    gui_texto_estilo(x + 14, cy, link_rede ? "Rede cabeada: link ativo" : "Rede cabeada: sem link", COR_TEXTO_SUAVE, 1); cy += 22;
    str_copy(linha, "IP: ", sizeof(linha));
    { const char *ip = rede_ler_ip(); size_t q = str_len(linha);
      str_copy(linha+q, (ip && ip[0]) ? ip : "aguardando DHCP", sizeof(linha)-q); }
    gui_texto_estilo(x + 14, cy, linha, COR_TEXTO_SUAVE, 1); cy += 22;
    gui_texto_estilo(x + 14, cy, wifi_detectar_placa() ? "Wi-Fi: adaptador PCI detectado" :
              "Wi-Fi: sem adaptador PCI aqui", COR_TEXTO_SUAVE, 1); cy += 22;
    str_copy(linha, "Auditoria: ", sizeof(linha));
    num_para_str((int)audit_contar(), num, sizeof(num));
    { size_t q = str_len(linha); str_copy(linha+q, num, sizeof(linha)-q); }
    { size_t q = str_len(linha); str_copy(linha+q, " eventos", sizeof(linha)-q); }
    gui_texto_estilo(x + 14, cy, linha, COR_TEXTO_SUAVE, 1); cy += 22;
    gui_texto_estilo(x + 14, cy, "fydb: usuarios/config/auditoria", COR_TEXTO_SUAVE, 1); cy += 26;
    gui_texto_estilo(x + 14, cy, "Ultimo evento:", COR_ROXO_CLARO, 1); cy += 18;
    gui_texto_estilo_limite(x + 14, cy, fyd_bot_ultimo_evento, fyd_bot_alerta ? COR_AMARELO_AVISO : COR_TEXTO_BRANCO, 1, w - 28); cy += 26;
    gui_texto_estilo_limite(x + 14, cy, fyd_bot_canal_msg, COR_CIANO_NEON, 1, w - 28); cy += 24;
    { extern const char *rede_ler_gateway(void); extern const char *rede_ler_dns(void);
      extern const char *fyd_internet_estado(void);
      str_copy(linha, "Gateway: ", sizeof(linha));
      { const char *g = rede_ler_gateway(); size_t q = str_len(linha);
        str_copy(linha+q, (g && g[0]) ? g : "-", sizeof(linha)-q); }
      { size_t q = str_len(linha); str_copy(linha+q, "  DNS: ", sizeof(linha)-q); }
      { const char *d = rede_ler_dns(); size_t q = str_len(linha);
        str_copy(linha+q, (d && d[0]) ? d : "-", sizeof(linha)-q); }
      gui_texto_estilo_limite(x + 14, cy, linha, COR_TEXTO_SUAVE, 1, w - 28); cy += 22;
      gui_texto_estilo_limite(x + 14, cy, fyd_internet_estado(), COR_CIANO_NEON, 1, w - 28); cy += 22; }
    gui_texto_estilo(x + 14, cy, "Criador: Adiel Santos Fontes (fyd_)", COR_TEXTO_SUAVE, 1); cy += 18;
    gui_texto_estilo(x + 14, cy, "Gemini - mentor de Adiel | Muse - coautor", COR_ROXO_CLARO, 1); cy += 24;
    gui_texto_estilo(x + 14, cy, "Conta local fydb: ativa (sem internet)", COR_TEXTO_SUAVE, 1); cy += 18;
    gui_texto_estilo(x + 14, cy, "Google/GitHub: nao conectado", COR_TEXTO_SUAVE, 1); cy += 18;
    { static int fyd_2fa_cache = -1;
      if (fyd_2fa_cache < 0) { extern int fyd_2fa_ativo(void) __attribute__((weak));
        fyd_2fa_cache = (fyd_2fa_ativo && fyd_2fa_ativo()) ? 1 : 0; }
      gui_texto_estilo(x + 14, cy, fyd_2fa_cache ? "2FA: ATIVO (codigo local)" : "2FA: desativado (opcional)", COR_TEXTO_SUAVE, 1); cy += 24; }
    int bw = bw_geom; cy = botoes_y;
    gui_retangulo(x + 14, cy, bw, 26, COR_HOVER); gui_borda(x + 14, cy, bw, 26, COR_CIANO_NEON);
    gui_texto_estilo(x + 22, cy + 5, "Testar canal", COR_CIANO_NEON, 1);
    gui_retangulo(x + 14 + bw + 8, cy, bw, 26, COR_HOVER); gui_borda(x + 14 + bw + 8, cy, bw, 26, COR_AMARELO_AVISO);
    gui_texto_estilo(x + 22 + bw + 8, cy + 5, fyd_bot_pausado ? "Retomar" : "Pausar", COR_AMARELO_AVISO, 1);
    gui_retangulo(x + 14 + 2*(bw+8), cy, bw, 26, COR_HOVER); gui_borda(x + 14 + 2*(bw+8), cy, bw, 26, COR_BORDA_SUTIL);
    gui_texto_estilo(x + 22 + 2*(bw+8), cy + 5, "Fechar", COR_TEXTO_BRANCO, 1);
}
static void fyd_bot_aviso_desenhar(int L, int taskbar_y) {
    if (!fyd_bot_aviso_ativo) return;
    int w = 308, h = 56;
    int x = L - w - 10, y = taskbar_y - h - 10;
    gui_retangulo(x, y, w, h, COR_PAINEL_SEC);
    gui_borda(x, y, w, h, COR_CIANO_NEON);
    gui_retangulo(x + 2, y + 2, 4, h - 4, COR_VERDE_NEON);
    gpu_desenhar_icone(icone_sistema, x + 14, y + 10, ICONE_TAM, ICONE_TAM);
    gui_retangulo(x + 14 + ICONE_TAM - 4, y + 10 + ICONE_TAM - 4, 5, 5, COR_VERDE_NEON);
    gui_texto_estilo(x + 46, y + 8, "fydelisbot ativo", COR_TEXTO_BRANCO, 1);
    gui_texto(x + 46, y + 30, "monitorando o sistema para voce", COR_TEXTO_SUAVE);
}

static int fyd_bot_clique(int L, int taskbar_y, int mx, int my) {
    if (fyd_bot_aviso_ativo) {
        int aw = 308, ah = 56;
        int ax = L - aw - 10, ay = taskbar_y - ah - 10;
        if (ponto_no_retangulo(mx, my, ax, ay, aw, ah)) {
            fyd_bot_aviso_ativo = 0;
            return 1;
        }
    }
    if (!fyd_bot_janela_aberta) return 0;
    int x, y, w, h, cy, bw;
    fyd_bot_geometria(L, taskbar_y, &x, &y, &w, &h, &cy, &bw);
    if (!ponto_no_retangulo(mx, my, x, y, w, h)) return 0;
    if (ponto_no_retangulo(mx, my, x + w - 26, y + 5, 20, 20)) { fyd_bot_janela_aberta = 0; return 1; }
    if (my - y < 30) { /* barra de titulo: arrastar */
        fyd_arraste_iniciar(&fyd_bot_x, &fyd_bot_y, w, h, mx, my);
        return 1;
    }
    if (ponto_no_retangulo(mx, my, x + 14, cy, bw, 26)) {
        static char saida[512];
        if (fydelisbot_canal_teste(saida, sizeof(saida)) == 0)
            str_copy(fyd_bot_canal_msg, "canal Neuralese: troca OK e auditada", sizeof(fyd_bot_canal_msg));
        else
            str_copy(fyd_bot_canal_msg, "canal Neuralese: falha no teste", sizeof(fyd_bot_canal_msg));
        fyd_bot_evento("canal Neuralese testado pelo dono", 0);
        return 1;
    }
    if (ponto_no_retangulo(mx, my, x + 14 + bw + 8, cy, bw, 26)) {
        fyd_bot_pausado = !fyd_bot_pausado;
        fyd_bot_evento(fyd_bot_pausado ? "monitor pausado pelo dono" : "monitor retomado", 0);
        return 1;
    }
    if (ponto_no_retangulo(mx, my, x + 14 + 2*(bw+8), cy, bw, 26)) { fyd_bot_janela_aberta = 0; return 1; }
    return 1;
}


/* ================= energia: confirmar, salvar, desligar sem travar =====
   Desligar/Reiniciar nunca chamam a porta direto do clique: confirmacao
   na tela, auditoria+log gravados, tela de encerramento e, se a VM
   recusar o ACPI, volta ao desktop com aviso (nunca tela congelada). */
static int  fyd_energia_pendente = 0; /* 1=desligar 2=reiniciar */
static char fyd_energia_aviso[160] = "";
static void fyd_energia_geometria(int L, int A, int *x, int *y, int *w, int *h) {
    *w = 460; if (*w > L - 24) *w = L - 24;
    *h = 196;
    *x = (L - *w) / 2; *y = (A - *h) / 2;
}
static void fyd_energia_desenhar(int L, int A) {
    if (!fyd_energia_pendente && !fyd_energia_aviso[0]) return;
    int x, y, w, h; fyd_energia_geometria(L, A, &x, &y, &w, &h);
    gui_retangulo(x, y, w, h, COR_PAINEL_SEC);
    gui_borda(x, y, w, h, fyd_energia_pendente ? COR_AMARELO_AVISO : COR_CIANO_NEON);
    gui_retangulo(x + 2, y + 2, w - 4, 30, COR_CARD);
    gui_texto_estilo(x + 14, y + 8,
        fyd_energia_pendente == 1 ? "Desligar o FydelisTechOS?" :
        fyd_energia_pendente == 2 ? "Reiniciar o FydelisTechOS?" :
                                    "Energia", COR_CIANO_NEON, 1);
    gui_texto_estilo(x + w - 92, y + 8, FYD_VERSAO_CURTA, COR_TEXTO_SUAVE, 1);
    if (fyd_energia_pendente) {
        gui_texto_limite(x + 14, y + 48,
            "Auditoria e log serao gravados antes. Trabalho nao salvo",
            COR_TEXTO_BRANCO, w - 28);
        gui_texto_limite(x + 14, y + 70,
            "nos aplicativos abertos pode ser perdido.",
            COR_TEXTO_BRANCO, w - 28);
        int bw = (w - 42) / 2, by = y + h - 52;
        gui_retangulo(x + 14, by, bw, 34, COR_HOVER);
        gui_borda(x + 14, by, bw, 34, COR_VERMELHO_ALERTA);
        gui_texto_estilo(x + 14 + bw / 2 - 42, by + 8,
            fyd_energia_pendente == 1 ? "Desligar agora" : "Reiniciar agora",
            COR_VERMELHO_ALERTA, 1);
        gui_retangulo(x + 28 + bw, by, bw, 34, COR_HOVER);
        gui_borda(x + 28 + bw, by, bw, 34, COR_CIANO_NEON);
        gui_texto_estilo(x + 28 + bw + bw / 2 - 30, by + 8, "Cancelar",
                         COR_CIANO_NEON, 1);
    } else {
        gui_texto_limite(x + 14, y + 48, fyd_energia_aviso,
                         COR_AMARELO_AVISO, w - 28);
        int bw = 180, by = y + h - 52;
        gui_retangulo(x + (w - bw) / 2, by, bw, 34, COR_HOVER);
        gui_borda(x + (w - bw) / 2, by, bw, 34, COR_CIANO_NEON);
        gui_texto_estilo(x + w / 2 - 14, by + 8, "Voltar", COR_CIANO_NEON, 1);
    }
}
static void fyd_energia_executar(int L, int A) {
    int acao = fyd_energia_pendente;
    fyd_energia_pendente = 0;
    if (!acao) return;
    audit_registrar(12 /*AUDIT_SYS_DESLIGADO*/, 0, "energia",
                    acao == 1 ? "desligamento confirmado pelo dono"
                              : "reinicio confirmado pelo dono");
    fydlog_escrever(LOG_INFO, acao == 1 ? "Desligando (confirmado)"
                                        : "Reiniciando (confirmado)");
    /* tela de encerramento antes de qualquer porta ACPI */
    cursor_restaurar_fundo();
    backbuffer_iniciar_frame();
    gui_retangulo(0, 0, L, A, COR_FUNDO_ESCURO);
    gui_texto_estilo(L / 2 - 150, A / 2 - 30,
        acao == 1 ? "Desligando o FydelisTechOS..." : "Reiniciando o FydelisTechOS...",
        COR_CIANO_NEON, 1);
    gui_texto(L / 2 - 150, A / 2 + 2, "Salvando auditoria e log. Aguarde.",
              COR_TEXTO_SUAVE);
    gui_texto(L / 2 - 150, A / 2 + 26, FYD_VERSAO, COR_ROXO_CLARO);
    backbuffer_apresentar_frame(L, A);
    int ok = (acao == 1) ? energia_desligar_agora() : energia_reiniciar_agora();
    (void)ok; /* se voltou, a maquina recusou: avisar, nunca congelar */
    str_copy(fyd_energia_aviso, energia_ultimo_erro(),
             sizeof(fyd_energia_aviso));
    audit_registrar(12 /*AUDIT_SYS_DESLIGADO*/, 1, "energia",
                    "VM/maquina recusou energia; interface recuperada");
    fydlog_escrever(LOG_AVISO, "Energia recusada pela VM; desktop recuperado");
}
/* 1 = clique tratado pelo dialogo de energia */
static int fyd_energia_clique(int L, int A, int mx, int my) {
    if (!fyd_energia_pendente && !fyd_energia_aviso[0]) return 0;
    int x, y, w, h; fyd_energia_geometria(L, A, &x, &y, &w, &h);
    if (fyd_energia_pendente) {
        int bw = (w - 42) / 2, by = y + h - 52;
        if (ponto_no_retangulo(mx, my, x + 14, by, bw, 34)) {
            fyd_energia_executar(L, A);
            return 1;
        }
        if (ponto_no_retangulo(mx, my, x + 28 + bw, by, bw, 34) ||
            !ponto_no_retangulo(mx, my, x, y, w, h)) {
            fyd_energia_pendente = 0;
            return 1;
        }
        return 1;
    }
    int bw = 180, by = y + h - 52;
    if (ponto_no_retangulo(mx, my, x + (w - bw) / 2, by, bw, 34) ||
        !ponto_no_retangulo(mx, my, x, y, w, h))
        fyd_energia_aviso[0] = 0;
    return 1;
}

static int aplicar_acao_menu_iniciar(StartMenuAcao acao, int L, int A, int taskbar_h,
                                     PainelControleWin7 *painel,
                                     int *janela_aberta, int *modo_janela, int *out_retorno_desktop) {
    *out_retorno_desktop = -1;

    switch (acao) {
        case START_MENU_ACAO_EXPLORER:
            if (app_explorer.abrir) app_explorer.abrir();
            return 1;
        case START_MENU_ACAO_APPS:
            *modo_janela = MODO_JANELA_APPS;
            *janela_aberta = 1;
            return 1;
        case START_MENU_ACAO_TERMINAL:
            *out_retorno_desktop = 0;
            return 1;
        case START_MENU_ACAO_AGENDA:
            *modo_janela = MODO_JANELA_APPS;
            *janela_aberta = 1;
            return 1;
        case START_MENU_ACAO_SISTEMA:
            *modo_janela = MODO_JANELA_SISTEMA;
            *janela_aberta = 1;
            return 1;
        case START_MENU_ACAO_CONFIG:
        case START_MENU_ACAO_REDE:
            *janela_aberta = 0;
            control_panel_abrir(painel, L, A, taskbar_h);
            return 1;
        case START_MENU_ACAO_CALCULADORA:
            if (app_calculadora.abrir) app_calculadora.abrir();
            return 1;
        case START_MENU_ACAO_LOGS:
            if (app_visualizador_logs.abrir) app_visualizador_logs.abrir();
            return 1;
        case START_MENU_ACAO_BROWSER:
            if (app_browser.abrir) app_browser.abrir();
            return 1;
        case START_MENU_ACAO_NOTEPAD:
            if (app_notepad.abrir) app_notepad.abrir();
            return 1;
        case START_MENU_ACAO_TRAVAR_SESSAO:
            *out_retorno_desktop = 1;
            return 1;
        case START_MENU_ACAO_REINICIAR:
            fyd_energia_aviso[0] = 0; fyd_energia_pendente = 2;
            return 1;
        case START_MENU_ACAO_DESLIGAR:
            fyd_energia_aviso[0] = 0; fyd_energia_pendente = 1;
            return 1;
        case START_MENU_ACAO_FYDELISBOT:
            fyd_bot_janela_aberta = 1;
            return 1;
        case START_MENU_ACAO_NEURALESE:
            /* Abrir nunca trava: janela na hora, teste so no botao. */
            fyd_bot_janela_aberta = 1;
            str_copy(fyd_bot_canal_msg, "canal Neuralese pronto - Testar canal",
                     sizeof(fyd_bot_canal_msg));
            str_copy(fyd_bot_ultimo_evento, "Neuralese aberta pelo menu",
                     sizeof(fyd_bot_ultimo_evento));
            return 1;
        case START_MENU_ACAO_PYTHON:
            fyd_bot_janela_aberta = 1;
            { static char saida[512];
              extern int fyd_python_leve_demo(char*, size_t);
              if (fyd_python_leve_demo(saida, sizeof(saida)) == 0)
                  str_copy(fyd_bot_canal_msg,
                           "Python leve OK: print/variavel/soma (CPython na camada de sistema)",
                           sizeof(fyd_bot_canal_msg));
              else
                  str_copy(fyd_bot_canal_msg, "Python leve: falha no demo",
                           sizeof(fyd_bot_canal_msg)); }
            str_copy(fyd_bot_ultimo_evento, "Python aberto pelo menu",
                     sizeof(fyd_bot_ultimo_evento));
            return 1;
        case START_MENU_ACAO_OFFICE_QT:
            fyd_bot_janela_aberta = 1;
            str_copy(fyd_bot_canal_msg,
                     "Office C++/Qt: registrado, runtime Qt na camada de sistema",
                     sizeof(fyd_bot_canal_msg));
            str_copy(fyd_bot_ultimo_evento,
                     "Office (C++/Qt) aguardando camada de sistema",
                     sizeof(fyd_bot_ultimo_evento));
            return 1;
        case START_MENU_ACAO_CONVERSOR: app_conversor.abrir(); return 1;
        case START_MENU_ACAO_ASM_STUDIO: app_asm_studio.abrir(); return 1;
        case START_MENU_ACAO_CAM: { extern void fyd_uvc_escanear(void); fyd_uvc_escanear(); } app_cam.abrir(); return 1;
        case START_MENU_ACAO_CAPTURE: app_capture.abrir(); return 1;
        case START_MENU_ACAO_MONITOR: app_monitor.abrir(); return 1;
        case START_MENU_ACAO_IMAGEM: app_imagem.abrir(); return 1;
        case START_MENU_ACAO_PAINT: app_paint.abrir(); return 1;
        case START_MENU_ACAO_LIXEIRA: app_lixeira.abrir(); return 1;
        case START_MENU_ACAO_WRITER: app_writer.abrir(); return 1;
        case START_MENU_ACAO_CALC_OFFICE: app_calc.abrir(); return 1;
        case START_MENU_ACAO_SLIDE: app_slide.abrir(); return 1;
        case START_MENU_ACAO_FYDB:
            *modo_janela = MODO_JANELA_SISTEMA; *janela_aberta = 1;
            fyd_bot_janela_aberta = 1;
            str_copy(fyd_bot_ultimo_evento, "fydb: ver estado nesta janela", sizeof(fyd_bot_ultimo_evento));
            return 1;
        case START_MENU_ACAO_AUDITORIA:
            fyd_bot_janela_aberta = 1;
            str_copy(fyd_bot_ultimo_evento, "auditoria: contagem nesta janela", sizeof(fyd_bot_ultimo_evento));
            return 1;
        case START_MENU_ACAO_COMMANDAS:
        case START_MENU_ACAO_WIFI:
            if (acao == START_MENU_ACAO_WIFI) { wifi_popup_aberto = 0; wifi_popup_alternar(); return 1; }
            *out_retorno_desktop = 0;
            return 1;
        case START_MENU_ACAO_NENHUMA:
        default:
            return 0;
    }
}

/* Clique numa janela de aplicativo: X fecha, barra de titulo arrasta,
   resto vai para o aplicativo. botoes_titulo = largura reservada aos
   botoes [_][+][X] (72) ou so [X] (28). Retorna 1 se o clique foi dela. */
static int fyd_clique_app(FydelisApp *ap, int visivel, int botoes_titulo,
                          int mx, int my) {
    if (!ap->aberta || !visivel) return 0;
    if (!ponto_no_retangulo(mx, my, ap->x, ap->y, ap->w, ap->h)) return 0;
    int rel_x = mx - ap->x, rel_y = my - ap->y;
    if (rel_x >= ap->w - 24 && rel_x < ap->w - 4 && rel_y >= 3 && rel_y < 24) {
        ap->aberta = 0; fyd_arraste_cancelar();
        if (ap == &app_cam) fyd_uvc_parar("janela da camera fechada");
    } else if (rel_y < 28 && rel_x < ap->w - botoes_titulo && ap->w < 4000) {
        fyd_arraste_iniciar(&ap->x, &ap->y, ap->w, ap->h, mx, my);
    } else if (ap->on_click) {
        ap->on_click(rel_x, rel_y);
    }
    return 1;
}

/* ================= menu de contexto (clique direito) =================
   Itens somente reais, em portugues. Fecha com Esc ou clique fora. */
enum {
    FYD_CTX_NENHUMA = 0, FYD_CTX_EXPLORER, FYD_CTX_APPS, FYD_CTX_WEB,
    FYD_CTX_LIXEIRA, FYD_CTX_PAINEL, FYD_CTX_BOT, FYD_CTX_FUNDO,
    FYD_CTX_ATUALIZAR, FYD_CTX_FECHAR_APP, FYD_CTX_MINIMIZAR_APP,
    FYD_CTX_ABRIR_ITEM, FYD_CTX_ENVIAR_LIXEIRA, FYD_CTX_FECHAR_BOT,
    FYD_CTX_PAUSAR_BOT, FYD_CTX_FECHAR_PRINCIPAL, FYD_CTX_FECHAR_PAINEL,
    FYD_CTX_CONFIG
};
static int fyd_ctx_aberto = 0;
static int fyd_ctx_x = 0, fyd_ctx_y = 0, fyd_ctx_n = 0;
static const char *fyd_ctx_rotulos[8];
static int fyd_ctx_acoes[8];
static FydelisApp *fyd_ctx_app = 0;
#define FYD_CTX_W 248
#define FYD_CTX_ITEM_H 26
static void fyd_ctx_item(const char *rotulo, int acao) {
    if (fyd_ctx_n >= 8) return;
    fyd_ctx_rotulos[fyd_ctx_n] = rotulo;
    fyd_ctx_acoes[fyd_ctx_n] = acao;
    fyd_ctx_n++;
}
static void fyd_ctx_abrir(int mx, int my, int L, int taskbar_y) {
    fyd_ctx_n = 0; fyd_ctx_app = 0;
    /* alvo na ordem visual: bot, explorer(arquivo), apps, painel, principal */
    int bx, by, bw2, bh2, bby, bbw;
    fyd_bot_geometria(L, taskbar_y, &bx, &by, &bw2, &bh2, &bby, &bbw);
    if (fyd_bot_janela_aberta && ponto_no_retangulo(mx, my, bx, by, bw2, bh2)) {
        fyd_ctx_item(fyd_bot_pausado ? "Retomar monitor" : "Pausar monitor", FYD_CTX_PAUSAR_BOT);
        fyd_ctx_item("Fechar fydelisbot", FYD_CTX_FECHAR_BOT);
    } else if (app_explorer.aberta && !explorer_esta_minimizado() &&
               ponto_no_retangulo(mx, my, app_explorer.x, app_explorer.y,
                                  app_explorer.w, app_explorer.h) &&
               my - app_explorer.y >= 64) {
        fyd_ctx_app = &app_explorer;
        fyd_ctx_item("Abrir item selecionado", FYD_CTX_ABRIR_ITEM);
        fyd_ctx_item("Enviar selecionado p/ lixeira", FYD_CTX_ENVIAR_LIXEIRA);
        fyd_ctx_item("Abrir Lixeira", FYD_CTX_LIXEIRA);
        fyd_ctx_item("Fechar FydelisExplorer", FYD_CTX_FECHAR_APP);
    } else {
        FydelisApp *ordem[16] = { &app_writer, &app_calc, &app_slide,
            &app_paint, &app_imagem, &app_monitor,
            &app_capture, &app_cam, &app_asm_studio, &app_conversor,
            &app_lixeira, &app_notepad, &app_browser, &app_explorer,
            &app_visualizador_logs, &app_calculadora };
        for (int i = 0; i < 16 && !fyd_ctx_app; i++) {
            FydelisApp *ap = ordem[i];
            int vis = ap->aberta;
            if (ap == &app_notepad) vis = vis && !notepad_esta_minimizado();
            if (ap == &app_browser) vis = vis && !browser_esta_minimizado();
            if (ap == &app_explorer) vis = vis && !explorer_esta_minimizado();
            if (vis && ponto_no_retangulo(mx, my, ap->x, ap->y, ap->w, ap->h))
                fyd_ctx_app = ap;
        }
        if (fyd_ctx_app) {
            if (fyd_ctx_app == &app_browser || fyd_ctx_app == &app_explorer ||
                fyd_ctx_app == &app_notepad)
                fyd_ctx_item("Minimizar janela", FYD_CTX_MINIMIZAR_APP);
            fyd_ctx_item("Abrir Lixeira", FYD_CTX_LIXEIRA);
            fyd_ctx_item("Fechar janela", FYD_CTX_FECHAR_APP);
        }
    }
    if (!fyd_ctx_n) { /* desktop livre */
        fyd_ctx_item("Abrir FydelisExplorer", FYD_CTX_EXPLORER);
        fyd_ctx_item("Aplicativos", FYD_CTX_APPS);
        fyd_ctx_item("Fydelis-Web (internet)", FYD_CTX_WEB);
        fyd_ctx_item("Lixeira", FYD_CTX_LIXEIRA);
        fyd_ctx_item("Trocar imagem de fundo", FYD_CTX_FUNDO);
        fyd_ctx_item("Painel de Controle", FYD_CTX_PAINEL);
        fyd_ctx_item("fydelisbot", FYD_CTX_BOT);
        fyd_ctx_item("Atualizar desktop", FYD_CTX_ATUALIZAR);
    }
    int h = fyd_ctx_n * FYD_CTX_ITEM_H + 8;
    fyd_ctx_x = clamp_int(mx, 4, L - FYD_CTX_W - 4);
    fyd_ctx_y = clamp_int(my, 36, taskbar_y - h - 4);
    fyd_ctx_aberto = 1;
}
static void fyd_ctx_desenhar(int mx, int my) {
    if (!fyd_ctx_aberto) return;
    int h = fyd_ctx_n * FYD_CTX_ITEM_H + 8;
    gui_retangulo(fyd_ctx_x, fyd_ctx_y, FYD_CTX_W, h, COR_PAINEL_SEC);
    gui_borda(fyd_ctx_x, fyd_ctx_y, FYD_CTX_W, h, COR_CIANO_NEON);
    for (int i = 0; i < fyd_ctx_n; i++) {
        int iy = fyd_ctx_y + 4 + i * FYD_CTX_ITEM_H;
        if (ponto_no_retangulo(mx, my, fyd_ctx_x + 4, iy, FYD_CTX_W - 8, FYD_CTX_ITEM_H))
            gui_retangulo(fyd_ctx_x + 4, iy, FYD_CTX_W - 8, FYD_CTX_ITEM_H, COR_HOVER);
        gui_texto_estilo(fyd_ctx_x + 14, iy + 5, fyd_ctx_rotulos[i],
                         COR_TEXTO_BRANCO, 1);
    }
}
static int fyd_ctx_clique(int mx, int my) {
    if (!fyd_ctx_aberto) return FYD_CTX_NENHUMA;
    int h = fyd_ctx_n * FYD_CTX_ITEM_H + 8;
    fyd_ctx_aberto = 0;
    if (!ponto_no_retangulo(mx, my, fyd_ctx_x, fyd_ctx_y, FYD_CTX_W, h))
        return FYD_CTX_NENHUMA; /* clique fora so fecha */
    int i = (my - fyd_ctx_y - 4) / FYD_CTX_ITEM_H;
    if (i < 0 || i >= fyd_ctx_n) return FYD_CTX_NENHUMA;
    return fyd_ctx_acoes[i];
}

/* ============================================================================
- AREA DE TRABALHO GRAFICA (ORQUESTRADOR DE MODULOS)
- ============================================================================ */
static int exibir_desktop_grafico(int L, int A) {
    char res_buf[48];
    char tmp[16];
    char sessao_topo[36];
    char tz_buf[8];
    int offset_fuso = -3;

    const char *cfg_padrao = fs_ler_config_padrao();
    if (cfg_padrao && fyd_cfg_ler_chave(cfg_padrao, "timezone", tz_buf, sizeof(tz_buf)) == 0) {
        if (tz_buf[0] == '-' && tz_buf[1] >= '0' && tz_buf[1] <= '9') {
            offset_fuso = -(tz_buf[1] - '0');
        } else if (tz_buf[0] >= '0' && tz_buf[0] <= '9') {
            offset_fuso = (tz_buf[0] - '0');
        }
    }

    int taskbar_h = TASKBAR_ALTURA;
    int taskbar_y = A - taskbar_h;

    static PainelControleWin7 painel_controle;
    control_panel_inicializar(&painel_controle);

    int win_w = clamp_int((L * 62) / 100, 460, L - 32);
    int win_h = clamp_int((A * 56) / 100, 280, taskbar_y - 52);
    int win_x = clamp_int((L - win_w) / 2, 16, L - win_w - 16);
    int win_y = clamp_int((A - win_h) / 2 - 16, 40, taskbar_y - win_h - 8);

    int janela_aberta = 1;
    int modo_janela   = MODO_JANELA_SISTEMA;
    fyd_arraste_cancelar();
    fyd_ctx_aberto = 0;

    int menu_aberto = 0;
    StartMenuGeometria menu_geo;
    start_menu_calcular_geometria(L, taskbar_y, &menu_geo);

    int precisa_redesenhar = 1;
    int btn_ant   = 0;
    int btn_ant_dir = 0;
    int hover_ant = -1;

    TelemetriaSistema telemetria;
    desktop_widgets_inicializar(&telemetria, L, A);

    int disco_detectado = telemetria.disco_online;
    int link_rede_ativo = (rede_ler_status_link() != 0);
    int bt_estado       = (int)bt_ler_status();
    int audio_estado    = (int)audio_ler_status();

    fydlog_escrever(LOG_INFO, "Desktop grafico " FYD_VERSAO " iniciado");
    dhcp_cliente_iniciar(); /* rede cabeada pede IP sozinha */
    fyd_bot_evento("login concluido; fydelisbot monitorando", 0);
    fyd_bot_aviso_ativo = 1;  /* uma vez por login, some sozinho */
    fyd_bot_aviso_seg0 = -1;
    if (!disco_detectado) fydlog_escrever(LOG_AVISO, "Disco ATA primario nao respondeu");

    TaskbarDataHora dt_atual;
    ler_rtc_data_hora(&dt_atual);
    int hora_local = ((int)dt_atual.hora + offset_fuso) % 24;
    if (hora_local < 0) hora_local += 24;
    dt_atual.hora = (uint8_t)hora_local;

    uint8_t  min_anterior = dt_atual.min;
    uint64_t ticks_ant    = timer_ler_ticks();
    uint32_t ciclos_poll  = 0;

    str_copy(res_buf, "Video         : ", sizeof(res_buf));
    num_para_str(L, tmp, sizeof(tmp));
    size_t pos = str_len(res_buf);
    if (pos < sizeof(res_buf) - 1) str_copy(res_buf + pos, tmp, sizeof(res_buf) - pos);
    pos = str_len(res_buf);
    if (pos < sizeof(res_buf) - 1) str_copy(res_buf + pos, "x", sizeof(res_buf) - pos);
    num_para_str(A, tmp, sizeof(tmp));
    pos = str_len(res_buf);
    if (pos < sizeof(res_buf) - 1) str_copy(res_buf + pos, tmp, sizeof(res_buf) - pos);
    pos = str_len(res_buf);
    if (pos < sizeof(res_buf) - 1) str_copy(res_buf + pos, " @ 32-bit", sizeof(res_buf) - pos);

    uint64_t tsc_anterior  = ler_tsc();
    uint64_t ciclos_ativos = 0;

    ws_inicializar();

    while (1) {
        int mx, my, mb;
        obter_estado_mouse(&mx, &my, &mb);

        TaskbarEstado tb_estado = {
            .largura_tela = L,
            .altura_tela  = A,
            .menu_aberto  = menu_aberto,
            .janela_principal_aberta = janela_aberta,
            .modo_janela_principal   = modo_janela,
            .link_rede_ativo = link_rede_ativo,
            .disco_detectado = disco_detectado,
            .bt_estado       = bt_estado,
            .audio_estado    = audio_estado,
            .explorer_aberta     = app_explorer.aberta,
            .explorer_minimizada = explorer_esta_minimizado(),
            .browser_aberta      = app_browser.aberta,
            .browser_minimizada  = browser_esta_minimizado(),
            .notepad_aberta      = app_notepad.aberta,
            .notepad_minimizada  = notepad_esta_minimizado(),
            .fydelisbot_estado = fyd_bot_estado_systray(),
            .camera_estado = fyd_uvc_estado()->streaming,
            .mouse_x = mx,
            .mouse_y = my,
            .dt = &dt_atual
        };

        uint64_t ticks_agora = timer_ler_ticks();
        ciclos_poll++;

        if ((ticks_agora - ticks_ant) >= 100 || ciclos_poll >= 250000) {
            ticks_ant   = ticks_agora;
            ciclos_poll = 0;
            /* Estado assincrono (DHCP/DNS/HTTP/fydelisbot) aparece sem
               precisar clicar: redesenha 1x por segundo. */
            precisa_redesenhar = 1;

            ler_rtc_data_hora(&dt_atual);
            hora_local = ((int)dt_atual.hora + offset_fuso) % 24;
            if (hora_local < 0) hora_local += 24;
            dt_atual.hora = (uint8_t)hora_local;

            int novo_link  = (rede_ler_status_link() != 0);
            int novo_bt    = (int)bt_ler_status();
            int novo_audio = (int)audio_ler_status();

            uint64_t tsc_agora = ler_tsc();
            uint64_t delta_tsc = tsc_agora - tsc_anterior;
            tsc_anterior = tsc_agora;

            if (delta_tsc > 0) {
                int pct = clamp_int((int)((ciclos_ativos * 100ULL) / delta_tsc), 2, 100);
                if (pct != telemetria.cpu_uso_pct) {
                    telemetria.cpu_uso_pct = pct;
                    if (!menu_aberto) {
                        cursor_restaurar_fundo();
                        desktop_widgets_desenhar(L, &telemetria);
                        cursor_desenhar_novo();
                    }
                }
            }
            ciclos_ativos = 0;

            fyd_bot_monitor_tick(novo_link, disco_detectado);
            if (fyd_bot_aviso_ativo) {
                int agora_seg = (int)dt_atual.min * 60 + (int)dt_atual.seg;
                if (fyd_bot_aviso_seg0 < 0) fyd_bot_aviso_seg0 = agora_seg;
                int decorrido = agora_seg - fyd_bot_aviso_seg0;
                if (decorrido < 0) decorrido += 3600;
                if (decorrido >= 10) {
                    fyd_bot_aviso_ativo = 0;
                    precisa_redesenhar = 1;
                }
            }
            if (dt_atual.min != min_anterior || novo_link != link_rede_ativo ||
                novo_bt != bt_estado || novo_audio != audio_estado) {
                min_anterior    = dt_atual.min;
                link_rede_ativo = novo_link;
                bt_estado       = novo_bt;
                audio_estado    = novo_audio;
                tb_estado.link_rede_ativo = link_rede_ativo;
                tb_estado.bt_estado       = bt_estado;
                tb_estado.audio_estado    = audio_estado;
                cursor_restaurar_fundo();
                taskbar_systray_desenhar(&tb_estado);
                cursor_desenhar_novo();
            }
        }

        if (menu_aberto && ponto_no_retangulo(mx, my, menu_geo.x, menu_geo.y, menu_geo.w, menu_geo.h)) {
            int hover_atual = (my - menu_geo.y) / 16;
            if (hover_atual != hover_ant) {
                hover_ant = hover_atual;
                cursor_restaurar_fundo();
                start_menu_desenhar(&menu_geo, mx, my);
                cursor_desenhar_novo();
            }
        } else {
            hover_ant = -1;
        }

        if (precisa_redesenhar) {
            uint64_t t_frame_ini = ler_tsc();
            cursor_restaurar_fundo();
            backbuffer_iniciar_frame();

            fydperm_obter_rotulo_sessao(sessao_topo, sizeof(sessao_topo), "Sessao: ");
            { extern int fyd_fundo_desenhar(int, int);
              if (!fyd_fundo_desenhar(L, A))
                  desenhar_background_ata(LBA_BG_DESKTOP, L, A); }
            desktop_top_bar_desenhar(L, "FYDELISTECHOS " FYD_VERSAO_CURTA, sessao_topo);

            /* Atalhos da area de trabalho */
            gpu_desenhar_icone(icone_pasta_fechada, 22, 54, ICONE_TAM, ICONE_TAM);
            gui_texto(48, 56, "Explorer", COR_TEXTO_BRANCO);

            gpu_desenhar_icone(icone_iniciar, 22, 88, ICONE_TAM, ICONE_TAM);
            gui_texto(48, 90, "Aplicativos", COR_CIANO_NEON);

            gpu_desenhar_icone(icone_config, 22, 122, ICONE_TAM, ICONE_TAM);
            gui_texto(48, 124, "Configuracoes", COR_TEXTO_SUAVE);

            gpu_desenhar_icone(icone_ethernet, 22, 156, ICONE_TAM, ICONE_TAM);
            gui_texto(48, 158, "FydelisBrowser", COR_CIANO_NEON);

            gpu_desenhar_icone(icone_disco, 22, 190, ICONE_TAM, ICONE_TAM);
            gui_texto(48, 192, "Lixeira", COR_AMARELO_AVISO);

            desktop_widgets_desenhar(L, &telemetria);

            if (janela_aberta) {
                gui_retangulo(win_x, win_y, win_w, win_h, fyd_arraste.ativo ? COR_CIANO_NEON : COR_ROXO_NEON);
                gui_retangulo(win_x + 2, win_y + 2, win_w - 4, win_h - 4, COR_CARD);
                gui_retangulo(win_x + 2, win_y + 2, win_w - 4, 30, COR_PAINEL);

                const uint32_t *icone_win = icone_sistema;
                const char *titulo_win    = "Painel do Sistema";
                if (modo_janela == MODO_JANELA_APPS) {
                    icone_win  = icone_iniciar;
                    titulo_win = "Central de Aplicativos";
                } else if (modo_janela == MODO_JANELA_CONFIG) {
                    icone_win  = icone_config;
                    titulo_win = "Dispositivos, Rede & Sistema";
                }

                gpu_desenhar_icone(icone_win, win_x + 10, win_y + 7, ICONE_TAM, ICONE_TAM);
                gui_texto_estilo(win_x + 36, win_y + 7, titulo_win, COR_TEXTO_BRANCO, 1);

                int close_x = win_x + win_w - 28;
                int close_y = win_y + 6;
                gui_retangulo(close_x, close_y, 22, 22, COR_VERMELHO_ALERTA);
                gui_texto_estilo(close_x + 6, close_y + 1, "X", COR_TEXTO_BRANCO, 1);

                int cx = win_x + 22;
                int cy = win_y + 46;

                if (modo_janela == MODO_JANELA_SISTEMA) {
                    gui_texto_estilo(cx, cy, "Bem-vindo ao FydelisTechOS " FYD_VERSAO "!", COR_CIANO_NEON, 1);
                    cy += 28;
                    gui_texto_limite(cx, cy, "Arquitetura   : x86_64 Assembly + C Freestanding", COR_TEXTO_SUAVE, win_w - 44);
                    cy += 22;
                    gui_texto(cx, cy, res_buf, COR_TEXTO_SUAVE);
                    cy += 22;
                    gui_texto(cx, cy, "Diretorio CWD : ", COR_TEXTO_SUAVE);
                    gui_texto_limite(cx + 128, cy, diretorio_atual, COR_VERDE_NEON, win_w - 172);
                    cy += 34;
                    gui_retangulo(cx, cy, win_w - 44, 42, COR_INPUT_BG);
                    gui_borda(cx, cy, win_w - 44, 42, COR_BORDA_SUTIL);
                    gui_texto_limite(cx + 12, cy + 11, "Clique no botao [F] para abrir os aplicativos.", COR_ROXO_CLARO, win_w - 68);
                } else if (modo_janela == MODO_JANELA_APPS) {
                    gui_texto_estilo(cx, cy, "Aplicativos instalados em /fyd/apps:", COR_CIANO_NEON, 1);
                    cy += 30;
                    gpu_desenhar_icone(icone_terminal, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, "FydelTerm Shell (CLI Nativo)", COR_VERDE_NEON);
                    cy += 28;
                    gpu_desenhar_icone(icone_arquivo, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, "FydelNotes (Editor de Texto / VFS)", COR_VERDE_NEON);
                    cy += 28;
                    gpu_desenhar_icone(icone_agenda, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, "Agenda & Calendario do Sistema", COR_TEXTO_BRANCO);
                    cy += 28;
                    gpu_desenhar_icone(icone_video, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, "FydelisMedia Player (/fyd/midia)", COR_TEXTO_BRANCO);
                    cy += 28;
                    gpu_desenhar_icone(icone_imagem, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, "Visualizador de Imagens (/fyd/usuario/imagens)", COR_TEXTO_BRANCO);
                } else if (modo_janela == MODO_JANELA_CONFIG) {
                    gui_texto_estilo(cx, cy, "Dispositivos & Hardware (/fyd/config):", COR_CIANO_NEON, 1);
                    cy += 28;
                    gpu_desenhar_icone(icone_ethernet, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, link_rede_ativo ? "Rede Cabeada (E1000): CONECTADA" : "Rede Cabeada (E1000): Aguardando cabo",
                              link_rede_ativo ? COR_VERDE_NEON : COR_TEXTO_SUAVE);
                    cy += 26;
                    gpu_desenhar_icone(icone_wifi, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, "Controlador Wi-Fi: Pronto (/fyd/rede)", COR_TEXTO_BRANCO);
                    cy += 26;
                    gpu_desenhar_icone(icone_bluetooth, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, bt_estado == 2 ? "Bluetooth HCI: Conectado" : (bt_estado == 1 ? "Bluetooth HCI: Ativo" : "Bluetooth HCI: Nao detectado"),
                              bt_estado ? COR_CIANO_NEON : COR_TEXTO_SUAVE);
                    cy += 26;
                    gpu_desenhar_icone(icone_audio, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, audio_estado == 1 ? "Audio (AC97/HDA): Ativo" : (audio_estado == 2 ? "Audio: MUDO" : "Audio: Nao detectado"),        audio_estado == 1 ? COR_VERDE_NEON : (audio_estado == 2 ? COR_VERMELHO_ALERTA : COR_TEXTO_SUAVE));
                    cy += 26;
                    gpu_desenhar_icone(icone_disco, cx, cy - 2, ICONE_TAM, ICONE_TAM);
                    gui_texto(cx + 28, cy, disco_detectado ? "Disco ATA Primario (0x1F0): Online" : "Disco ATA: Offline", disco_detectado ? COR_VERDE_NEON : COR_VERMELHO_ALERTA);
                }
            }

            {   /* nenhuma janela de app fora da tela/taskbar */
                FydelisApp *apps_janela[16] = { &app_calculadora, &app_visualizador_logs,
                                               &app_explorer, &app_browser, &app_notepad,
                                               &app_conversor, &app_asm_studio, &app_cam,
                                               &app_capture, &app_monitor, &app_imagem,
                                               &app_paint, &app_lixeira,
                                               &app_writer, &app_calc, &app_slide };
                for (int ai = 0; ai < 16; ai++) {
                    FydelisApp *ap = apps_janela[ai];
                    if (!ap->aberta) continue;
                    if (ap->w > L - 16) ap->w = L - 16;
                    if (ap->h > taskbar_y - 44) ap->h = taskbar_y - 44;
                    ap->x = clamp_int(ap->x, 4, L - ap->w - 4);
                    ap->y = clamp_int(ap->y, 36, taskbar_y - ap->h - 4);
                }
            }
            if (app_calculadora.aberta && app_calculadora.desenhar)             app_calculadora.desenhar();
            if (app_visualizador_logs.aberta && app_visualizador_logs.desenhar) app_visualizador_logs.desenhar();
            if (app_explorer.aberta && app_explorer.desenhar)                app_explorer.desenhar();
            if (app_browser.aberta && app_browser.desenhar)                  app_browser.desenhar();
            if (app_notepad.aberta && app_notepad.desenhar)                  app_notepad.desenhar();
            for (int ai = 0; ai < 8; ai++)
                if (fyd_apps_novos[ai]->aberta && fyd_apps_novos[ai]->desenhar)
                    fyd_apps_novos[ai]->desenhar();
            if (app_writer.aberta && app_writer.desenhar) app_writer.desenhar();
            if (app_calc.aberta && app_calc.desenhar)     app_calc.desenhar();
            if (app_slide.aberta && app_slide.desenhar)   app_slide.desenhar();
            control_panel_desenhar(&painel_controle);

            tb_estado.menu_aberto = menu_aberto;
            tb_estado.janela_principal_aberta = janela_aberta;
            tb_estado.modo_janela_principal   = modo_janela;
            tb_estado.mouse_x = mx;
            tb_estado.mouse_y = my;
            taskbar_desenhar(&tb_estado);

            if (menu_aberto) {
                char relogio[24]; char hh[8], mm[8];
                if (dt_atual.hora < 10) { hh[0]='0'; num_para_str(dt_atual.hora, hh+1, sizeof(hh)-1); }
                else num_para_str(dt_atual.hora, hh, sizeof(hh));
                num_para_str(dt_atual.min, mm, sizeof(mm));
                str_copy(relogio, hh, sizeof(relogio));
                { size_t q=str_len(relogio); str_copy(relogio+q, ":", sizeof(relogio)-q); }
                { size_t q=str_len(relogio); if (dt_atual.min < 10) str_copy(relogio+q, "0", sizeof(relogio)-q); }
                { size_t q=str_len(relogio); str_copy(relogio+q, mm, sizeof(relogio)-q); }
                const FydSessaoAtiva *sess = auth_sessao_atual();
                start_menu_definir_contexto(sess ? sess->usuario : "",
                    (sess && sess->nivel >= FYD_PERM_ADMIN) ? 1 : 0, relogio);
                start_menu_desenhar(&menu_geo, mx, my);
            }
            { const FydSessaoAtiva *sess2 = auth_sessao_atual();
              fyd_bot_desenhar(L, taskbar_y, telemetria.cpu_uso_pct, link_rede_ativo,
                               sess2 ? sess2->usuario : "-",
                               (sess2 && sess2->nivel >= FYD_PERM_ADMIN) ? 1 : 0); }
            wifi_popup_desenhar();
            eth_popup_desenhar();
            fyd_bot_aviso_desenhar(L, taskbar_y);
            fyd_ctx_desenhar(mx, my);
            fyd_energia_desenhar(L, A);

            backbuffer_apresentar_frame(L, A);
            cursor_desenhar_novo();

            ciclos_ativos += (ler_tsc() - t_frame_ini);
            precisa_redesenhar = 0;
        }

        ws_atualizar_cursor();

        int botao_esq = (mb & 0x01) != 0;
        /* 0x100 = clique esquerdo travado pelo driver na posicao do aperto:
           clique rapido (aperta+solta entre dois quadros) nao se perde. */
        int clique_agora = (botao_esq && !(btn_ant & 0x01)) || (mb & 0x100) != 0;
        btn_ant = mb & 0x07;

        uint32_t dhcp_st_antes = dhcp_ler_status();
        if (dhcp_st_antes == 1 || dhcp_st_antes == 2) {
            dhcp_cliente_processar();
            if (dhcp_ler_status() == 3) {
                const char *ip_atual = rede_ler_ip();
                if (ip_atual && ip_atual[0] != '\0') {
                    str_copy(eth_status_msg, "DHCP Ativo: ", sizeof(eth_status_msg));
                    size_t p = str_len(eth_status_msg);
                    if (p < sizeof(eth_status_msg) - 1) {
                        str_copy(eth_status_msg + p, ip_atual, sizeof(eth_status_msg) - p);
                    }
                    precisa_redesenhar = 1;
                }
            }
        }

        /* rede: DHCP + DNS/HTTP assincrono bombeados no laco do desktop */
        { extern void fyd_internet_tick(void); fyd_internet_tick(); }
        fyd_arraste_atualizar(mx, my, botao_esq, L, taskbar_y, &precisa_redesenhar);

        /* clique direito: menu de contexto (0x200 = travado pelo driver) */
        int clique_dir = ((mb & 0x02) && !(btn_ant_dir & 0x02)) || (mb & 0x200) != 0;
        btn_ant_dir = mb & 0x02;
        if (clique_dir) {
            fyd_ctx_abrir(mx, my, L, taskbar_y);
            menu_aberto = 0; precisa_redesenhar = 1;
        }

        if (clique_agora) {
            if (fyd_energia_clique(L, A, mx, my)) {
                menu_aberto = 0; precisa_redesenhar = 1;
                goto clique_tratado;
            }
            if (fyd_ctx_aberto) {
                int acao_ctx = fyd_ctx_clique(mx, my);
                precisa_redesenhar = 1;
                switch (acao_ctx) {
                    case FYD_CTX_EXPLORER: app_explorer.abrir(); break;
                    case FYD_CTX_APPS: modo_janela = MODO_JANELA_APPS; janela_aberta = 1; break;
                    case FYD_CTX_WEB: app_browser.abrir(); break;
                    case FYD_CTX_LIXEIRA: app_lixeira.abrir(); break;
                    case FYD_CTX_PAINEL: control_panel_abrir(&painel_controle, L, A, taskbar_h); break;
                    case FYD_CTX_FUNDO:
                        control_panel_abrir(&painel_controle, L, A, taskbar_h);
                        painel_controle.aba_ativa = 3; /* Video/fundo */
                        break;
                    case FYD_CTX_BOT: fyd_bot_janela_aberta = 1; break;
                    case FYD_CTX_FECHAR_BOT: fyd_bot_janela_aberta = 0; break;
                    case FYD_CTX_PAUSAR_BOT:
                        fyd_bot_pausado = !fyd_bot_pausado;
                        fyd_bot_evento(fyd_bot_pausado ? "monitor pausado pelo dono" : "monitor retomado", 0);
                        break;
                    case FYD_CTX_FECHAR_APP:
                        if (fyd_ctx_app) fyd_ctx_app->aberta = 0;
                        fyd_arraste_cancelar();
                        break;
                    case FYD_CTX_MINIMIZAR_APP:
                        if (fyd_ctx_app == &app_browser) browser_alternar_minimizar();
                        else if (fyd_ctx_app == &app_explorer) explorer_alternar_minimizar();
                        else if (fyd_ctx_app == &app_notepad) notepad_alternar_minimizar();
                        break;
                    case FYD_CTX_ABRIR_ITEM: { extern void explorer_abrir_selecionado(void);
                        explorer_abrir_selecionado(); } break;
                    case FYD_CTX_ENVIAR_LIXEIRA: { extern void explorer_enviar_lixeira(void);
                        explorer_enviar_lixeira(); } break;
                    default: break; /* atualizar/fora: so redesenha */
                }
                goto clique_tratado;
            }
            if (fyd_bot_clique(L, taskbar_y, mx, my)) { precisa_redesenhar = 1; goto clique_tratado; }
            TaskbarAcao tb_acao = taskbar_processar_clique(&tb_estado, mx, my);

            if (eth_popup_aberto && eth_popup_processar_clique(mx, my)) {
                precisa_redesenhar = 1;
            } else if (wifi_popup_aberto && wifi_popup_processar_clique(mx, my)) {
                precisa_redesenhar = 1;
            } else if (menu_aberto && ponto_no_retangulo(mx, my, menu_geo.x, menu_geo.y, menu_geo.w, menu_geo.h)) {
                StartMenuAcao sm_acao = start_menu_processar_clique(&menu_geo, mx, my);
                int retorno_desktop = -1;
                if (aplicar_acao_menu_iniciar(sm_acao, L, A, taskbar_h, &painel_controle,
                                              &janela_aberta, &modo_janela, &retorno_desktop)) {
                    if (retorno_desktop >= 0) {
                        cursor_restaurar_fundo();
                        return retorno_desktop;
                    }
                    menu_aberto = 0;
                }
                precisa_redesenhar = 1;
            } else if (tb_acao != TASKBAR_ACAO_NENHUMA) {
                switch (tb_acao) {
                    case TASKBAR_ACAO_MENU_INICIAR:
                        menu_aberto = !menu_aberto;
                        if (menu_aberto) start_menu_limpar_busca();
                        break;
                    case TASKBAR_ACAO_JANELA_PRINCIPAL:
                        janela_aberta = !janela_aberta; menu_aberto = 0; break;
                    case TASKBAR_ACAO_APP_EXPLORER:
                        explorer_alternar_minimizar(); fyd_arraste_cancelar(); menu_aberto = 0; break;
                    case TASKBAR_ACAO_APP_BROWSER:
                        browser_alternar_minimizar(); fyd_arraste_cancelar(); menu_aberto = 0; break;
                    case TASKBAR_ACAO_APP_NOTEPAD:
                        notepad_alternar_minimizar(); fyd_arraste_cancelar(); menu_aberto = 0; break;
                    case TASKBAR_ACAO_SYSTRAY_ETH:
                        eth_popup_alternar(); menu_aberto = 0; break;
                    case TASKBAR_ACAO_SYSTRAY_WIFI:
                        eth_popup_aberto = 0; wifi_popup_alternar(); menu_aberto = 0; break;
                    case TASKBAR_ACAO_SYSTRAY_CONFIG:
                        eth_popup_aberto = 0; wifi_popup_aberto = 0;
                        modo_janela = MODO_JANELA_CONFIG; janela_aberta = 1;
                        control_panel_abrir(&painel_controle, L, A, taskbar_h);
                        menu_aberto = 0; break;
                    case TASKBAR_ACAO_FYDELISBOT:
                        fyd_bot_janela_aberta = !fyd_bot_janela_aberta; menu_aberto = 0; break;
                    case TASKBAR_ACAO_ABRIR_TERMINAL:
                        cursor_restaurar_fundo(); return 0;
                    default: break;
                }
                precisa_redesenhar = 1;
            } else if (painel_controle.aberta &&
                       control_panel_processar_clique(&painel_controle, mx, my)) {
                if (painel_controle.travar_solicitado) {
                    painel_controle.travar_solicitado = 0;
                    cursor_restaurar_fundo();
                    return 1;
                }
                if (painel_controle.arrastando) {
                    painel_controle.arrastando = 0;
                    fyd_arraste_iniciar(&painel_controle.x, &painel_controle.y,
                                        painel_controle.w, painel_controle.h, mx, my);
                }
                menu_aberto = 0; precisa_redesenhar = 1;
            } else if (fyd_clique_app(&app_writer, 1, 28, mx, my) ||
                       fyd_clique_app(&app_calc, 1, 28, mx, my) ||
                       fyd_clique_app(&app_slide, 1, 28, mx, my) ||
                       fyd_clique_app(&app_paint, 1, 28, mx, my) ||
                       fyd_clique_app(&app_imagem, 1, 28, mx, my) ||
                       fyd_clique_app(&app_monitor, 1, 28, mx, my) ||
                       fyd_clique_app(&app_capture, 1, 28, mx, my) ||
                       fyd_clique_app(&app_cam, 1, 28, mx, my) ||
                       fyd_clique_app(&app_asm_studio, 1, 28, mx, my) ||
                       fyd_clique_app(&app_conversor, 1, 28, mx, my) ||
                       fyd_clique_app(&app_lixeira, 1, 28, mx, my) ||
                       fyd_clique_app(&app_notepad, !notepad_esta_minimizado(), 72, mx, my) ||
                       fyd_clique_app(&app_browser, !browser_esta_minimizado(), 72, mx, my) ||
                       fyd_clique_app(&app_explorer, !explorer_esta_minimizado(), 72, mx, my) ||
                       fyd_clique_app(&app_visualizador_logs, 1, 28, mx, my) ||
                       fyd_clique_app(&app_calculadora, 1, 28, mx, my)) {
                menu_aberto = 0; precisa_redesenhar = 1;
            } else if (ponto_no_retangulo(mx, my, 22, 54, 150, 24)) {
                app_explorer.abrir(); menu_aberto = 0; precisa_redesenhar = 1;
            } else if (ponto_no_retangulo(mx, my, 22, 88, 170, 24)) {
                modo_janela = MODO_JANELA_APPS; janela_aberta = 1; menu_aberto = 0; precisa_redesenhar = 1;
            } else if (ponto_no_retangulo(mx, my, 22, 122, 190, 24)) {
                modo_janela = MODO_JANELA_CONFIG; janela_aberta = 1;
                control_panel_abrir(&painel_controle, L, A, taskbar_h);
                menu_aberto = 0; precisa_redesenhar = 1;
            } else if (ponto_no_retangulo(mx, my, 22, 156, 200, 24)) {
                app_browser.abrir(); menu_aberto = 0; precisa_redesenhar = 1;
            } else if (ponto_no_retangulo(mx, my, 22, 190, 150, 24)) {
                app_lixeira.abrir(); menu_aberto = 0; precisa_redesenhar = 1;
            } else if (janela_aberta && modo_janela == MODO_JANELA_APPS &&
                       ponto_no_retangulo(mx, my, win_x + 22, win_y + 72, 260, 22)) {
                app_notepad.abrir(); menu_aberto = 0; precisa_redesenhar = 1;
            } else if (janela_aberta &&
                       ponto_no_retangulo(mx, my, win_x, win_y, win_w, win_h)) {
                int close_x = win_x + win_w - 28;
                int close_y = win_y + 6;
                if (ponto_no_retangulo(mx, my, close_x, close_y, 22, 22)) {
                    janela_aberta = 0;
                } else if (my - win_y < 32) {
                    fyd_arraste_iniciar(&win_x, &win_y, win_w, win_h, mx, my);
                }
                menu_aberto = 0; precisa_redesenhar = 1;
            } else if (menu_aberto) {
                menu_aberto = 0; precisa_redesenhar = 1;
            }
        }
        clique_tratado: ;
        if (botao_esq && !fyd_arraste.ativo && !fyd_ctx_aberto) { fyd_paint_arrastar(mx, my, 1); if (app_paint.aberta) precisa_redesenhar = 1; }

        int tecla;
        while ((tecla = ler_tecla_ps2()) != 0) {
            if (fyd_energia_pendente && tecla == 27) {
                fyd_energia_pendente = 0; precisa_redesenhar = 1;
            }
            else if (fyd_energia_pendente && (tecla == '\n' || tecla == '\r')) {
                fyd_energia_executar(L, A); precisa_redesenhar = 1;
            }
            else if (fyd_energia_aviso[0] && tecla == 27) {
                fyd_energia_aviso[0] = 0; precisa_redesenhar = 1;
            }
            else if (tecla == 27 && fyd_ctx_aberto) { fyd_ctx_aberto = 0; precisa_redesenhar = 1; }
            else if (tecla == 0x91) { menu_aberto = !menu_aberto; if (menu_aberto) start_menu_limpar_busca(); precisa_redesenhar = 1; }
            else if (tecla == 0x92) { fyd_bot_janela_aberta = !fyd_bot_janela_aberta; precisa_redesenhar = 1; }
            else if (menu_aberto) {
                int fechar = 0;
                StartMenuAcao sm_acao = start_menu_on_key(tecla, &fechar);
                if (fechar) menu_aberto = 0;
                else if (sm_acao != START_MENU_ACAO_NENHUMA) {
                    int retorno_desktop = -1;
                    if (aplicar_acao_menu_iniciar(sm_acao, L, A, taskbar_h, &painel_controle,
                                                  &janela_aberta, &modo_janela, &retorno_desktop)) {
                        if (retorno_desktop >= 0) { cursor_restaurar_fundo(); return retorno_desktop; }
                        menu_aberto = 0;
                    }
                }
                precisa_redesenhar = 1;
            }
            else if (wifi_popup_aberto) { wifi_popup_on_key(tecla); precisa_redesenhar = 1; }
            else if (eth_popup_aberto) {
                eth_popup_on_key(tecla); precisa_redesenhar = 1;
            } else if (painel_controle.aberta) {
                control_panel_on_key(&painel_controle, tecla); precisa_redesenhar = 1;
            } else if (app_notepad.aberta && !notepad_esta_minimizado()) {
                if (tecla == 27) { app_notepad.aberta = 0; fyd_arraste_cancelar(); }
                else if (app_notepad.on_key) app_notepad.on_key(tecla);
                precisa_redesenhar = 1;
            } else if (app_browser.aberta && !browser_esta_minimizado()) {
                if (tecla == 27) { app_browser.aberta = 0; fyd_arraste_cancelar(); }
                else if (app_browser.on_key) app_browser.on_key(tecla);
                precisa_redesenhar = 1;
            } else if (app_explorer.aberta && !explorer_esta_minimizado()) {
                if (tecla == 27) { app_explorer.aberta = 0; fyd_arraste_cancelar(); }
                else if (app_explorer.on_key) app_explorer.on_key(tecla);
                precisa_redesenhar = 1;
            } else if (app_writer.aberta || app_calc.aberta || app_slide.aberta) {
                FydelisApp *ap = app_slide.aberta ? &app_slide :
                                 app_calc.aberta ? &app_calc : &app_writer;
                if (tecla == 27) { ap->aberta = 0; fyd_arraste_cancelar(); }
                else if (ap->on_key) ap->on_key((char)tecla);
                precisa_redesenhar = 1;
            } else if (app_conversor.aberta || app_asm_studio.aberta) {
                FydelisApp *ap = app_asm_studio.aberta ? &app_asm_studio : &app_conversor;
                if (tecla == 27) ap->aberta = 0;
                else if (ap->on_key) ap->on_key((char)tecla);
                precisa_redesenhar = 1;
            } else if (app_calculadora.aberta) {
                if (tecla == 27) { app_calculadora.aberta = 0; fyd_arraste_cancelar(); }
                else if (app_calculadora.on_key) app_calculadora.on_key(tecla);
                precisa_redesenhar = 1;
            } else if (tecla == 27) {
                cursor_restaurar_fundo();
                return 0;
            }
        }

        //descansar_cpu_hlt();
        pausar_cpu_pause();
    }
}

/* ============================================================================
- PONTO DE ENTRADA CHAMADO PELO KERNEL (kernel_exec_bin)
- ============================================================================ */
int kernel_exec_bin(void) {
    gpu_inicializar();

    if (!fb_base || fb_largura == 0 || fb_altura == 0) {
        return -1;
    }

    int L = 0;
    int A = 0;
    obter_resolucao_atual(&L, &A);

    auth_sistema_inicializar();
    /* Teclado antes do mouse: drena a tecla do menu e forca a
       traducao de scancodes do 8042 (bug V5.2 do login). */
    extern int keyboard_inicializar(void);
    keyboard_inicializar();
    mouse_inicializar();
    ws_inicializar();

    obter_resolucao_atual(&L, &A);
    exibir_splash_carregamento(L, A);

    while (1) {
        obter_resolucao_atual(&L, &A);
        login_screen_executar(L, A);

        obter_resolucao_atual(&L, &A);
        int acao = exibir_desktop_grafico(L, A);
        if (acao == 0) {
            break;
        }
    }

    return 0;
}
