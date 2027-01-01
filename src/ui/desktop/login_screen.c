/* ============================================================================
 *  login_screen.c — Tela de Autenticação Integrada ao FYDB + FydPerm + Desktop
 *  FydelisTech OS v5.0 (x86_64 freestanding)
 *
 *  Integra:
 *    - usuarios.c   (armazenamento real em disco /sys/usuarios.fydb + PBKDF2)
 *    - fydb.asm     (fydb_definir_credenciais, fydb_contar, fydb_proteger)
 *    - fydperm.asm  (fydperm_inicializar)
 *    - ws_*         (Window Server / Área de Trabalho)
 * ============================================================================ */

#include "ui/login_screen.h"
#include "core/exec.h"
#include "security/fyd_auth.h"
#include "fontes_ui.h"
#include <stdint.h>
#include "fyd_versao.h"
#include "core/fyd_iso.h"
#include <stddef.h>

/* ── Paleta Visual FydelisTech OS ───────────────────────────────────────── */
#define LS_COR_FUNDO_ESCURO     0xFF120826
#define LS_COR_PAINEL           0xFF1E0E3D
#define LS_COR_CARD             0xFF281352
#define LS_COR_INPUT_BG         0xFF160A2E
#define LS_COR_ROXO_NEON        0xFF9D4EDD
#define LS_COR_ROXO_HOVER       0xFFB565F2
#define LS_COR_ROXO_CLARO       0xFFC77DFF
#define LS_COR_CIANO_NEON       0xFF00F5D4
#define LS_COR_VERDE_OK         0xFF10B981
#define LS_COR_VERMELHO_ALERTA  0xFFFF4D6D
#define LS_COR_AMARELO_AVISO    0xFFFBBF24
#define LS_COR_TEXTO_BRANCO     0xFFF8FAFC
#define LS_COR_TEXTO_SUAVE      0xFFCBD5E1
#define LS_COR_BORDA_SUTIL      0xFF4C2889

/* ── Wallpaper ATA ──────────────────────────────────────────────────────── */
#define LS_BG_W                 640
#define LS_BG_H                 512
#define LS_BG_SETORES           2560
#define LS_LBA_BG_LOGIN         10752

/* ── Banco de Usuários (.fydb) ──────────────────────────────────────────── */
#define LS_CAMINHO_BANCO_USR    "/fyd/seguranca/usuarios.fydb"
#define LS_MAX_USUARIOS         128
#define LS_MAX_TENTATIVAS       5
#define LS_BLOQUEIO_CICLOS      25000000ULL

/* Flags de abertura da camada fs_* */
#define FS_O_RDWR               0x02
#define FS_O_CREAT              0x40

/* Códigos de retorno do usuarios.c / fydb.asm */
#define USR_OK                   0
#define USR_ERRO_IO             -1
#define USR_NAO_ENCONTRADO      -2
#define USR_CHEIO               -3
#define USR_PARAM_INVALIDO      -4
#define USR_SEM_PERMISSAO       -5
#define USR_JA_EXISTE           -6
#define USR_SENHA_INVALIDA      -7

#define USUARIO_NOME_MAX        32
#define USUARIO_SAL_TAM         16
#define USUARIO_HASH_TAM        32

#include "security/fyd_usuarios.h"

/* ── Símbolos externos do Kernel / Window Server / Camada FS / FYDB ─────── */
extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;

extern uint64_t  ws_inicializar(void);
extern void      ws_atualizar_cursor(void);
extern void      cursor_restaurar_fundo(void);
extern void      cursor_desenhar_novo(void);
extern uint64_t  detectar_disco(uint64_t numero_disco);
extern uint64_t  get_key_nb(void);
extern int       keyboard_inicializar(void);
extern void      keyboard_drenar(void);
extern uint64_t  get_layout_teclado(void);
extern void      set_layout_ptbr(void);
extern void      set_layout_us(void);

/* Opcional: hook da Área de Trabalho (weak para não quebrar linkagem se o chamador abrir o desktop após return) */
__attribute__((weak)) extern void desktop_executar(uint32_t uid, uint32_t gid, const char *nome_usuario);
__attribute__((weak)) extern void ws_desenhar_area_trabalho(void);

