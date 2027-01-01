/* ============================================================================
 * FYDELIS TECH OS — Camada de Autenticação (FYDB + SHA-256 + FydPerm) & Stubs
 * ============================================================================ */

#include <stdint.h>
#include <stddef.h>
#include "menu_principal_data.h"

/* ── Heap / Memória ────────────────────────────────────────────────────── */
extern void *kmalloc(size_t size) __attribute__((weak));
extern void  kfree(void *ptr) __attribute__((weak));

static uint8_t g_stub_heap[1024 * 1024];
static size_t  g_stub_heap_offset = 0;

void *malloc(size_t size) {
    if (kmalloc) return kmalloc(size);
    if (size == 0) return NULL;
    size_t alinhado = (size + 15u) & ~((size_t)15u);
    if (g_stub_heap_offset + alinhado > sizeof(g_stub_heap)) return NULL;
    void *ptr = &g_stub_heap[g_stub_heap_offset];
    g_stub_heap_offset += alinhado;
    return ptr;
}

void free(void *ptr) {
    if (kfree) kfree(ptr);
    (void)ptr;
}

/* ── Externos reais (FS, FydCrypto, FydPerm) ───────────────────────────── */
extern uint64_t fs_existe(const char *caminho);
extern uint64_t fs_criar_pasta(const char *caminho);
extern int64_t  fs_ler_arquivo(const char *caminho, void *buf, uint64_t max_tam);
extern uint64_t salvar_arquivo(const char *caminho, const void *dados, uint64_t tam);

extern int  crypto_compara_constante_tempo(const void *a, const void *b, size_t tam);
extern void crypto_limpa_memoria(void *ptr, size_t tam);



void fyd_zerar_memoria(void*ptr,size_t tam){if(ptr&&tam)crypto_limpa_memoria(ptr,tam);}

/* ── Terminal / Estrutura ───────────────────────────────────────────────── */
int fydelterm_main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    return 0;
}

/* ── Desktop GUI, janela de apps e backbuffer ───────────────────────────── */
void backbuffer_iniciar_frame(void) {
}

void backbuffer_apresentar_frame(void) {
}

char diretorio_atual[256] = "/";

/* app_calculadora, app_visualizador_logs e app_browser sao os aplicativos
   reais (src/user/apps/...), compilados no kernel. Nao voltar com stub
   zerado aqui: era ele que fazia o clique nao abrir nada. */

/* ── Estrutura de pastas carregada no boot ────────────────────────────────
   No boot o sistema carrega/cria a estrutura padrao inteira (sistema +
   usuario) no FAT32 real. Idempotente: pasta/arquivo que ja existe e
   preservado como esta (nunca apaga nem sobrescreve o que e do dono);
   so o que falta e criado. FydExplorer, Lixeira, fundo/JSON e os
   aplicativos enxergam esta mesma arvore /fyd. Autor: Adiel (fyd_). */
