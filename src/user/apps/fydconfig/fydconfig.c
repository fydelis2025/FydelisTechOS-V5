/* ============================================================================
 * FYDCONFIG — Aplicativo de configuração do sistema (FydelisTech OS v5.0)
 * Freestanding, sem libc e compatível com -mno-sse -mno-sse2
 * ============================================================================ */

#include <stdint.h>
#include <stddef.h>

#define FYDCONFIG_MAX_CHAVES 32
#define FYDCONFIG_TAM_CHAVE  32
#define FYDCONFIG_TAM_VALOR  64

typedef struct {
    uint8_t ocupado;
    char    chave[FYDCONFIG_TAM_CHAVE];
    char    valor[FYDCONFIG_TAM_VALOR];
} FyDConfig_Entrada;

typedef struct {
    uint8_t           inicializado;
    uint8_t           alterado;
    uint32_t          tema_id;
    uint32_t          idioma_id;
    FyDConfig_Entrada entradas[FYDCONFIG_MAX_CHAVES];
} FyDConfig_Estado;

static FyDConfig_Estado g_fydconfig;

static void fydconfig_zerar(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) {
        p[i] = 0;
    }
}

static int fydconfig_str_igual(const char *a, const char *b) {
    size_t i = 0;
    if (!a || !b) return 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return (a[i] == '\0' && b[i] == '\0');
}

static void fydconfig_copiar_str(char *dst, const char *src, size_t max_len) {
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

int fydconfig_iniciar(void) {
    fydconfig_zerar(&g_fydconfig, sizeof(FyDConfig_Estado));
    g_fydconfig.inicializado = 1;
    g_fydconfig.tema_id = 1;
    g_fydconfig.idioma_id = 1;
    return 0;
}

int fydconfig_definir(const char *chave, const char *valor) {
    if (!chave) return -1;
    if (!g_fydconfig.inicializado) {
        fydconfig_iniciar();
    }

    int livre_idx = -1;
    for (int i = 0; i < FYDCONFIG_MAX_CHAVES; i++) {
        if (g_fydconfig.entradas[i].ocupado) {
            if (fydconfig_str_igual(g_fydconfig.entradas[i].chave, chave)) {
                fydconfig_copiar_str(g_fydconfig.entradas[i].valor, valor, FYDCONFIG_TAM_VALOR);
                g_fydconfig.alterado = 1;
                return 0;
            }
        } else if (livre_idx < 0) {
            livre_idx = i;
        }
    }

    if (livre_idx < 0) {
        return -1;
    }

    g_fydconfig.entradas[livre_idx].ocupado = 1;
    fydconfig_copiar_str(g_fydconfig.entradas[livre_idx].chave, chave, FYDCONFIG_TAM_CHAVE);
    fydconfig_copiar_str(g_fydconfig.entradas[livre_idx].valor, valor, FYDCONFIG_TAM_VALOR);
    g_fydconfig.alterado = 1;
    return 0;
}

const char *fydconfig_obter(const char *chave) {
    if (!chave || !g_fydconfig.inicializado) return NULL;
    for (int i = 0; i < FYDCONFIG_MAX_CHAVES; i++) {
        if (g_fydconfig.entradas[i].ocupado &&
            fydconfig_str_igual(g_fydconfig.entradas[i].chave, chave)) {
            return g_fydconfig.entradas[i].valor;
        }
    }
    return NULL;
}

int fydconfig_salvar(void) {
    if (!g_fydconfig.inicializado) {
        fydconfig_iniciar();
    }
    g_fydconfig.alterado = 0;
    return 0;
}

void fydconfig_abrir_painel(void) {
    if (!g_fydconfig.inicializado) {
        fydconfig_iniciar();
    }
}