/* Camada de arquivos do kernel */
extern int       fs_abrir(const char *caminho, int flags);
extern long      fs_fechar(int fd);

/* Módulo usuarios.c */
extern int       usuarios_abrir_banco(int fd, uint32_t max_usuarios);
extern int       usuario_criar(int fd, uint32_t uid, uint32_t gid, const char *nome, const char *senha, uint32_t flags);
extern int       usuario_autenticar(int fd, const char *nome, const char *senha, UsuarioRegistro *out_usuario);

/* Módulo fydb.asm + fydperm.asm */
extern int       fydb_contar(int fd);
extern int       fydb_proteger(int fd);
extern int       fydb_definir_credenciais(uint32_t uid, uint32_t gid);
extern int       fydperm_inicializar(uint32_t uid_sistema, uint32_t gid_sistema);

typedef struct {uint32_t uid;uint32_t gid;uint32_t flags;char nome[USUARIO_NOME_MAX];uint8_t autenticado;} FydLoginSessao;
FydLoginSessao fyd_sessao_atual = { 0, 0, 0, {0}, 0 };

static uint32_t * const ls_bg_buffer_ram = (uint32_t *)0x01400000;
static uint32_t ls_lba_bg_carregado = 0;

/* ── Primitivas x86_64 freestanding ─────────────────────────────────────── */
static inline uint8_t ls_inb(uint16_t porta) {
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(porta));
    return val;
}

static inline void ls_outb(uint16_t porta, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(porta));
}

static inline void ls_pausar_cpu(void) {
    __asm__ volatile ("pause");
}

static void ls_zerar_memoria(void *ptr, size_t tam) {
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    if (!p) return;
    while (tam--) {
        *p++ = 0;
    }
}

static void ls_copiar_memoria(void *dst, const void *src, size_t tam) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (!d || !s) return;
    for (size_t i = 0; i < tam; i++) {
        d[i] = s[i];
    }
}

