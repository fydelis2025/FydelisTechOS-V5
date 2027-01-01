/* ============================================================================
 * FYFIRE GUI — Aplicativo de interface do firewall (FydelisTech OS v5.0)
 * Freestanding, sem libc e compatível com -mno-sse -mno-sse2
 * ============================================================================ */

#include <stdint.h>
#include <stddef.h>

#define FYFIRE_GUI_MAX_REGRAS 32
#define FYFIRE_GUI_TAM_NOME   32

typedef enum {
    FYFIRE_ACAO_BLOQUEAR = 0,
    FYFIRE_ACAO_PERMITIR = 1,
    FYFIRE_ACAO_LOG      = 2
} FyFire_Acao;

typedef struct {
    uint32_t    id;
    uint32_t    porta;
    uint8_t     ativa;
    FyFire_Acao acao;
    char        rotulo[FYFIRE_GUI_TAM_NOME];
} FyFire_RegraUI;

typedef struct {
    uint8_t        inicializada;
    uint8_t        escudo_ativo;
    uint32_t       qtd_regras;
    uint64_t       pacotes_bloqueados;
    uint64_t       pacotes_permitidos;
    FyFire_RegraUI regras[FYFIRE_GUI_MAX_REGRAS];
} FyFire_GuiEstado;

static FyFire_GuiEstado g_fyfire_gui;

static void fyfire_gui_zerar(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) {
        p[i] = 0;
    }
}

static void fyfire_gui_copiar_str(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!dst || max_len == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    while (i < max_len - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

int fyfire_gui_iniciar(void) {
    fyfire_gui_zerar(&g_fyfire_gui, sizeof(FyFire_GuiEstado));
    g_fyfire_gui.inicializada = 1;
    g_fyfire_gui.escudo_ativo = 1;
    return 0;
}

int fyfire_gui_alternar_escudo(void) {
    if (!g_fyfire_gui.inicializada) {
        fyfire_gui_iniciar();
    }
    g_fyfire_gui.escudo_ativo = (g_fyfire_gui.escudo_ativo == 0) ? 1 : 0;
    return (int)g_fyfire_gui.escudo_ativo;
}

int fyfire_gui_adicionar_regra(uint32_t porta, FyFire_Acao acao, const char *rotulo) {
    if (!g_fyfire_gui.inicializada) {
        fyfire_gui_iniciar();
    }
    if (g_fyfire_gui.qtd_regras >= FYFIRE_GUI_MAX_REGRAS) {
        return -1;
    }
    uint32_t idx = g_fyfire_gui.qtd_regras;
    FyFire_RegraUI *r = &g_fyfire_gui.regras[idx];
    r->id = idx + 1;
    r->porta = porta;
    r->ativa = 1;
    r->acao = acao;
    fyfire_gui_copiar_str(r->rotulo, rotulo, FYFIRE_GUI_TAM_NOME);
    g_fyfire_gui.qtd_regras++;
    return (int)r->id;
}

void fyfire_gui_registrar_evento(uint8_t bloqueado) {
    if (!g_fyfire_gui.inicializada) {
        fyfire_gui_iniciar();
    }
    if (bloqueado) {
        g_fyfire_gui.pacotes_bloqueados++;
    } else {
        g_fyfire_gui.pacotes_permitidos++;
    }
}

uint32_t fyfire_gui_total_regras(void) {
    return g_fyfire_gui.qtd_regras;
}

void fyfire_gui_renderizar(void) {
    if (!g_fyfire_gui.inicializada) {
        fyfire_gui_iniciar();
    }
}
