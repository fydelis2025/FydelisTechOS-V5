#include "ui/desktop_top_bar.h"
#include "core/exec.h"
#include "fontes_ui.h"
#include <stdint.h>
#include <stddef.h>

#define TOPBAR_ALTURA       32
#define TOPBAR_BORDA_H      2
#define TOPBAR_COR_FUNDO    0xFF1E0E3D
#define TOPBAR_COR_BORDA    0xFF9D4EDD
#define TOPBAR_COR_TITULO   0xFF00F5D4
#define TOPBAR_COR_SESSAO   0xFF00FF9C

extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;

static size_t topbar_str_len(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
static void topbar_desenhar_texto(int x, int y, const char *str, uint32_t cor) {
    gui_texto_titulo(x, y, str, cor);  /* fonte padrao Fydelis UI */
}

void desktop_top_bar_desenhar(int largura_tela, const char *titulo_sistema, const char *rotulo_sessao) {
    if (largura_tela <= 0) return;

    const char *titulo = (titulo_sistema && titulo_sistema[0]) ? titulo_sistema : "FYDELISTECHOS";
    const char *sessao = (rotulo_sessao && rotulo_sessao[0]) ? rotulo_sessao : "Sessao: convidado";

    gui_retangulo(0, 0, largura_tela, TOPBAR_ALTURA, TOPBAR_COR_FUNDO);
    gui_retangulo(0, TOPBAR_ALTURA, largura_tela, TOPBAR_BORDA_H, TOPBAR_COR_BORDA);

    topbar_desenhar_texto(14, 7, titulo, TOPBAR_COR_TITULO);

    int sessao_w = gui_texto_largura(sessao);
    int sessao_x = largura_tela - sessao_w - 16;
    if (sessao_x < 180) sessao_x = 180;
    topbar_desenhar_texto(sessao_x, 7, sessao, TOPBAR_COR_SESSAO);
}
