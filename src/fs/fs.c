#include "menu_principal_data.h"
#include <stdint.h>
#include <stddef.h>

#define FS_MAX_DIRETORIOS 64

/* Simbolos externos do kernel, drivers de disco/FAT32 e console */
extern void print_string(const char *s);
extern void print_newline(void);
extern void print_char(char c);

extern uint64_t inicializar_disco(void);
extern uint64_t fs_inicializar(void);
extern uint64_t fs_existe(const char *caminho);
extern uint64_t fs_criar_pasta(const char *caminho);
extern int64_t  fs_ler_arquivo(const char *caminho, void *buf, uint64_t max_tam);
extern uint64_t salvar_arquivo(const char *caminho, const void *dados, uint64_t tam);
extern void     fs_definir_caminho_atual(const char *caminho);

/* ============================================================================
 * ARVORE DE DIRETORIOS E CONFIGURACAO REAL (/fyd)
 * ============================================================================ */
static const char * const g_lista_pastas[] = {
    "/fyd", "/fyd/tmp", "/fyd/dev",
    "/fyd/disco", "/fyd/disco/fyd1", "/fyd/disco/fyd2",
    "/fyd/usb", "/fyd/usb/fydu1", "/fyd/usb/fydu2",
    "/fyd/midia", "/fyd/rede",
    "/fyd/bin", "/fyd/lib", "/fyd/apps", "/fyd/terminal",
    "/fyd/boot", "/fyd/config",
    "/fyd/fontes", "/fyd/fontes",
    "/fyd/seguranca", "/fyd/seguranca",
    "/fyd/usuario", "/fyd/usuario/documentos", "/fyd/usuario/imagens",
    "/fyd/usuario/musica", "/fyd/usuario/downloads",
    "/fyd/usuario/area_trabalho", "/fyd/usuario/projetos",
    "/fyd/secure", "/fyd/secure/contas", "/fyd/dados", "/fyd/dados/logs",
    "/fyd/temas", "/fyd/temas/icones", "/fyd/temas/estilos",
    "/fyd/rede/cfg", "/fyd/pentest",
    "/fyd/pentest/relatorios", "/fyd/pentest/capturas",
    "/fyd/sistema", "/fyd/logs", "/fyd/usuarios", "/fyd/lixeira",
    NULL
};

static const char g_conteudo_sistema_fcfg[] =
    "#!FYDCFG v1\n"
    "# Configuracao nativa FydelisTech OS\n"
    "os_nome=FydelisTech OS\n"
    "versao=5.4.2\n"
    "tema=roxo_neon\n"
    "timezone=-3\n"
    "usuario_padrao=admin\n"
    "rede_dhcp=1\n";

static const char *g_tabela_diretorios[FS_MAX_DIRETORIOS];
static uint64_t    g_total_diretorios = 0;
char               diretorio_atual[128];
static char        g_buffer_sistema_fcfg[512];
static uint64_t    g_tam_sistema_fcfg = 0;
static uint8_t     g_fs_disco_ativo = 0;

/* ============================================================================
 * HELPERS INTERNOS FREESTANDING
 * ============================================================================ */
