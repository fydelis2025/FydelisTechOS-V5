#include "ui/start_menu.h"
#include "core/exec.h"
#include "icones.h"
#include "menu_principal_data.h"
#include "fontes_ui.h"
#include "fyd_versao.h"
#include "security/fyd_audit.h"
#include <stdint.h>
#include <stddef.h>

#define SM_COR_FUNDO          0xFF160A2E
#define SM_COR_PAINEL_SUB     0xFF1E0E3D
#define SM_COR_CARD           0xFF281352
#define SM_COR_HOVER          0xFF3B1D75
#define SM_COR_BORDA          0xFF9D4EDD
#define SM_COR_BORDA_SUTIL    0xFF4C2889
#define SM_COR_CIANO          0xFF00F5D4
#define SM_COR_VERDE          0xFF00FF9C
#define SM_COR_ROXO_CLARO     0xFFC77DFF
#define SM_COR_TEXTO          0xFFF8FAFC
#define SM_COR_TEXTO_SUAVE    0xFFCBD5E1
#define SM_COR_VERMELHO       0xFFFF4D6D

#define SM_MAX_CATEGORIAS     8
#define SM_MAX_ITENS          48
#define SM_MAX_STR            32
#define SM_CAMINHO_ARQUIVO    "/fyd/config/menu_principal.fydmenu"
#define SM_BUF_ARQUIVO_TAM    4096

extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;
extern int       fs_ler_arquivo(const char *caminho, char *buf, size_t max_tam);

extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
static void sm_desenhar_texto(int x, int y, const char *str, uint32_t cor) {
    gui_texto(x, y, str, cor);  /* fonte padrao Fydelis UI */
}

typedef struct {
    char             nome[SM_MAX_STR];
    char             subcategoria[SM_MAX_STR];
    char             tipo[12];
    char             alvo[SM_MAX_STR];
    const uint32_t  *icone;
    int              categoria_idx;
    int              so_admin;
    StartMenuAcao    acao;
} FydMenuItem;

typedef struct {
    char             nome[SM_MAX_STR];
    const uint32_t  *icone;
} FydMenuCategoria;

static FydMenuCategoria g_categorias[SM_MAX_CATEGORIAS];
static int              g_total_categorias = 0;

static FydMenuItem      g_itens[SM_MAX_ITENS];
static int              g_total_itens = 0;

static int              g_menu_carregado = 0;
static int              g_categoria_ativa = 0;
/* V5.3: contexto, busca (grupo>subgrupo>app) e foco de teclado */
static char             g_usuario[SM_MAX_STR] = "";
static char             g_relogio[24] = "";
static int              g_eh_admin = 0;
static char             g_busca[24] = "";
static int              g_foco_item = 0;   /* indice na lista visivel */
static int              g_itens_invalidos = 0;
void start_menu_definir_contexto(const char *usuario, int admin, const char *relogio) {
    size_t i = 0; if (usuario) while (i < sizeof(g_usuario)-1 && usuario[i]) { g_usuario[i]=usuario[i]; i++; } g_usuario[i]=0;
    i = 0; if (relogio) while (i < sizeof(g_relogio)-1 && relogio[i]) { g_relogio[i]=relogio[i]; i++; } g_relogio[i]=0;
    g_eh_admin = admin;
}
void start_menu_limpar_busca(void) { g_busca[0]=0; g_foco_item=0; }
int start_menu_itens_invalidos(void) { return g_itens_invalidos; }

static size_t sm_strlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static void sm_strcpy(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!dst || !src || max_len == 0) return;
    while (i < max_len - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int sm_streq_icase(const char *a, const char *b) {
    if (!a || !b) return 0;
    size_t i = 0;
    while (a[i] && b[i]) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return 0;
        i++;
    }
    return (a[i] == '\0' && b[i] == '\0');
}

static void sm_trim(char *s) {
    if (!s) return;
    size_t len = sm_strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    size_t ini = 0;
    while (s[ini] == ' ' || s[ini] == '\t') ini++;
    if (ini > 0) {
        size_t j = 0;
        while (s[ini]) s[j++] = s[ini++];
        s[j] = '\0';
    }
}

static int sm_ponto_dentro(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < (rx + rw) && py >= ry && py < (ry + rh));
}

