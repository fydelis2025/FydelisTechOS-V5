#include "ui/desktop_widgets.h"
#include "core/exec.h"
#include "icones.h"
#include "fontes_ui.h"
#include <stddef.h>
#include <stdint.h>

#define WIDGET_COR_PAINEL       0xFF1E0E3D
#define WIDGET_COR_CARD         0xFF281352
#define WIDGET_COR_INPUT_BG     0xFF160A2E
#define WIDGET_COR_ROXO_NEON    0xFF9D4EDD
#define WIDGET_COR_ROXO_CLARO   0xFFC77DFF
#define WIDGET_COR_CIANO_NEON   0xFF00F5D4
#define WIDGET_COR_VERDE_NEON   0xFF00FF9C
#define WIDGET_COR_VERMELHO     0xFFFF4D6D
#define WIDGET_COR_TEXTO        0xFFF8FAFC
#define WIDGET_COR_SUAVE        0xFFCBD5E1
#define WIDGET_COR_BORDA_SUTIL  0xFF4C2889

extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;
extern uint64_t  detectar_disco(uint64_t numero_disco);
extern uint64_t  obter_tamanho_disco(void);

extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
static void widget_desenhar_texto(int x, int y, const char *str, uint32_t cor) {
    gui_texto(x, y, str, cor);  /* fonte padrao Fydelis UI */
}

static inline uint8_t widget_inb(uint16_t porta) {
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(porta));
    return val;
}

static inline void widget_outb(uint16_t porta, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(porta));
}

static uint8_t widget_ler_cmos(uint8_t reg) {
    widget_outb(0x70, reg);
    return widget_inb(0x71);
}