static size_t ls_str_len(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static int ls_clamp_int(int val, int min_v, int max_v) {
    if (max_v < min_v) return min_v;
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

static int ls_ponto_no_retangulo(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < (rx + rw) && py >= ry && py < (ry + rh));
}

static void ls_obter_dimensoes_atuais(int req_l, int req_a, int *out_l, int *out_a) {
    int l = (fb_largura > 0) ? (int)fb_largura : req_l;
    int a = (fb_altura  > 0) ? (int)fb_altura  : req_a;
    if (l < 320) l = 640;
    if (a < 240) a = 512;
    *out_l = l;
    *out_a = a;
}

static void ls_obter_estado_mouse(int *x, int *y, int *botoes) {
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

/* ============================================================================
 *  RENDERIZAÇÃO AUTÔNOMA DE TEXTO NO FRAMEBUFFER
 * ============================================================================ */
extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
static void ls_desenhar_texto(int x, int y, const char *str, uint32_t cor) {
    gui_texto_titulo(x, y, str, cor);  /* fonte padrao Fydelis UI */
}

/* ============================================================================
 *  LEITURA DE TECLADO
 * ============================================================================ */
static int ls_ler_tecla_unificada(void) {
    uint64_t k = get_key_nb();
    if (k == 0) return 0;
    if (k == 0x93) return 0x93; /* F2: alterna layout do teclado */

    char ch = (char)(k & 0xFF);
    if (ch == '\r') return '\n';
    if (ch == '\t' || ch == '\n' || ch == '\b' || (unsigned char)ch == 127) {
        return ch;
    }
    if (ch >= 32 && ch <= 126) {
        return ch;
    }
    return 0;
}

/* ============================================================================
 *  WALLPAPER ATA E PRIMITIVAS GRÁFICAS
 * ============================================================================ */
static int ls_ata_ler_setor_pio28(uint32_t lba, uint16_t *destino) {
    for (int t = 100000; t > 0 && (ls_inb(0x1F7) & 0x80); t--) ls_pausar_cpu();

    ls_outb(0x1F6, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    ls_outb(0x1F2, 1);
    ls_outb(0x1F3, (uint8_t)(lba & 0xFF));
    ls_outb(0x1F4, (uint8_t)((lba >> 8) & 0xFF));
    ls_outb(0x1F5, (uint8_t)((lba >> 16) & 0xFF));
    ls_outb(0x1F7, 0x20);

    ls_inb(0x3F6); ls_inb(0x3F6); ls_inb(0x3F6); ls_inb(0x3F6);

    int pronto = 0;
    for (int t = 100000; t > 0; t--) {
        uint8_t st = ls_inb(0x1F7);
        if (st & 0x01) return -1;
        if (!(st & 0x80) && (st & 0x08)) { pronto = 1; break; }
        ls_pausar_cpu();
    }
    if (!pronto) return -1;

    for (int i = 0; i < 256; i++) {
        uint16_t w;
        __asm__ volatile ("inw %1, %0" : "=a"(w) : "Nd"((uint16_t)0x1F0));
        destino[i] = w;
    }
    return 0;
}

static int ls_carregar_wallpaper_ata(uint32_t lba_inicial) {
    if (ls_lba_bg_carregado == lba_inicial) return 1;

    uint32_t total_px = LS_BG_W * LS_BG_H;
    for (uint32_t i = 0; i < total_px; i++) {
        ls_bg_buffer_ram[i] = LS_COR_FUNDO_ESCURO;
    }

    if (detectar_disco(0) == 0) {
        ls_lba_bg_carregado = 0;
        return 0;
    }

    uint8_t *ptr = (uint8_t *)ls_bg_buffer_ram;
    for (uint32_t s = 0; s < LS_BG_SETORES; s++) {
        uint8_t *setor_ptr = ptr + ((size_t)s * 512u);
        if (ls_ata_ler_setor_pio28(lba_inicial + s, (uint16_t *)setor_ptr) != 0) {
            ls_lba_bg_carregado = 0;
            return 0;
        }
    }
    ls_lba_bg_carregado = lba_inicial;
    return 1;
}

static void ls_desenhar_background_ata(uint32_t lba_inicial, int L, int A) {
    static int map_x[4096];

    if (!fb_base || L <= 0 || A <= 0) return;

    uintptr_t fb_addr = (uintptr_t)fb_base;
    if (fb_addr < 0x100000ULL || fb_addr >= 0x100000000ULL || !ls_carregar_wallpaper_ata(lba_inicial)) {
        gui_retangulo(0, 0, L, A, LS_COR_FUNDO_ESCURO);
        return;
    }

    uint32_t pitch_bytes = fb_pitch ? fb_pitch : ((uint32_t)L * 4U);
    int max_w = (L < 4096) ? L : 4096;

    for (int px = 0; px < max_w; px++) {
        map_x[px] = (px * LS_BG_W) / L;
    }

    for (int py = 0; py < A; py++) {
        int sy = (py * LS_BG_H) / A;
        if (sy >= LS_BG_H) sy = LS_BG_H - 1;
        const uint32_t *src_linha = ls_bg_buffer_ram + (sy * LS_BG_W);
        uint32_t *dst_linha = (uint32_t *)((uint8_t *)fb_base + (uint64_t)py * pitch_bytes);

        for (int px = 0; px < max_w; px++) {
            uint32_t cor = src_linha[map_x[px]];
            dst_linha[px] = 0xFF000000u | (cor & 0x00FFFFFFu);
        }
    }
}

static void ls_desenhar_caixa(int x, int y, int w, int h, int espessura, uint32_t cor_borda, uint32_t cor_fundo) {
    gui_retangulo(x, y, w, h, cor_borda);
    gui_retangulo(x + espessura, y + espessura, w - (espessura * 2), h - (espessura * 2), cor_fundo);
}

static void ls_escrever_centralizado(const char *texto, int centro_x, int y, uint32_t cor) {
    int largura_px = gui_texto_largura(texto);
    ls_desenhar_texto(centro_x - (largura_px / 2), y, texto, cor);
}

/* Escreve o texto longo se couber na largura util; senao, o curto.
   Garante que titulo/subtitulo/rodape nunca passem da caixa. */
static void ls_escrever_cabendo(const char *longo, const char *curto,
                                int centro_x, int y, int largura_util, uint32_t cor) {
    const char *texto = longo;
    if (gui_texto_largura(longo) > largura_util) texto = curto;
    ls_escrever_centralizado(texto, centro_x, y, cor);
}

/* ============================================================================
 *  INTEGRAÇÃO COM FYDB + FYDPERM (DISCO REAL)
 * ============================================================================ */
static int ls_preparar_banco_usuarios(int *out_fd) {
    /* Kernel/Login atua inicialmente como superusuário do sistema (UID 0, GID 0) */
    fydperm_inicializar(0, 0);
    fydb_definir_credenciais(0, 0);

    int fd = fs_abrir(LS_CAMINHO_BANCO_USR, FS_O_RDWR | FS_O_CREAT);
    if (fd < 0) {
        return USR_ERRO_IO;
    }

    int rc = usuarios_abrir_banco(fd, LS_MAX_USUARIOS);
    if (rc != 0) {
        fs_fechar(fd);
        return rc;
    }

    (void)fydb_contar(fd);
    fydb_proteger(fd); /* primeiro admin é criado pela tela, sem senha padrão */

    *out_fd = fd;
    return USR_OK;
}

static int ls_validar_credenciais_fydb(const char *usuario,const char *senha,UsuarioRegistro *out_reg) {
    if (!usuario || !senha || ls_str_len(usuario)==0 || ls_str_len(senha)==0) return USR_PARAM_INVALIDO;
    int rc = auth_login(usuario, senha);
    if (rc != 0) return rc;
    int fd=-1; rc=ls_preparar_banco_usuarios(&fd); if(rc!=USR_OK) return rc;
    extern int usuario_ler_por_nome(int,const char*,UsuarioRegistro*);
    rc=usuario_ler_por_nome(fd,usuario,out_reg); fs_fechar(fd); return rc;
}

static void ls_ativar_sessao_e_desktop(const UsuarioRegistro *usr, int L, int A) {
    /* 1. Registra a sessão ativa no sistema */
    ls_zerar_memoria(&fyd_sessao_atual, sizeof(FydSessaoAtiva));
    fyd_sessao_atual.uid = usr->uid;
    fyd_sessao_atual.gid = usr->gid;
    fyd_sessao_atual.flags = usr->flags;
    fyd_sessao_atual.autenticado = 1;
    ls_copiar_memoria(fyd_sessao_atual.nome, usr->nome, USUARIO_NOME_MAX);

    /* 2. Rebaixa as credenciais do FYDB para o UID/GID real do usuário logado */
    fydb_definir_credenciais(usr->uid, usr->gid);

    /* 3. Feedback visual de transição antes de abrir a Área de Trabalho */
    cursor_restaurar_fundo();
    gui_retangulo(0, 0, L, A, LS_COR_FUNDO_ESCURO);
    ls_escrever_centralizado("AUTENTICADO COM SUCESSO", L / 2, (A / 2) - 24, LS_COR_VERDE_OK);
    ls_escrever_centralizado("Carregando Area de Trabalho FydelisTech OS...", L / 2, (A / 2) + 4, LS_COR_CIANO_NEON);

    /* Breve pausa para exibir a transição */
    for (volatile uint32_t d = 0; d < 12000000U; d++) {
        ls_pausar_cpu();
    }

    /* 4. Inicializa a Área de Trabalho (via hook se disponível ou retornando para o caller do kernel) */
    if (ws_desenhar_area_trabalho) {
        ws_desenhar_area_trabalho();
    }
    if (desktop_executar) {
        desktop_executar(fyd_sessao_atual.uid, fyd_sessao_atual.gid, fyd_sessao_atual.nome);
    }
}

/* ============================================================================
 *  LOOP PRINCIPAL DA TELA DE LOGIN
 * ============================================================================ */
void login_screen_executar(int largura_tela, int altura_tela) {
    int L, A;
    ls_obter_dimensoes_atuais(largura_tela, altura_tela, &L, &A);

    char usuario[32];
    char senha[64];
    char mascara[64];
    int campo_ativo = 0;
    int precisa_redesenhar = 1;
    int btn_ant = 0;
    int btn_hover_ant = 0;
    int tentativas_falhas = 0;
    const char *msg_status = NULL;
    uint32_t cor_status = LS_COR_TEXTO_SUAVE;

    ls_zerar_memoria(usuario, sizeof(usuario));
    ls_zerar_memoria(senha, sizeof(senha));
    ls_zerar_memoria(mascara, sizeof(mascara));

    auth_sistema_inicializar();
    keyboard_inicializar();   /* traducao de scancodes ligada (V5.3) */
    keyboard_drenar();        /* descarta tecla do menu/splash */
    int layout_ptbr = (get_layout_teclado() == 1);
    int primeiro_boot = !auth_tem_usuarios_cadastrados();
    /* Sessao ISO sem disco instalado: nao ha onde gravar o admin.
       Avisa o caminho certo em vez de erro generico de banco. */
    int sessao_iso = 0;
    if (primeiro_boot && fyd_iso_origem_presente()) {
        /* Disco master ja tem o sistema? (ESP+FAT32 nos LBAs da
           imagem) Se nao tem, e sessao ISO sem onde gravar admin. */
        extern uint64_t disco_selecionar(int);
        extern uint64_t disco_ler_setor(uint64_t, void *);
        static uint8_t mbr[512];
        int tem_sistema = 0;
        disco_selecionar(0);
        if (disco_ler_setor(0, mbr) && mbr[510] == 0x55 &&
            mbr[511] == 0xAA) {
            int esp = 0, fat = 0;
            for (int i = 0; i < 4; i++) {
                const uint8_t *e = mbr + 446 + i * 16;
                uint32_t ini = (uint32_t)e[8] | ((uint32_t)e[9] << 8) |
                               ((uint32_t)e[10] << 16) |
                               ((uint32_t)e[11] << 24);
                if (e[4] == 0xEF && ini == 32768) esp = 1;
                if ((e[4] == 0x0B || e[4] == 0x0C) && ini == 40960)
                    fat = 1;
            }
            tem_sistema = esp && fat;
        }
        sessao_iso = !tem_sistema;
    }

    int max_card_w = (L > 32) ? (L - 32) : L;
    int min_card_w = (max_card_w < 340) ? max_card_w : 340;
    int card_w = ls_clamp_int((L * 50) / 100, min_card_w, (max_card_w < 560) ? max_card_w : 560);

    int max_card_h = (A > 56) ? (A - 56) : A;
    int min_card_h = (max_card_h < 280) ? max_card_h : 280;
    int card_h = ls_clamp_int(344, min_card_h, (max_card_h < 344) ? max_card_h : 344);

    int card_x = (L - card_w) / 2;
    int min_cy = 38;
    int max_cy = A - card_h - 8;
    if (max_cy < min_cy) max_cy = min_cy;
    int card_y = ls_clamp_int((A - card_h) / 2, min_cy, max_cy);

    int input_x = card_x + 28;
    int input_w = card_w - 56;
    if (input_w < 120) {
        input_x = card_x + 12;
        input_w = card_w - 24;
    }
    int input_h = 34;
    int user_y  = card_y + 118;
    int pass_y  = card_y + 188;
    int btn_y   = card_y + 244;

    const char *info_dir = "Salvador - Bahia | x86_64";
    int info_x = L - gui_texto_largura(info_dir) - 16;
    if (info_x < 230) info_x = L; /* tela estreita: esconde p/ nao sobrepor */

    ws_inicializar();

    while (1) {
        int mx, my, mb;
        ls_obter_estado_mouse(&mx, &my, &mb);
        int btn_hover = ls_ponto_no_retangulo(mx, my, input_x, btn_y, input_w, 36);
        if (btn_hover != btn_hover_ant) {
            btn_hover_ant = btn_hover;
            precisa_redesenhar = 1;
        }

        if (precisa_redesenhar) {
            cursor_restaurar_fundo();

            ls_desenhar_background_ata(LS_LBA_BG_LOGIN, L, A);
            gui_retangulo(0, 0, L, 32, LS_COR_PAINEL);
            gui_retangulo(0, 32, L, 1, LS_COR_BORDA_SUTIL);
            ls_desenhar_texto(16, 7, "FydelisTech OS " FYD_VERSAO, LS_COR_CIANO_NEON);
            ls_desenhar_texto(info_x, 7, info_dir, LS_COR_TEXTO_SUAVE);

            ls_desenhar_caixa(card_x, card_y, card_w, card_h, 2, LS_COR_ROXO_NEON, LS_COR_CARD);
            ls_escrever_cabendo(primeiro_boot ? "CRIAR ADMINISTRADOR" : "AUTENTICACAO DO SISTEMA",
                                primeiro_boot ? "CRIAR ADMIN" : "ENTRAR",
                                card_x + (card_w / 2), card_y + 16, card_w - 24, LS_COR_CIANO_NEON);
            ls_escrever_cabendo(sessao_iso ? "Sessao ISO: instale primeiro" :
                                primeiro_boot ? "Primeiro boot: escolha o usuario" : "Banco nativo FYDB",
                                "Primeiro boot",
                                card_x + (card_w / 2), card_y + 42, card_w - 24, LS_COR_TEXTO_SUAVE);
            ls_escrever_cabendo(sessao_iso ? "Reinicie, tecla 1, digite instalar" :
                                primeiro_boot ? "e a senha do administrador" : "Entre com suas credenciais",
                                "Escolha usuario e senha",
                                card_x + (card_w / 2), card_y + 64, card_w - 24, LS_COR_TEXTO_SUAVE);

            ls_desenhar_texto(input_x, user_y - 20, "USUARIO:", LS_COR_ROXO_CLARO);
            ls_desenhar_caixa(input_x, user_y, input_w, input_h, 2,
                (campo_ativo == 0) ? LS_COR_CIANO_NEON : LS_COR_BORDA_SUTIL, LS_COR_INPUT_BG);
            ls_desenhar_texto(input_x + 10, user_y + 8, usuario, LS_COR_TEXTO_BRANCO);
            if (campo_ativo == 0) {
                ls_desenhar_texto(input_x + 10 + gui_texto_largura(usuario), user_y + 8, "_", LS_COR_CIANO_NEON);
            }

            ls_desenhar_texto(input_x, pass_y - 20, "SENHA:", LS_COR_ROXO_CLARO);
            ls_desenhar_caixa(input_x, pass_y, input_w, input_h, 2,
                (campo_ativo == 1) ? LS_COR_CIANO_NEON : LS_COR_BORDA_SUTIL, LS_COR_INPUT_BG);
            size_t slen = ls_str_len(senha);
            for (size_t i = 0; i < slen; i++) mascara[i] = '*';
            mascara[slen] = '\0';
            ls_desenhar_texto(input_x + 10, pass_y + 8, mascara, LS_COR_TEXTO_BRANCO);
            if (campo_ativo == 1) {
                ls_desenhar_texto(input_x + 10 + gui_texto_largura(mascara), pass_y + 8, "_", LS_COR_CIANO_NEON);
            }

            gui_retangulo(input_x, btn_y, input_w, 36, btn_hover ? LS_COR_ROXO_HOVER : LS_COR_ROXO_NEON);
            ls_escrever_cabendo(primeiro_boot ? "[ ENTER / CLIQUE ] CRIAR ADMIN" : "[ ENTER / CLIQUE ] ENTRAR",
                                primeiro_boot ? "CRIAR ADMIN" : "ENTRAR",
                                card_x + (card_w / 2), btn_y + 9, input_w - 16, LS_COR_TEXTO_BRANCO);

            if (msg_status) {
                ls_escrever_cabendo(msg_status, msg_status, card_x + (card_w / 2), card_y + 296, card_w - 24, cor_status);
            } else {
                ls_escrever_cabendo(layout_ptbr ? "[TAB] Campo | [ENTER] Acessar | [F2] Teclado ABNT2"
                                                : "[TAB] Campo | [ENTER] Acessar | [F2] Teclado US",
                                    layout_ptbr ? "[F2] Teclado ABNT2" : "[F2] Teclado US",
                                    card_x + (card_w / 2), card_y + 296, card_w - 24, LS_COR_TEXTO_SUAVE);
            }

            cursor_desenhar_novo();
            precisa_redesenhar = 0;
        }

        ws_atualizar_cursor();

        int clique_esq = (mb & 0x01) && !(btn_ant & 0x01);
        btn_ant = mb;

        int submeter_login = 0;
        if (clique_esq) {
            if (ls_ponto_no_retangulo(mx, my, input_x, user_y, input_w, input_h)) {
                campo_ativo = 0;
                precisa_redesenhar = 1;
            } else if (ls_ponto_no_retangulo(mx, my, input_x, pass_y, input_w, input_h)) {
                campo_ativo = 1;
                precisa_redesenhar = 1;
            } else if (btn_hover) {
                submeter_login = 1;
            }
        }

        int tecla = ls_ler_tecla_unificada();
        if (tecla != 0) {
            if (tecla == 0x93) { /* F2 */
                layout_ptbr = !layout_ptbr;
                if (layout_ptbr) set_layout_ptbr(); else set_layout_us();
                msg_status = layout_ptbr ? "Teclado ABNT2" : "Teclado US";
                cor_status = LS_COR_CIANO_NEON;
                precisa_redesenhar = 1;
            } else if (tecla == '\t') {
                campo_ativo = !campo_ativo;
                msg_status = NULL;
                precisa_redesenhar = 1;
            } else if (tecla == '\n') {
                if (campo_ativo == 0 && ls_str_len(senha) == 0) {
                    /* Se pressionar ENTER no usuário com senha vazia, avança para o campo senha */
                    campo_ativo = 1;
                    msg_status = NULL;
                    precisa_redesenhar = 1;
                } else {
                    submeter_login = 1;
                }
            } else if (tecla == '\b' || (unsigned char)tecla == 127) {
                char *alvo = (campo_ativo == 0) ? usuario : senha;
                size_t len = ls_str_len(alvo);
                if (len > 0) alvo[len - 1] = '\0';
                msg_status = NULL;
                precisa_redesenhar = 1;
            } else if (tecla >= 32 && tecla <= 126) {
                char *alvo = (campo_ativo == 0) ? usuario : senha;
                size_t len = ls_str_len(alvo);
                if (len + 1 < ((campo_ativo == 0) ? sizeof(usuario) : sizeof(senha))) {
                    alvo[len] = tecla;
                    alvo[len + 1] = '\0';
                }
                msg_status = NULL;
                precisa_redesenhar = 1;
            }
        }

        if (submeter_login) {
            if (ls_str_len(usuario) == 0 || ls_str_len(senha) == 0) {
                msg_status = "Preencha usuario e senha!";
                cor_status = LS_COR_AMARELO_AVISO;
                precisa_redesenhar = 1;
            } else {
                /* Feedback visual imediato durante o cálculo PBKDF2-SHA256 */
                cursor_restaurar_fundo();
                gui_retangulo(card_x + 8, card_y + 290, card_w - 16, 30, LS_COR_CARD);
                ls_escrever_centralizado("Verificando credenciais no disco...", card_x + (card_w / 2), card_y + 296, LS_COR_CIANO_NEON);
                cursor_desenhar_novo();

                if (primeiro_boot) {
                    int rc_criar = auth_registrar_usuario(usuario, senha, FYD_PERM_ADMIN);
                    for (int tent = 0; rc_criar != 0 && rc_criar != USR_PARAM_INVALIDO && rc_criar != USR_JA_EXISTE && tent < 3; tent++) {
                        for (volatile uint64_t w = 0; w < 20000000ULL; w++) ls_pausar_cpu();
                        rc_criar = auth_registrar_usuario(usuario, senha, FYD_PERM_ADMIN);
                    }
                    if (rc_criar != 0) {
                        ls_zerar_memoria(senha, sizeof(senha));
                        msg_status = (rc_criar == USR_PARAM_INVALIDO)
                            ? "Senha precisa ter 8+ caracteres!"
                            : (rc_criar == USR_JA_EXISTE)
                            ? "Usuario ja existe no banco!"
                            : sessao_iso ? "ISO: reinicie, tecla 1, instalar"
                            : "Erro ao gravar no banco .fydb!";
                        cor_status = LS_COR_VERMELHO_ALERTA;
                        precisa_redesenhar = 1;
                        continue;
                    }
                    primeiro_boot = 0;
                }
                UsuarioRegistro usr_autenticado;
                ls_zerar_memoria(&usr_autenticado, sizeof(UsuarioRegistro));

                static int ls_aguardando_2fa;
                int rc;
                if (ls_aguardando_2fa) {
                    extern int fyd_2fa_conferir(const char*) __attribute__((weak));
                    rc = (fyd_2fa_conferir && fyd_2fa_conferir(senha) == 0) ? USR_OK : -7;
                    if (rc == USR_OK) {
                        int fd2=-1; rc=ls_preparar_banco_usuarios(&fd2);
                        if (rc==USR_OK) { extern int usuario_ler_por_nome(int,const char*,UsuarioRegistro*);
                            rc=usuario_ler_por_nome(fd2,usuario,&usr_autenticado); fs_fechar(fd2); }
                    }
                    ls_aguardando_2fa = 0;
                } else {
                    rc = ls_validar_credenciais_fydb(usuario, senha, &usr_autenticado);
                    if (rc == -10) {
                        ls_aguardando_2fa = 1;
                        ls_zerar_memoria(senha, sizeof(senha));
                        ls_zerar_memoria(mascara, sizeof(mascara));
                        campo_ativo = 1;
                        msg_status = "Senha ok. Digite o codigo 2FA e Enter.";
                        cor_status = LS_COR_CIANO_NEON;
                        precisa_redesenhar = 1;
                        continue;
                    }
                }

                ls_zerar_memoria(senha, sizeof(senha));
                ls_zerar_memoria(mascara, sizeof(mascara));

                if (rc == USR_OK) {
                    ls_ativar_sessao_e_desktop(&usr_autenticado, L, A);
                    ls_zerar_memoria(&usr_autenticado, sizeof(UsuarioRegistro));
                    return;
                }

                ls_zerar_memoria(&usr_autenticado, sizeof(UsuarioRegistro));
                tentativas_falhas++;

                if (rc == USR_SEM_PERMISSAO) {
                    msg_status = "Conta desativada pelo administrador!";
                } else if (rc == USR_ERRO_IO) {
                    msg_status = "Erro de leitura no banco .fydb!";
                } else {
                    msg_status = "Usuario ou senha invalidos!";
                }
                cor_status = LS_COR_VERMELHO_ALERTA;

                /* Proteção simples contra força bruta após 5 tentativas falhas */
                if (tentativas_falhas >= LS_MAX_TENTATIVAS) {
                    cursor_restaurar_fundo();
                    gui_retangulo(card_x + 8, card_y + 290, card_w - 16, 30, LS_COR_CARD);
                    ls_escrever_centralizado("Muitas tentativas! Aguarde...", card_x + (card_w / 2), card_y + 296, LS_COR_AMARELO_AVISO);
                    cursor_desenhar_novo();

                    for (volatile uint64_t w = 0; w < LS_BLOQUEIO_CICLOS; w++) {
                        ls_pausar_cpu();
                    }
                    tentativas_falhas = 0;
                    msg_status = "Tente novamente.";
                    cor_status = LS_COR_TEXTO_SUAVE;
                }

                precisa_redesenhar = 1;
            }
        }

        ls_pausar_cpu();
    }
}