static const uint32_t *resolver_icone_nativo(const char *nome_icone) {
    if (!nome_icone || nome_icone[0] == '\0') return icone_iniciar;

    if (sm_streq_icase(nome_icone, "pasta") || sm_streq_icase(nome_icone, "explorer"))
        return icone_pasta_aberta;
    if (sm_streq_icase(nome_icone, "pasta_fechada"))
        return icone_pasta_fechada;
    if (sm_streq_icase(nome_icone, "arquivo") || sm_streq_icase(nome_icone, "notepad") ||
        sm_streq_icase(nome_icone, "writer") || sm_streq_icase(nome_icone, "texto"))
        return icone_arquivo;
    if (sm_streq_icase(nome_icone, "terminal") || sm_streq_icase(nome_icone, "cli") ||
        sm_streq_icase(nome_icone, "logs"))
        return icone_terminal;
    if (sm_streq_icase(nome_icone, "ethernet") || sm_streq_icase(nome_icone, "browser") ||
        sm_streq_icase(nome_icone, "rede"))
        return icone_ethernet;
    if (sm_streq_icase(nome_icone, "wifi"))
        return icone_wifi;
    if (sm_streq_icase(nome_icone, "agenda") || sm_streq_icase(nome_icone, "calendario"))
        return icone_agenda;
    if (sm_streq_icase(nome_icone, "sistema") || sm_streq_icase(nome_icone, "pc"))
        return icone_sistema;
    if (sm_streq_icase(nome_icone, "config") || sm_streq_icase(nome_icone, "calc") ||
        sm_streq_icase(nome_icone, "engrenagem"))
        return icone_config;
    if (sm_streq_icase(nome_icone, "video") || sm_streq_icase(nome_icone, "midia"))
        return icone_video;
    if (sm_streq_icase(nome_icone, "imagem"))
        return icone_imagem;
    if (sm_streq_icase(nome_icone, "bluetooth"))
        return icone_bluetooth;
    if (sm_streq_icase(nome_icone, "audio"))
        return icone_audio;
    if (sm_streq_icase(nome_icone, "disco"))
        return icone_disco;

    return icone_iniciar;
}