static void fyd_serial_txt(const char *txt) {
    /* porta serial direto (mesmo caminho do instalador) */
    for (int i = 0; txt && txt[i]; i++) {
        int espera = 0;
        uint8_t st; do { __asm__ volatile("inb %1,%0" : "=a"(st) : "Nd"((uint16_t)0x3FD)); }
        while ((st & 0x20) == 0 && espera++ < 100000);
        __asm__ volatile("outb %0,%1" :: "a"((uint8_t)txt[i]), "Nd"((uint16_t)0x3F8));
    }
}
static void fyd_serial_num(int valor) {
    char buf[12]; int n = 0;
    if (valor == 0) { fyd_serial_txt("0"); return; }
    while (valor > 0 && n < 11) { buf[n++] = (char)('0' + valor % 10); valor /= 10; }
    while (n > 0) { char c[2] = { buf[--n], 0 }; fyd_serial_txt(c); }
}
static size_t fyd_txt_len(const char *txt) {
    size_t n = 0; while (txt && txt[n]) n++; return n;
}
/* Arquivo padrao: so cria se nao existir (preserva o do dono). */
static int fyd_arquivo_padrao(const char *caminho, const char *conteudo) {
    if (fs_existe(caminho)) return 0; /* preservado */
    return salvar_arquivo(caminho, conteudo, fyd_txt_len(conteudo)) ? 1 : -1;
}
static const char * const fyd_pastas_padrao[] = {
        "/fyd",
        /* sistema */
        "/fyd/sistema", "/fyd/seguranca", "/fyd/config", "/fyd/dados",
        "/fyd/dados/logs", "/fyd/logs", "/fyd/boot", "/fyd/bin",
        "/fyd/lib", "/fyd/apps", "/fyd/terminal", "/fyd/fontes",
        "/fyd/temas", "/fyd/temas/icones", "/fyd/temas/estilos",
        "/fyd/rede", "/fyd/rede/cfg", "/fyd/midia", "/fyd/tmp",
        "/fyd/dev", "/fyd/disco", "/fyd/disco/fyd1", "/fyd/disco/fyd2",
        "/fyd/usb", "/fyd/usb/fydu1", "/fyd/usb/fydu2",
        "/fyd/secure", "/fyd/secure/contas",
        "/fyd/pentest", "/fyd/pentest/relatorios", "/fyd/pentest/capturas",
        /* usuario */
        "/fyd/usuarios", "/fyd/usuario", "/fyd/usuario/documentos",
        "/fyd/usuario/imagens", "/fyd/usuario/musica",
        "/fyd/usuario/downloads", "/fyd/usuario/area_trabalho",
        "/fyd/usuario/projetos",
        /* lixeira (mesma arvore que o app enxerga) */
        "/fyd/lixeira",
        NULL
};
void construir_estrutura_sistema(void) {
    int criadas = 0, preservadas = 0, falhas = 0, total = 0;
    for (int i = 0; fyd_pastas_padrao[i]; i++) {
        total++;
        /* Primeira leitura do disco no boot pode falhar (disco ainda
           acordando): confere duas vezes antes de dizer que falta. */
        if (fs_existe(fyd_pastas_padrao[i]) ||
            fs_existe(fyd_pastas_padrao[i])) preservadas++;
        else if (fs_criar_pasta(fyd_pastas_padrao[i])) {
            criadas++;
            fyd_serial_txt("ESTRUTURA criando ");
            fyd_serial_txt(fyd_pastas_padrao[i]);
            fyd_serial_txt("\n");
        } else falhas++;
    }
    /* Arquivos padrao: criados so se faltarem; existentes intactos. */
    int arq_criados = 0, arq_preservados = 0;
    static const struct { const char *caminho; const char *conteudo; }
    fyd_arquivos[] = {
        { "/fyd/config/sistema.fcfg",
          "#!FYDCFG v1\n# Configuracao nativa FydelisTech OS\n"
          "os_nome=FydelisTech OS\nversao=5.4.2\ntema=roxo_neon\n"
          "timezone=-3\nusuario_padrao=admin\nrede_dhcp=1\n" },
        { "/fyd/config/desktop.json", "{\"fundo\":\"padrao\"}\n" },
        { "/fyd/lixeira/indice.json", "" },
        { NULL, NULL }
    };
    for (int i = 0; fyd_arquivos[i].caminho; i++) {
        int r = fyd_arquivo_padrao(fyd_arquivos[i].caminho,
                                   fyd_arquivos[i].conteudo);
        if (r > 0) arq_criados++; else if (r == 0) arq_preservados++;
        else falhas++;
    }
    {   /* menu .fydmenu padrao no disco (editavel pelo dono depois) */
        int r = fyd_arquivo_padrao("/fyd/config/menu_principal.fydmenu",
                                   g_menu_principal_fydmenu);
        if (r > 0) arq_criados++; else if (r == 0) arq_preservados++;
        else falhas++;
    }
    /* Pasta inicial do usuario (terminal/Explorer partem daqui). */
    { const char *ini = "/fyd/usuario"; size_t i = 0;
      while (ini[i] && i + 1 < sizeof(diretorio_atual)) {
          diretorio_atual[i] = ini[i]; i++;
      }
      diretorio_atual[i] = 0; }
    fyd_serial_txt("ESTRUTURA pastas="); fyd_serial_num(total);
    fyd_serial_txt(" criadas=");         fyd_serial_num(criadas);
    fyd_serial_txt(" preservadas=");     fyd_serial_num(preservadas);
    fyd_serial_txt(" arquivos_criados=");    fyd_serial_num(arq_criados);
    fyd_serial_txt(" arquivos_preservados="); fyd_serial_num(arq_preservados);
    fyd_serial_txt(" falhas=");          fyd_serial_num(falhas);
    fyd_serial_txt("\n");
}

/* Configuracao padrao real (mesma de sistema.fcfg). Antes retornava
   NULL e o parser .fcfg avisava "parametros invalidos" no desktop. */
const char *fs_ler_config_padrao(void) {
    return "#!FYDCFG v1\n"
           "# Configuracao nativa FydelisTech OS\n"
           "os_nome=FydelisTech OS\n"
           "tema=roxo_neon\n"
           "timezone=-3\n"
           "usuario_padrao=admin\n"
           "rede_dhcp=1\n";
}

static void fyd_print_txt(const char *txt) {
    /* print_string do kernel le RSI (e CALL_PRINT_STR poe RDI=RSI) */
    __asm__ volatile("mov %0, %%rsi\n\tcall print_string"
                     :: "r"(txt)
                     : "rax", "rcx", "rdx", "rdi", "rsi", "r8", "r9",
                       "r10", "r11", "memory", "cc");
}
void listar_estrutura(void) {
    /* Mesma arvore carregada no boot, conferida no disco agora. */
    for (int i = 0; fyd_pastas_padrao[i]; i++) {
        fyd_print_txt(fs_existe(fyd_pastas_padrao[i]) ? "  [OK] " : "  [--] ");
        fyd_print_txt(fyd_pastas_padrao[i]);
        fyd_print_txt("\n");
    }
    fyd_print_txt("  arquivos: /fyd/config/sistema.fcfg, desktop.json, "
                  "menu_principal.fydmenu, /fyd/lixeira/indice.json\n");
}

int fs_caminho_existe(const char *caminho) {
    return (int)fs_existe(caminho);
}

int fs_criar_diretorio(const char *caminho) {
    return (int)fs_criar_pasta(caminho);
}