static size_t fs_c_strlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static void fs_c_strcpy(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!dst || !src || max_len == 0) return;
    while (i < max_len - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int fs_c_streq(const char *a, const char *b) {
    size_t i = 0;
    if (!a || !b) return 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return (a[i] == '\0' && b[i] == '\0');
}

static void fs_registrar_indice_ram(const char *caminho) {
    if (!caminho) return;
    for (uint64_t i = 0; i < g_total_diretorios; i++) {
        if (fs_c_streq(g_tabela_diretorios[i], caminho)) {
            return;
        }
    }
    if (g_total_diretorios < FS_MAX_DIRETORIOS) {
        g_tabela_diretorios[g_total_diretorios++] = caminho;
    }
}

void fs_provisionar_menu_padrao(void) {
    const char *caminho_menu = "/fyd/config/menu_principal.fydmenu";
    size_t tam_menu = fs_c_strlen(g_menu_principal_fydmenu);
    if (tam_menu == 0) return;

    if (g_fs_disco_ativo == 1 && fs_existe(caminho_menu) != 0) {
        return;
    }

    if (g_fs_disco_ativo == 1) {
        salvar_arquivo(caminho_menu, g_menu_principal_fydmenu, tam_menu);
    }
}

/* ============================================================================
 * API EXPORTADA (COMPATIVEL COM estrutura.asm E MODULOS C)
 * ============================================================================ */
void construir_estrutura_sistema(void) {
    print_string("[*] Montando arvore de diretorios real (/fyd) no FAT32...\n");

    inicializar_disco();
    uint64_t ativo = fs_inicializar();
    g_fs_disco_ativo = (ativo != 0) ? 1 : 0;

    if (!g_fs_disco_ativo) {
        print_string("[!] Volume FAT32 ausente: operando em cache temporario RAM.\n");
    }

    for (size_t i = 0; g_lista_pastas[i] != NULL; i++) {
        const char *pasta = g_lista_pastas[i];
        fs_registrar_indice_ram(pasta);

        if (g_fs_disco_ativo) {
            if (fs_existe(pasta) != 0) {
                print_string("  [OK] ");
                print_string(pasta);
                print_string(" (no disco)\n");
            } else if (fs_criar_pasta(pasta) != 0) {
                print_string("  [OK] ");
                print_string(pasta);
                print_newline();
            } else {
                print_string("  [ERRO] Falha ao gravar: ");
                print_string(pasta);
                print_newline();
            }
        }
    }

    const char *arq_fcfg = "/fyd/config/sistema.fcfg";
    fs_registrar_indice_ram(arq_fcfg);

    size_t tam_padrao = fs_c_strlen(g_conteudo_sistema_fcfg);
    int carregou_disco = 0;

    if (g_fs_disco_ativo) {
        if (fs_existe(arq_fcfg) == 0) {
            if (salvar_arquivo(arq_fcfg, g_conteudo_sistema_fcfg, tam_padrao) != 0) {
                fs_c_strcpy(g_buffer_sistema_fcfg, g_conteudo_sistema_fcfg, sizeof(g_buffer_sistema_fcfg));
                g_tam_sistema_fcfg = tam_padrao;
                carregou_disco = 1;
                print_string("[OK] /fyd/config/sistema.fcfg gravado no disco FAT32!\n");
            }
        } else {
            int64_t lidos = fs_ler_arquivo(arq_fcfg, g_buffer_sistema_fcfg, sizeof(g_buffer_sistema_fcfg) - 1);
            if (lidos >= 0) {
                g_buffer_sistema_fcfg[lidos] = '\0';
                g_tam_sistema_fcfg = (uint64_t)lidos;
                carregou_disco = 1;
                print_string("[OK] /fyd/config/sistema.fcfg carregado do disco FAT32!\n");
            }
        }
    }

    if (!carregou_disco && g_tam_sistema_fcfg == 0) {
        fs_c_strcpy(g_buffer_sistema_fcfg, g_conteudo_sistema_fcfg, sizeof(g_buffer_sistema_fcfg));
        g_tam_sistema_fcfg = tam_padrao;
    }

    fs_provisionar_menu_padrao();

    fs_c_strcpy(diretorio_atual, "/fyd/usuario", sizeof(diretorio_atual));
    if (g_fs_disco_ativo) {
        fs_definir_caminho_atual("/fyd/usuario");
    }

    print_string("[OK] Estrutura /fyd pronta! CWD inicial: /fyd/usuario\n");
}

const char *fs_ler_config_padrao(void) {
    if (g_fs_disco_ativo) {
        int64_t lidos = fs_ler_arquivo("/fyd/config/sistema.fcfg",
                                         g_buffer_sistema_fcfg,
                                         sizeof(g_buffer_sistema_fcfg) - 1);
        if (lidos >= 0) {
            g_buffer_sistema_fcfg[lidos] = '\0';
            g_tam_sistema_fcfg = (uint64_t)lidos;
        }
    }
    return g_buffer_sistema_fcfg;
}

uint64_t fs_tamanho_config_padrao(void) {
    return g_tam_sistema_fcfg;
}

uint64_t fs_caminho_existe(const char *caminho) {
    if (!caminho) return 0;
    if (g_fs_disco_ativo && fs_existe(caminho) != 0) {
        return 1;
    }
    for (uint64_t i = 0; i < g_total_diretorios; i++) {
        if (fs_c_streq(g_tabela_diretorios[i], caminho)) {
            return 1;
        }
    }
    return 0;
}

uint64_t fs_criar_diretorio(const char *caminho) {
    if (!caminho) return 0;
    if (g_fs_disco_ativo && fs_criar_pasta(caminho) == 0) {
        return 0;
    }
    fs_registrar_indice_ram(caminho);
    return 1;
}

const char **fs_obter_lista_pastas(void) {
    return g_tabela_diretorios;
}

uint64_t fs_total_pastas(void) {
    return g_total_diretorios;
}

void listar_estrutura(void) {
    print_newline();
    print_string("ESTRUTURA DE DIRETORIOS DO SISTEMA (/fyd)\n");
    print_string("-----------------------------------------\n");

    for (uint64_t i = 0; i < g_total_diretorios; i++) {
        const char *caminho = g_tabela_diretorios[i];
        int barras = 0;
        for (size_t k = 0; caminho[k]; k++) {
            if (caminho[k] == '/') barras++;
        }
        for (int b = 1; b < barras; b++) {
            print_string("| ");
        }
        print_string("+- ");
        print_string(caminho);
        print_newline();
    }
}