static StartMenuAcao resolver_acao_alvo(const char *alvo) {
    if (!alvo) return START_MENU_ACAO_NENHUMA;

    if (sm_streq_icase(alvo, "explorer") || sm_streq_icase(alvo, "explorador"))
        return START_MENU_ACAO_EXPLORER;
    if (sm_streq_icase(alvo, "notepad") || sm_streq_icase(alvo, "fydelnotes"))
        return START_MENU_ACAO_NOTEPAD;
    if (sm_streq_icase(alvo, "browser") || sm_streq_icase(alvo, "fydelisbrowser"))
        return START_MENU_ACAO_BROWSER;
    if (sm_streq_icase(alvo, "apps") || sm_streq_icase(alvo, "aplicativos"))
        return START_MENU_ACAO_APPS;
    if (sm_streq_icase(alvo, "terminal") || sm_streq_icase(alvo, "fydelterm"))
        return START_MENU_ACAO_TERMINAL;
    if (sm_streq_icase(alvo, "agenda"))
        return START_MENU_ACAO_AGENDA;
    if (sm_streq_icase(alvo, "calculadora") || sm_streq_icase(alvo, "calc"))
        return START_MENU_ACAO_CALCULADORA;
    if (sm_streq_icase(alvo, "sistema") || sm_streq_icase(alvo, "painel_sistema"))
        return START_MENU_ACAO_SISTEMA;
    if (sm_streq_icase(alvo, "config") || sm_streq_icase(alvo, "painel_controle") ||
        sm_streq_icase(alvo, "configuracoes"))
        return START_MENU_ACAO_CONFIG;
    if (sm_streq_icase(alvo, "wifi"))
        return START_MENU_ACAO_WIFI;
    if (sm_streq_icase(alvo, "rede"))
        return START_MENU_ACAO_REDE;
    if (sm_streq_icase(alvo, "logs"))
        return START_MENU_ACAO_LOGS;
    if (sm_streq_icase(alvo, "travar_sessao") || sm_streq_icase(alvo, "sair_sessao") ||
        sm_streq_icase(alvo, "bloquear"))
        return START_MENU_ACAO_TRAVAR_SESSAO;
    if (sm_streq_icase(alvo, "reiniciar"))
        return START_MENU_ACAO_REINICIAR;
    if (sm_streq_icase(alvo, "desligar"))
        return START_MENU_ACAO_DESLIGAR;
    if (sm_streq_icase(alvo, "fydelisbot") || sm_streq_icase(alvo, "fydai"))
        return START_MENU_ACAO_FYDELISBOT;
    if (sm_streq_icase(alvo, "neuralese"))
        return START_MENU_ACAO_NEURALESE;
    if (sm_streq_icase(alvo, "fydb"))
        return START_MENU_ACAO_FYDB;
    if (sm_streq_icase(alvo, "auditoria"))
        return START_MENU_ACAO_AUDITORIA;
    if (sm_streq_icase(alvo, "commandas"))
        return START_MENU_ACAO_COMMANDAS;
    if (sm_streq_icase(alvo, "python"))
        return START_MENU_ACAO_PYTHON;
    if (sm_streq_icase(alvo, "office_qt") || sm_streq_icase(alvo, "office"))
        return START_MENU_ACAO_OFFICE_QT;
    if (sm_streq_icase(alvo, "conversor")) return START_MENU_ACAO_CONVERSOR;
    if (sm_streq_icase(alvo, "asm_studio")) return START_MENU_ACAO_ASM_STUDIO;
    if (sm_streq_icase(alvo, "fydeliscam")) return START_MENU_ACAO_CAM;
    if (sm_streq_icase(alvo, "fydeliscapture")) return START_MENU_ACAO_CAPTURE;
    if (sm_streq_icase(alvo, "monitor_rede")) return START_MENU_ACAO_MONITOR;
    if (sm_streq_icase(alvo, "imagem")) return START_MENU_ACAO_IMAGEM;
    if (sm_streq_icase(alvo, "paint")) return START_MENU_ACAO_PAINT;
    if (sm_streq_icase(alvo, "lixeira")) return START_MENU_ACAO_LIXEIRA;
    if (sm_streq_icase(alvo, "writer")) return START_MENU_ACAO_WRITER;
    if (sm_streq_icase(alvo, "calc_office")) return START_MENU_ACAO_CALC_OFFICE;
    if (sm_streq_icase(alvo, "slide")) return START_MENU_ACAO_SLIDE;
    return START_MENU_ACAO_NENHUMA;
}

static int obter_ou_criar_categoria(const char *nome_cat) {
    for (int i = 0; i < g_total_categorias; i++) {
        if (sm_streq_icase(g_categorias[i].nome, nome_cat)) {
            return i;
        }
    }
    if (g_total_categorias >= SM_MAX_CATEGORIAS) {
        return g_total_categorias - 1;
    }

    int idx = g_total_categorias++;
    sm_strcpy(g_categorias[idx].nome, nome_cat, SM_MAX_STR);

    if (sm_streq_icase(nome_cat, "Escritorio"))
        g_categorias[idx].icone = icone_arquivo;
    else if (sm_streq_icase(nome_cat, "Arquivos & Rede") || sm_streq_icase(nome_cat, "Internet"))
        g_categorias[idx].icone = icone_pasta_aberta;
    else if (sm_streq_icase(nome_cat, "Sistema"))
        g_categorias[idx].icone = icone_sistema;
    else
        g_categorias[idx].icone = icone_iniciar;

    return idx;
}