static size_t widget_str_len(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static void widget_str_copy(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!dst || !src || max_len == 0) return;
    while (i < max_len - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void widget_num_para_str(int valor, char *buf, size_t tam) {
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
    while (i > 0 && j < tam - 1) {
        buf[j++] = tmp[--i];
    }
    buf[j] = '\0';
}

static void widget_obter_cpu_vendor(char *out16) {
    uint32_t eax, ebx, ecx, edx;
    __asm__ volatile ("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0));
    *(uint32_t *)(out16 + 0) = ebx;
    *(uint32_t *)(out16 + 4) = edx;
    *(uint32_t *)(out16 + 8) = ecx;
    out16[12] = '\0';
}

static uint32_t widget_detectar_ram_mb(void) {
    uint32_t b64_lo = widget_ler_cmos(0x34);
    uint32_t b64_hi = widget_ler_cmos(0x35);
    uint32_t blocos_64k = (b64_hi << 8) | b64_lo;

    if (blocos_64k > 0) {
        return 16 + ((blocos_64k * 64) / 1024);
    }

    uint32_t kb_lo = widget_ler_cmos(0x30);
    uint32_t kb_hi = widget_ler_cmos(0x31);
    uint32_t ext_kb = (kb_hi << 8) | kb_lo;
    return 1 + (ext_kb / 1024);
}

void desktop_widgets_inicializar(TelemetriaSistema *tel, int largura_tela, int altura_tela) {
    if (!tel) return;

    widget_obter_cpu_vendor(tel->cpu_vendor);
    tel->cpu_uso_pct = 4;

    tel->ram_total_mb = widget_detectar_ram_mb();
    if (tel->ram_total_mb < 32) tel->ram_total_mb = 128;

    uint32_t fb_mb = 0;
    if (largura_tela > 0 && altura_tela > 0) {
        fb_mb = (uint32_t)(((uint64_t)largura_tela * (uint64_t)altura_tela * 4ULL) / (1024ULL * 1024ULL));
    }
    tel->ram_usada_mb = 12 + fb_mb;
    if (tel->ram_usada_mb > tel->ram_total_mb) {
        tel->ram_usada_mb = tel->ram_total_mb / 2;
    }

    tel->disco_online = (detectar_disco(0) != 0);
    if (tel->disco_online) {
        uint64_t setores = obter_tamanho_disco();
        tel->disco_total_mb = (uint32_t)(setores / 2048ULL);
    } else {
        tel->disco_total_mb = 0;
    }
}

static void widget_desenhar_barra(int x, int y, int w, int h, int pct, uint32_t cor_fill) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    gui_retangulo(x, y, w, h, WIDGET_COR_BORDA_SUTIL);
    gui_retangulo(x + 1, y + 1, w - 2, h - 2, WIDGET_COR_INPUT_BG);

    int fill_w = ((w - 2) * pct) / 100;
    if (fill_w > 0) {
        gui_retangulo(x + 1, y + 1, fill_w, h - 2, cor_fill);
    }
}

void desktop_widgets_desenhar(int largura_tela, const TelemetriaSistema *tel) {
    if (!tel || largura_tela <= 0) return;

    int w_larg = 300;
    int w_alt  = 240;
    int wx     = largura_tela - w_larg - 14;
    int wy     = 48;
    if (wx < 8) wx = 8;

    char linha[48];
    char num[16];
    size_t p;

    gui_retangulo(wx, wy, w_larg, w_alt, WIDGET_COR_ROXO_NEON);
    gui_retangulo(wx + 1, wy + 1, w_larg - 2, w_alt - 2, WIDGET_COR_PAINEL);
    gui_retangulo(wx + 1, wy + 1, w_larg - 2, 24, WIDGET_COR_CARD);
    widget_desenhar_texto(wx + 12, wy + 5, "MONITOR DE HARDWARE", WIDGET_COR_CIANO_NEON);

    int cx = wx + 12;
    int cy = wy + 34;
    int bar_w = w_larg - 24;

    /* CPU */
    gpu_desenhar_icone(icone_sistema, cx, cy - 2, ICONE_TAM, ICONE_TAM);
    widget_str_copy(linha, "CPU: ", sizeof(linha));
    p = widget_str_len(linha);
    widget_str_copy(linha + p, tel->cpu_vendor, sizeof(linha) - p);
    gui_texto_limite(cx + 26, cy, linha, WIDGET_COR_TEXTO, w_larg - 96);

    widget_num_para_str(tel->cpu_uso_pct, num, sizeof(num));
    p = widget_str_len(num);
    num[p] = '%';
    num[p + 1] = '\0';
    widget_desenhar_texto(wx + w_larg - 12 - gui_texto_largura(num), cy, num, WIDGET_COR_CIANO_NEON);

    cy += 22;
    widget_desenhar_barra(cx, cy, bar_w, 12, tel->cpu_uso_pct, WIDGET_COR_CIANO_NEON);
    cy += 24;

    /* RAM */
    gpu_desenhar_icone(icone_agenda, cx, cy - 2, ICONE_TAM, ICONE_TAM);
    widget_str_copy(linha, "RAM: ", sizeof(linha));
    widget_num_para_str((int)tel->ram_usada_mb, num, sizeof(num));
    p = widget_str_len(linha);
    widget_str_copy(linha + p, num, sizeof(linha) - p);
    p = widget_str_len(linha);
    widget_str_copy(linha + p, "/", sizeof(linha) - p);
    widget_num_para_str((int)tel->ram_total_mb, num, sizeof(num));
    p = widget_str_len(linha);
    widget_str_copy(linha + p, num, sizeof(linha) - p);
    p = widget_str_len(linha);
    widget_str_copy(linha + p, " MB", sizeof(linha) - p);
    widget_desenhar_texto(cx + 26, cy, linha, WIDGET_COR_TEXTO);

    int ram_pct = (tel->ram_total_mb > 0)
        ? (int)((tel->ram_usada_mb * 100U) / tel->ram_total_mb)
        : 0;
    cy += 22;
    widget_desenhar_barra(cx, cy, bar_w, 12, ram_pct, WIDGET_COR_VERDE_NEON);
    cy += 24;

    /* Disco */
    gpu_desenhar_icone(icone_disco, cx, cy - 2, ICONE_TAM, ICONE_TAM);
    if (tel->disco_online) {
        widget_str_copy(linha, "DISCO: ", sizeof(linha));
        widget_num_para_str((int)tel->disco_total_mb, num, sizeof(num));
        p = widget_str_len(linha);
        widget_str_copy(linha + p, num, sizeof(linha) - p);
        p = widget_str_len(linha);
        widget_str_copy(linha + p, " MB Total", sizeof(linha) - p);
        widget_desenhar_texto(cx + 26, cy, linha, WIDGET_COR_TEXTO);
    } else {
        widget_desenhar_texto(cx + 26, cy, "DISCO: Nao detectado", WIDGET_COR_VERMELHO);
    }

    cy += 22;
    widget_desenhar_barra(cx, cy, bar_w, 12, tel->disco_online ? 100 : 0, WIDGET_COR_ROXO_CLARO);
    cy += 18;
    gui_texto_limite(cx, cy, tel->disco_online ? "ATA Primary Master (0x1F0) OK" : "Verifique imagem .vdi/.img",
                          WIDGET_COR_SUAVE, w_larg - 24);
    cy += 22;
    /* Tela detectada automaticamente no boot (EDID/GOP/maior modo) */
    {
        extern uint32_t fb_largura, fb_altura, fb_origem_tela;
        const char *origem = fb_origem_tela == 1 ? "nativa (EDID)" :
                             fb_origem_tela == 4 ? "automatica (GOP)" :
                             fb_origem_tela == 2 ? "automatica" :
                             fb_origem_tela == 3 ? "modo seguro" : "sem deteccao";
        widget_str_copy(linha, "TELA: ", sizeof(linha));
        p = widget_str_len(linha);
        widget_num_para_str((int)fb_largura, num, sizeof(num));
        widget_str_copy(linha + p, num, sizeof(linha) - p);
        p = widget_str_len(linha);
        widget_str_copy(linha + p, "x", sizeof(linha) - p);
        p = widget_str_len(linha);
        widget_num_para_str((int)fb_altura, num, sizeof(num));
        widget_str_copy(linha + p, num, sizeof(linha) - p);
        p = widget_str_len(linha);
        widget_str_copy(linha + p, " ", sizeof(linha) - p);
        p = widget_str_len(linha);
        widget_str_copy(linha + p, origem, sizeof(linha) - p);
        gui_texto_limite(cx, cy, linha, WIDGET_COR_CIANO_NEON, w_larg - 24);
    }
}