static void registrar_item_menu_perm(int cat_idx, const char *subcat,
                                const char *icone_nome, const char *nome,
                                const char *tipo, const char *alvo,
                                const char *permissao) {
    if (g_total_itens >= SM_MAX_ITENS || cat_idx < 0) return;
    StartMenuAcao acao = resolver_acao_alvo(alvo);
    if (acao == START_MENU_ACAO_NENHUMA || !nome || nome[0] == '\0') {
        /* Item invalido: ignora e registra, menu continua de pe. */
        g_itens_invalidos++;
        audit_registrar(AUDIT_CONFIG_ALTERADA, AUDIT_AVISO,
                        "menu_principal.fydmenu", "item de menu invalido ignorado");
        return;
    }
    FydMenuItem *it = &g_itens[g_total_itens++];
    it->so_admin = (permissao && sm_streq_icase(permissao, "admin")) ? 1 : 0;
    it->categoria_idx = cat_idx;
    sm_strcpy(it->subcategoria, subcat ? subcat : "", SM_MAX_STR);
    sm_strcpy(it->nome, nome, SM_MAX_STR);
    sm_strcpy(it->tipo, tipo, sizeof(it->tipo));
    sm_strcpy(it->alvo, alvo, SM_MAX_STR);
    it->icone = resolver_icone_nativo(icone_nome);
    it->acao  = acao;
}
static void registrar_item_menu(int cat_idx, const char *subcat,
                                const char *icone_nome, const char *nome,
                                const char *tipo, const char *alvo) {
    registrar_item_menu_perm(cat_idx, subcat, icone_nome, nome, tipo, alvo, "todos");
}

static void carregar_menu_fallback(void) {
    g_total_categorias = 0;
    g_total_itens = 0;

    int cat_esc = obter_ou_criar_categoria("Escritorio");
    registrar_item_menu(cat_esc, "", "arquivo", "FydelNotes", "func", "notepad");
    registrar_item_menu(cat_esc, "", "config",  "Calculadora", "func", "calculadora");
    registrar_item_menu(cat_esc, "", "agenda",  "Agenda", "func", "agenda");
    registrar_item_menu(cat_esc, "Office", "arquivo", "Office (C++/Qt)", "func", "office_qt");
    registrar_item_menu(cat_esc, "Ferramentas", "config", "Fydelis Conversor", "func", "conversor");
    registrar_item_menu(cat_esc, "Desenvolvimento", "terminal", "Fydelis ASM Studio", "func", "asm_studio");

    int cat_arq = obter_ou_criar_categoria("Arquivos & Rede");
    registrar_item_menu(cat_arq, "", "pasta",    "Explorer (/fyd)", "func", "explorer");
    registrar_item_menu(cat_arq, "Navegador", "ethernet", "Fydelis-Web", "func", "browser");
    registrar_item_menu(cat_arq, "", "wifi",     "Rede & Wi-Fi", "func", "rede");
    registrar_item_menu(cat_arq, "", "disco",    "Lixeira", "func", "lixeira");

    int cat_ia = obter_ou_criar_categoria("Inteligencia");
    registrar_item_menu(cat_ia, "Assistente", "sistema", "fydelisbot", "func", "fydelisbot");
    registrar_item_menu(cat_ia, "Canal IA", "terminal", "Neuralese", "func", "neuralese");
    registrar_item_menu(cat_ia, "Linguagens", "terminal", "Python", "func", "python");

    int cat_sys = obter_ou_criar_categoria("Sistema");
    registrar_item_menu(cat_sys, "Dados", "disco", "fydb", "func", "fydb");
    registrar_item_menu_perm(cat_sys, "Dados", "sistema", "Auditoria", "func", "auditoria", "admin");
    registrar_item_menu(cat_sys, "Ferramentas", "terminal", "Commandas", "func", "commandas");
    registrar_item_menu(cat_sys, "Ferramentas",  "terminal", "FydelTerm", "func", "terminal");
    registrar_item_menu(cat_sys, "Ferramentas",  "terminal", "Logs (.flog)", "func", "logs");
    registrar_item_menu(cat_sys, "Ferramentas",  "sistema",  "Painel Sistema", "func", "sistema");
    registrar_item_menu(cat_sys, "Rede", "ethernet", "Fydelis Monitor", "func", "monitor_rede");
    registrar_item_menu(cat_sys, "Configuracao", "config",   "Configuracoes", "func", "config");
    registrar_item_menu(cat_sys, "Sessao",       "config",   "Travar Sessao", "func", "travar_sessao");
    registrar_item_menu(cat_sys, "Sessao",       "config",   "Reiniciar", "func", "reiniciar");
    registrar_item_menu(cat_sys, "Sessao",       "config",   "Desligar", "func", "desligar");
    int cat_mid = obter_ou_criar_categoria("Multimidia");
    registrar_item_menu(cat_mid, "Imagem", "arquivo", "Visualizador de Imagem", "func", "imagem");
    registrar_item_menu(cat_mid, "Imagem", "arquivo", "Fydelis Paint", "func", "paint");
    registrar_item_menu(cat_mid, "Camera", "sistema", "FydelisCam", "func", "fydeliscam");
    registrar_item_menu(cat_mid, "Camera", "sistema", "FydelisCapture", "func", "fydeliscapture");
}

static void parsear_texto_fydmenu(const char *texto) {
    g_total_categorias = 0;
    g_total_itens = 0;

    int cat_atual = -1;
    char subcat_atual[SM_MAX_STR];
    subcat_atual[0] = '\0';

    char linha[192];
    size_t pos = 0;

    while (texto[pos] != '\0') {
        size_t l = 0;
        while (texto[pos] != '\0' && texto[pos] != '\n' && l < sizeof(linha) - 1) {
            linha[l++] = texto[pos++];
        }
        linha[l] = '\0';
        if (texto[pos] == '\n') pos++;

        sm_trim(linha);
        if (linha[0] == '\0' || linha[0] == '#') continue;

        if (linha[0] == '=' && linha[1] == '=') {
            char *cab = linha + 2;
            sm_trim(cab);
            if (cab[0] == '\0') continue;

            char *sep_sub = NULL;
            for (size_t k = 0; cab[k]; k++) {
                if (cab[k] == '>') {
                    sep_sub = &cab[k];
                    break;
                }
            }

            if (sep_sub) {
                *sep_sub = '\0';
                char *nome_cat = cab;
                char *nome_sub = sep_sub + 1;
                sm_trim(nome_cat);
                sm_trim(nome_sub);
                cat_atual = obter_ou_criar_categoria(nome_cat);
                sm_strcpy(subcat_atual, nome_sub, SM_MAX_STR);
            } else {
                cat_atual = obter_ou_criar_categoria(cab);
                subcat_atual[0] = '\0';
            }
            continue;
        }

        char *campos[5] = { NULL, NULL, NULL, NULL, NULL };
        int qtd_campos = 0;
        campos[qtd_campos++] = linha;

        for (size_t k = 0; linha[k] && qtd_campos < 5; k++) {
            if (linha[k] == '|') {
                linha[k] = '\0';
                campos[qtd_campos++] = &linha[k + 1];
            }
        }

        if (qtd_campos >= 4) {
            for (int c = 0; c < qtd_campos; c++) sm_trim(campos[c]);
            if (cat_atual < 0) cat_atual = obter_ou_criar_categoria("Geral");
            registrar_item_menu_perm(cat_atual, subcat_atual,
                                campos[0], campos[1], campos[2], campos[3],
                                qtd_campos >= 5 ? campos[4] : "todos");
        } else if (linha[0] != '\0') {
            g_itens_invalidos++;
            audit_registrar(AUDIT_CONFIG_ALTERADA, AUDIT_AVISO, "menu_principal.fydmenu", "linha de menu invalida ignorada");
        }
    }

    if (g_total_categorias == 0 || g_total_itens == 0) {
        carregar_menu_fallback();
    }
    if (g_categoria_ativa >= g_total_categorias) {
        g_categoria_ativa = 0;
    }
}

void start_menu_recarregar(void) {
    static char buf_fydmenu[SM_BUF_ARQUIVO_TAM];
    for (size_t i = 0; i < sizeof(buf_fydmenu); i++) {
        buf_fydmenu[i] = '\0';
    }

    int lidos = fs_ler_arquivo(SM_CAMINHO_ARQUIVO, buf_fydmenu, sizeof(buf_fydmenu) - 1);
    if (lidos > 0 && buf_fydmenu[0] != '\0') {
        buf_fydmenu[lidos] = '\0';
        parsear_texto_fydmenu(buf_fydmenu);
    } else if (g_menu_principal_fydmenu[0] != '\0') {
        parsear_texto_fydmenu(g_menu_principal_fydmenu);
    } else {
        carregar_menu_fallback();
    }

    g_menu_carregado = 1;
}

static void garantir_menu_inicializado(void) {
    if (!g_menu_carregado) {
        start_menu_recarregar();
    }
}

void start_menu_calcular_geometria(int largura_tela, int taskbar_y, StartMenuGeometria *geo) {
    if (!geo) return;
    garantir_menu_inicializado();

    int w_esq = 224;
    int w_dir = 236;
    int h_tot = 344;

    if (largura_tela < (w_esq + w_dir + 24)) {
        w_esq = 164;
        w_dir = largura_tela - w_esq - 16;
        if (w_dir < 150) w_dir = 150;
    }

    geo->x = 8;
    geo->h = h_tot;
    geo->y = taskbar_y - h_tot - 4;
    if (geo->y < 36) geo->y = 36;
    geo->w = w_esq + w_dir;

    geo->sub_x = geo->x + w_esq;
    geo->sub_y = geo->y;
    geo->sub_w = w_dir;
    geo->sub_h = h_tot;
}

static int sm_contem_icase(const char *texto, const char *busca) {
    if (!busca[0]) return 1;
    for (size_t i = 0; texto[i]; i++) {
        size_t j = 0, k = i;
        while (busca[j] && texto[k]) {
            char a = texto[k], b = busca[j];
            if (a=='-'||a==' ') { k++; continue; }
            if (b=='-'||b==' ') { j++; continue; }
            if (a>='A'&&a<='Z') a+=32; if (b>='A'&&b<='Z') b+=32;
            if (a != b) break; j++; k++;
        }
        if (!busca[j]) return 1;
    }
    return 0;
}
static int sm_item_visivel(int i) {
    if (g_itens[i].so_admin && !g_eh_admin) return 0;
    if (!g_busca[0]) return g_itens[i].categoria_idx == g_categoria_ativa;
    return sm_contem_icase(g_categorias[g_itens[i].categoria_idx].nome, g_busca) ||
           sm_contem_icase(g_itens[i].subcategoria, g_busca) ||
           sm_contem_icase(g_itens[i].nome, g_busca);
}
static int sm_total_visiveis(void){int n=0;for(int i=0;i<g_total_itens;i++)if(sm_item_visivel(i))n++;return n;}
static int sm_item_por_indice_visivel(int idx){int n=0;for(int i=0;i<g_total_itens;i++)if(sm_item_visivel(i)){if(n==idx)return i;n++;}return -1;}

StartMenuAcao start_menu_on_key(int tecla, int *fechar) {
    garantir_menu_inicializado();
    if (fechar) *fechar = 0;
    int total = sm_total_visiveis();
    if (tecla == 27) { if (fechar) *fechar = 1; return START_MENU_ACAO_NENHUMA; }
    if (tecla == 0x82) { if (g_foco_item < total-1) g_foco_item++; return START_MENU_ACAO_NENHUMA; }
    if (tecla == 0x81) { if (g_foco_item > 0) g_foco_item--; return START_MENU_ACAO_NENHUMA; }
    if (tecla == 0x84) { if (g_categoria_ativa < g_total_categorias-1) g_categoria_ativa++; g_foco_item=0; return START_MENU_ACAO_NENHUMA; }
    if (tecla == 0x83) { if (g_categoria_ativa > 0) g_categoria_ativa--; g_foco_item=0; return START_MENU_ACAO_NENHUMA; }
    if (tecla == '\n' || tecla == '\r') {
        int i = sm_item_por_indice_visivel(g_foco_item);
        return i >= 0 ? g_itens[i].acao : START_MENU_ACAO_NENHUMA;
    }
    if (tecla == '\b') { size_t n = sm_strlen(g_busca); if (n) g_busca[n-1]=0; g_foco_item=0; return START_MENU_ACAO_NENHUMA; }
    if (tecla >= 32 && tecla < 127) {
        size_t n = sm_strlen(g_busca);
        if (n < sizeof(g_busca)-1) { g_busca[n]=(char)tecla; g_busca[n+1]=0; g_foco_item=0; }
        g_foco_item = 0;
    }
    return START_MENU_ACAO_NENHUMA;
}

void start_menu_desenhar(const StartMenuGeometria *geo, int mx, int my) {
    if (!geo) return;
    garantir_menu_inicializado();

    int w_esq = geo->sub_x - geo->x;

    gui_retangulo(geo->x, geo->y, geo->w, geo->h, SM_COR_FUNDO);
    gui_borda(geo->x, geo->y, geo->w, geo->h, SM_COR_BORDA);

    gui_retangulo(geo->x + 2, geo->y + 2, geo->w - 4, 28, SM_COR_CARD);
    sm_desenhar_texto(geo->x + 12, geo->y + 8, "FydelisTechOS " FYD_VERSAO_CURTA, SM_COR_CIANO);
    if (g_usuario[0]) gui_texto_limite(geo->x + 185, geo->y + 8, g_usuario, SM_COR_TEXTO, geo->w - 255);
    if (g_relogio[0]) sm_desenhar_texto(geo->x + geo->w - 10 - gui_texto_largura(g_relogio), geo->y + 8, g_relogio, SM_COR_TEXTO_SUAVE);
    /* busca */
    gui_retangulo(geo->x + 8, geo->y + 34, geo->w - 16, 24, SM_COR_FUNDO);
    gui_borda(geo->x + 8, geo->y + 34, geo->w - 16, 24, SM_COR_CIANO);
    if (g_busca[0]) sm_desenhar_texto(geo->x + 16, geo->y + 38, g_busca, SM_COR_TEXTO);
    else sm_desenhar_texto(geo->x + 16, geo->y + 38, "Buscar aplicativo...", SM_COR_TEXTO_SUAVE);

    int cy = geo->y + 66;
    for (int c = 0; c < g_total_categorias; c++) {
        int hover = sm_ponto_dentro(mx, my, geo->x + 6, cy, w_esq - 12, 28);
        if (hover) {
            g_categoria_ativa = c;
        }

        int ativa = (c == g_categoria_ativa);
        if (ativa || hover) {
            gui_retangulo(geo->x + 6, cy, w_esq - 12, 28, SM_COR_HOVER);
            gui_borda(geo->x + 6, cy, w_esq - 12, 28, ativa ? SM_COR_CIANO : SM_COR_BORDA_SUTIL);
        }

        gpu_desenhar_icone(g_categorias[c].icone, geo->x + 12, cy + 6, ICONE_TAM, ICONE_TAM);
        sm_desenhar_texto(geo->x + 34, cy + 6, g_categorias[c].nome, ativa ? SM_COR_CIANO : SM_COR_TEXTO);
        sm_desenhar_texto(geo->sub_x - 18, cy + 6, ">", ativa ? SM_COR_CIANO : SM_COR_TEXTO_SUAVE);

        cy += 32;
    }

    gui_retangulo(geo->sub_x, geo->y + 62, 1, geo->h - 98, SM_COR_BORDA_SUTIL);
    gui_retangulo(geo->sub_x + 1, geo->y + 62, geo->sub_w - 3, geo->h - 98, SM_COR_PAINEL_SUB);

    int iy = geo->y + 66;
    char ultima_sub[SM_MAX_STR];
    ultima_sub[0] = '\0';
    int visivel_idx = 0;

    for (int i = 0; i < g_total_itens; i++) {
        if (!sm_item_visivel(i)) continue;
        if (iy + 26 > geo->y + geo->h - 38) break;

        const char *cab_sub = g_busca[0] ? g_categorias[g_itens[i].categoria_idx].nome
                                          : g_itens[i].subcategoria;
        if (cab_sub[0] != '\0' && !sm_streq_icase(ultima_sub, cab_sub)) {
            sm_strcpy(ultima_sub, cab_sub, SM_MAX_STR);
            sm_desenhar_texto(geo->sub_x + 12, iy + 2, ultima_sub, SM_COR_ROXO_CLARO);
            iy += 18;
            if (iy + 26 > geo->y + geo->h - 38) break;
        }

        int hover_item = sm_ponto_dentro(mx, my, geo->sub_x + 8, iy, geo->sub_w - 16, 26);
        int focado = (visivel_idx == g_foco_item);
        if (hover_item || focado) {
            gui_retangulo(geo->sub_x + 8, iy, geo->sub_w - 16, 26, SM_COR_HOVER);
            gui_borda(geo->sub_x + 8, iy, geo->sub_w - 16, 26, focado ? SM_COR_CIANO : SM_COR_BORDA);
        }

        gpu_desenhar_icone(g_itens[i].icone, geo->sub_x + 14, iy + 5, ICONE_TAM, ICONE_TAM);
        sm_desenhar_texto(geo->sub_x + 36, iy + 5, g_itens[i].nome, hover_item ? SM_COR_VERDE : SM_COR_TEXTO);
        visivel_idx++;
        iy += 28;
    }
    if (visivel_idx == 0)
        sm_desenhar_texto(geo->sub_x + 12, geo->y + 72, "Nada encontrado", SM_COR_TEXTO_SUAVE);

    int rodape_y = geo->y + geo->h - 34;
    gui_retangulo(geo->x + 2, rodape_y, geo->w - 4, 32, SM_COR_CARD);

    int btn_w = (geo->w - 28) / 3;
    int bx0 = geo->x + 8;
    int bx1 = bx0 + btn_w + 6;
    int bx2 = bx1 + btn_w + 6;

    gui_retangulo(bx0, rodape_y + 4, btn_w, 24, SM_COR_HOVER);
    gui_borda(bx0, rodape_y + 4, btn_w, 24, SM_COR_BORDA_SUTIL);
    sm_desenhar_texto(bx0 + 12, rodape_y + 7, "Bloquear", SM_COR_TEXTO);

    gui_retangulo(bx1, rodape_y + 4, btn_w, 24, SM_COR_HOVER);
    gui_borda(bx1, rodape_y + 4, btn_w, 24, SM_COR_BORDA_SUTIL);
    sm_desenhar_texto(bx1 + 12, rodape_y + 7, "Reiniciar", SM_COR_CIANO);

    gui_retangulo(bx2, rodape_y + 4, btn_w, 24, SM_COR_HOVER);
    gui_borda(bx2, rodape_y + 4, btn_w, 24, SM_COR_VERMELHO);
    sm_desenhar_texto(bx2 + 14, rodape_y + 7, "Desligar", SM_COR_VERMELHO);
}

StartMenuAcao start_menu_processar_clique(const StartMenuGeometria *geo, int mx, int my) {
    if (!geo) return START_MENU_ACAO_NENHUMA;
    garantir_menu_inicializado();

    int w_esq = geo->sub_x - geo->x;

    int cy = geo->y + 66;
    for (int c = 0; c < g_total_categorias; c++) {
        if (sm_ponto_dentro(mx, my, geo->x + 6, cy, w_esq - 12, 28)) {
            g_categoria_ativa = c;
            g_foco_item = 0;
            return START_MENU_ACAO_NENHUMA;
        }
        cy += 32;
    }

    int iy = geo->y + 66;
    char ultima_sub[SM_MAX_STR];
    ultima_sub[0] = '\0';

    for (int i = 0; i < g_total_itens; i++) {
        if (!sm_item_visivel(i)) continue;
        if (iy + 26 > geo->y + geo->h - 38) break;

        const char *cab_sub = g_busca[0] ? g_categorias[g_itens[i].categoria_idx].nome
                                          : g_itens[i].subcategoria;
        if (cab_sub[0] != '\0' && !sm_streq_icase(ultima_sub, cab_sub)) {
            sm_strcpy(ultima_sub, cab_sub, SM_MAX_STR);
            iy += 18;
            if (iy + 26 > geo->y + geo->h - 38) break;
        }

        if (sm_ponto_dentro(mx, my, geo->sub_x + 8, iy, geo->sub_w - 16, 26)) {
            return g_itens[i].acao;
        }
        iy += 28;
    }

    int rodape_y = geo->y + geo->h - 34;
    int btn_w = (geo->w - 28) / 3;
    int bx0 = geo->x + 8;
    int bx1 = bx0 + btn_w + 6;
    int bx2 = bx1 + btn_w + 6;

    if (sm_ponto_dentro(mx, my, bx0, rodape_y + 4, btn_w, 24)) return START_MENU_ACAO_TRAVAR_SESSAO;
    if (sm_ponto_dentro(mx, my, bx1, rodape_y + 4, btn_w, 24)) return START_MENU_ACAO_REINICIAR;
    if (sm_ponto_dentro(mx, my, bx2, rodape_y + 4, btn_w, 24)) return START_MENU_ACAO_DESLIGAR;

    return START_MENU_ACAO_NENHUMA;
}
