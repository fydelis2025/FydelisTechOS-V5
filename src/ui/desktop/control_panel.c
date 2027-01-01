#include "ui/control_panel.h"
#include "core/exec.h"
#include "security/fyd_auth.h"
#include "core/fyd_servicos_v5.h"
#include "core/fyd_fundo.h"
#include "security/fyd_audit.h"
#include "icones.h"
#include "fontes_ui.h"
#include <stddef.h>
#include <stdint.h>

#define CP_COR_PAINEL          0xFF1E0E3D
#define CP_COR_PAINEL_SEC      0xFF160A2E
#define CP_COR_CARD            0xFF281352
#define CP_COR_INPUT_BG        0xFF160A2E
#define CP_COR_HOVER           0xFF3B1D75
#define CP_COR_ROXO_NEON       0xFF9D4EDD
#define CP_COR_ROXO_CLARO      0xFFC77DFF
#define CP_COR_CIANO_NEON      0xFF00F5D4
#define CP_COR_VERDE_NEON      0xFF00FF9C
#define CP_COR_VERMELHO_ALERTA 0xFFFF4D6D
#define CP_COR_TEXTO_BRANCO    0xFFF8FAFC
#define CP_COR_TEXTO_SUAVE     0xFFCBD5E1
#define CP_COR_BORDA_SUTIL     0xFF4C2889

#define CP_ABA_VIDEO_IDX       3
#define CP_TASKBAR_PAD         32

#ifndef FYD_LAYOUT_TECLADO_ABNT2
#define FYD_LAYOUT_TECLADO_ABNT2 0
#endif

#ifndef FYD_LAYOUT_TECLADO_US
#define FYD_LAYOUT_TECLADO_US    1
#endif

typedef struct {
    int         largura;
    int         altura;
    const char *rotulo;
} CpModoVideo;

static const CpModoVideo g_modos_video[] = {
    {  800,  600, "800x600"   },
    { 1024,  768, "1024x768"  },
    { 1280,  720, "1280x720"  },
    { 1366,  768, "1366x768"  },
    { 1600,  900, "1600x900"  },
    { 1920, 1080, "1920x1080" }
};

#define CP_TOTAL_MODOS_VIDEO ((int)(sizeof(g_modos_video) / sizeof(g_modos_video[0])))

extern int      fydperm_pode_cadastrar_usuario(void);
extern uint64_t fb_redimensionar(uint32_t largura, uint32_t altura);
extern uint32_t *fb_base;
extern uint32_t fb_largura;
extern uint32_t fb_altura;
extern uint32_t fb_pitch;

extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
static void cp_desenhar_texto(int x, int y, const char *str, uint32_t cor) {
    gui_texto(x, y, str, cor);  /* fonte padrao Fydelis UI */
}

static void cp_mem_zerar(void *ptr, size_t tam) {
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    if (!p) return;
    while (tam--) *p++ = 0;
}

static size_t cp_str_len(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static void cp_str_copy(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (!dst || !src || max_len == 0) return;
    while (i < max_len - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int cp_clamp_int(int val, int min_v, int max_v) {
    if (max_v < min_v) return min_v;
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

static int cp_ponto_no_retangulo(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < (rx + rw) && py >= ry && py < (ry + rh));
}

static const char *cp_nome_nivel(int nivel) {
    if (nivel >= FYD_PERM_ROOT)     return "ROOT";
    if (nivel >= FYD_PERM_ADMIN)    return "ADMINISTRADOR";
    if (nivel > FYD_PERM_CONVIDADO) return "USUARIO PADRAO";
    return "CONVIDADO";
}

static void cp_aplicar_resolucao(PainelControleWin7 *painel, int novo_l, int novo_a, const char *rotulo) {
    if (!painel) return;

    if (fb_redimensionar((uint32_t)novo_l, (uint32_t)novo_a)) {
        int L = (fb_largura > 0) ? (int)fb_largura : novo_l;
        int A = (fb_altura  > 0) ? (int)fb_altura  : novo_a;
        control_panel_ajustar_resolucao(painel, L, A, CP_TASKBAR_PAD);

        cp_str_copy(painel->msg_status,
                    (painel->idioma_ativo == CP_IDIOMA_EN_US)
                        ? "Resolution applied: "
                        : "Resolucao aplicada: ",
                    sizeof(painel->msg_status));
        size_t pos = cp_str_len(painel->msg_status);
        if (pos < sizeof(painel->msg_status) - 1) {
            cp_str_copy(painel->msg_status + pos, rotulo, sizeof(painel->msg_status) - pos);
        }
    } else {
        cp_str_copy(painel->msg_status,
                    (painel->idioma_ativo == CP_IDIOMA_EN_US)
                        ? "Failed to apply resolution"
                        : "Falha ao aplicar resolucao",
                    sizeof(painel->msg_status));
    }
}

void control_panel_inicializar(PainelControleWin7 *painel) {
    if (!painel) return;
    cp_mem_zerar(painel, sizeof(*painel));
    painel->aberta = 0;
    painel->x = 110;
    painel->y = 60;
    painel->w = 640;
    painel->h = 416;
    painel->aba_ativa = CP_ABA_SESSAO;
    painel->layout_teclado = FYD_LAYOUT_TECLADO_ABNT2;
    painel->idioma_ativo = CP_IDIOMA_PT_BR;
    cp_str_copy(painel->msg_status, "Painel de Controle pronto", sizeof(painel->msg_status));
}

void control_panel_ajustar_resolucao(PainelControleWin7 *painel, int L, int A, int taskbar_h) {
    if (!painel || L <= 0 || A <= 0) return;
    int max_w = L - 24;
    int max_h = A - 34 - taskbar_h - 16;
    painel->w = cp_clamp_int(640, 480, max_w);
    painel->h = cp_clamp_int(416, 340, max_h);
    painel->x = cp_clamp_int(painel->x, 8, L - painel->w - 8);
    painel->y = cp_clamp_int(painel->y, 40, A - taskbar_h - painel->h - 4);
}

void control_panel_abrir(PainelControleWin7 *painel, int L, int A, int taskbar_h) {
    if (!painel) return;
    painel->aberta = 1;
    painel->travar_solicitado = 0;
    control_panel_ajustar_resolucao(painel, L, A, taskbar_h);
    cp_str_copy(painel->msg_status,
                (painel->idioma_ativo == CP_IDIOMA_EN_US)
                    ? "Control Panel ready"
                    : "Painel de Controle pronto",
                sizeof(painel->msg_status));
}

void control_panel_desenhar(const PainelControleWin7 *painel) {
    if (!painel || !painel->aberta) return;

    int px = painel->x;
    int py = painel->y;
    int pw = painel->w;
    int ph = painel->h;
    int en = (painel->idioma_ativo == CP_IDIOMA_EN_US);

    gui_retangulo(px, py, pw, ph, CP_COR_ROXO_NEON);
    gui_retangulo(px + 2, py + 2, pw - 4, ph - 4, CP_COR_CARD);
    gui_retangulo(px + 2, py + 2, pw - 4, 28, CP_COR_PAINEL);
    gpu_desenhar_icone(icone_config, px + 10, py + 6, ICONE_TAM, ICONE_TAM);
    cp_desenhar_texto(px + 36, py + 8,
              en ? "Control Panel - FydelisTech OS" : "Painel de Controle - FydelisTech OS",
              CP_COR_CIANO_NEON);

    gui_retangulo(px + pw - 26, py + 5, 20, 20, CP_COR_VERMELHO_ALERTA);
    cp_desenhar_texto(px + pw - 21, py + 6, "X", CP_COR_TEXTO_BRANCO);

    int corpo_y = py + 32;
    int corpo_h = ph - 56;
    int nav_w   = (pw < 560) ? 156 : 188;

    gui_retangulo(px + 2, corpo_y, nav_w, corpo_h, CP_COR_PAINEL_SEC);
    gui_retangulo(px + 2 + nav_w, corpo_y, 1, corpo_h, CP_COR_BORDA_SUTIL);
    cp_desenhar_texto(px + 14, corpo_y + 12, en ? "CATEGORIES" : "CATEGORIAS", CP_COR_ROXO_CLARO);

    const char *abas_rotulos[8] = {
        "Sessao & Usuario","Teclado","Idioma","Video",
        "Seguranca","Rede & Som","fydb & IA","Auditoria"
    };
    for (int i = 0; i < 8; i++) {
        int by = corpo_y + 38 + (i * 40);
        int ativa = (painel->aba_ativa == i);
        gui_retangulo(px + 10, by, nav_w - 18, 32, ativa ? CP_COR_HOVER : CP_COR_CARD);
        gui_borda(px + 10, by, nav_w - 18, 32, ativa ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
        cp_desenhar_texto(px + 16, by + 8, abas_rotulos[i], ativa ? CP_COR_CIANO_NEON : CP_COR_TEXTO_BRANCO);
    }

    int cx = px + nav_w + 18;
    int cy = corpo_y + 14;
    int cw = pw - nav_w - 32;

    if (painel->aba_ativa == CP_ABA_SESSAO) {
        const FydSessaoAtiva *s = auth_sessao_atual();
        const char *nome_u = (s && s->autenticado && s->usuario[0]) ? s->usuario : "convidado";
        int nivel_u = (s && s->autenticado) ? (int)s->nivel : FYD_PERM_CONVIDADO;

        cp_desenhar_texto(cx, cy, en ? "Active User Session" : "Sessao do Usuario Atual", CP_COR_CIANO_NEON);
        cy += 24;

        gui_retangulo(cx, cy, cw, 82, CP_COR_INPUT_BG);
        gui_borda(cx, cy, cw, 82, CP_COR_BORDA_SUTIL);
        cp_desenhar_texto(cx + 12, cy + 12, en ? "User   : " : "Usuario: ", CP_COR_TEXTO_SUAVE);
        cp_desenhar_texto(cx + 84, cy + 12, nome_u, CP_COR_VERDE_NEON);
        cp_desenhar_texto(cx + 12, cy + 34, en ? "Role   : " : "Perfil : ", CP_COR_TEXTO_SUAVE);
        cp_desenhar_texto(cx + 84, cy + 34, cp_nome_nivel(nivel_u), CP_COR_ROXO_CLARO);
        cp_desenhar_texto(cx + 12, cy + 56, en ? "Status : " : "Estado : ", CP_COR_TEXTO_SUAVE);
        cp_desenhar_texto(cx + 84, cy + 56,
                  (s && s->autenticado) ? "AUTENTICADO (fydperm)" : "SEM SESSAO",
                  (s && s->autenticado) ? CP_COR_CIANO_NEON : CP_COR_VERMELHO_ALERTA);

        cy += 94;
        gui_retangulo(cx, cy, 175, 30, CP_COR_CARD);
        gui_borda(cx, cy, 175, 30, CP_COR_VERMELHO_ALERTA);
        cp_desenhar_texto(cx + 24, cy + 7, en ? "Lock Session" : "Travar Sessao", CP_COR_VERMELHO_ALERTA);

        cy += 42;
        if (fydperm_pode_cadastrar_usuario()) {
            cp_desenhar_texto(cx, cy, en ? "Create New User (Admin)" : "Cadastrar Novo Usuario (Admin)",
                      CP_COR_CIANO_NEON);
            cy += 22;

            cp_desenhar_texto(cx, cy + 5, "User:", CP_COR_TEXTO_SUAVE);
            gui_retangulo(cx + 48, cy, 124, 24, CP_COR_INPUT_BG);
            gui_borda(cx + 48, cy, 124, 24, (painel->campo_cadastro == 0) ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
            cp_desenhar_texto(cx + 54, cy + 4, painel->novo_user, CP_COR_TEXTO_BRANCO);

            cp_desenhar_texto(cx + 180, cy + 5, "Pass:", CP_COR_TEXTO_SUAVE);
            gui_retangulo(cx + 228, cy, 124, 24, CP_COR_INPUT_BG);
            gui_borda(cx + 228, cy, 124, 24, (painel->campo_cadastro == 1) ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
            cp_desenhar_texto(cx + 234, cy + 4, painel->novo_pass[0] ? "********" : "", CP_COR_TEXTO_BRANCO);

            cy += 32;
            gui_retangulo(cx, cy, 135, 26, painel->novo_nivel_admin ? CP_COR_HOVER : CP_COR_CARD);
            gui_borda(cx, cy, 135, 26, CP_COR_ROXO_NEON);
            cp_desenhar_texto(cx + 12, cy + 5, painel->novo_nivel_admin ? "Nivel: ADMIN" : "Nivel: USER",
                      CP_COR_CIANO_NEON);

            gui_retangulo(cx + 146, cy, 150, 26, CP_COR_HOVER);
            gui_borda(cx + 146, cy, 150, 26, CP_COR_CIANO_NEON);
            cp_desenhar_texto(cx + 170, cy + 5, en ? "Save User" : "Criar Usuario", CP_COR_VERDE_NEON);
        } else {
            cp_desenhar_texto(cx, cy, en ? "Admin privilege required to add users."
                                 : "Permissao ADMIN necessaria para criar usuarios.",
                      CP_COR_TEXTO_SUAVE);
        }
    } else if (painel->aba_ativa == CP_ABA_TECLADO) {
        cp_desenhar_texto(cx, cy, en ? "Keyboard Layout & PS/2 Test" : "Layout de Teclado & Teste PS/2",
                  CP_COR_CIANO_NEON);
        cy += 26;

        int btn_w = (cw - 12) / 2;
        int abnt  = (painel->layout_teclado == FYD_LAYOUT_TECLADO_ABNT2);
        gui_retangulo(cx, cy, btn_w, 30, abnt ? CP_COR_HOVER : CP_COR_CARD);
        gui_borda(cx, cy, btn_w, 30, abnt ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
        cp_desenhar_texto(cx + 18, cy + 7, "PT-BR / ABNT2", abnt ? CP_COR_CIANO_NEON : CP_COR_TEXTO_BRANCO);

        gui_retangulo(cx + btn_w + 12, cy, btn_w, 30, !abnt ? CP_COR_HOVER : CP_COR_CARD);
        gui_borda(cx + btn_w + 12, cy, btn_w, 30, !abnt ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
        cp_desenhar_texto(cx + btn_w + 26, cy + 7, "EN-US / QWERTY", !abnt ? CP_COR_CIANO_NEON : CP_COR_TEXTO_BRANCO);

        cy += 46;
        cp_desenhar_texto(cx, cy, en ? "Type here to test keys (Backspace clears):"
                             : "Digite para testar teclas (Backspace apaga):",
                  CP_COR_TEXTO_SUAVE);
        cy += 22;
        gui_retangulo(cx, cy, cw, 30, CP_COR_INPUT_BG);
        gui_borda(cx, cy, cw, 30, CP_COR_CIANO_NEON);
        cp_desenhar_texto(cx + 10, cy + 7, painel->teste_teclado, CP_COR_VERDE_NEON);
    } else if (painel->aba_ativa == CP_ABA_IDIOMA) {
        cp_desenhar_texto(cx, cy, en ? "System Language & Region" : "Idioma e Regiao do Sistema",
                  CP_COR_CIANO_NEON);
        cy += 26;

        int btn_w = (cw - 12) / 2;
        int pt    = (painel->idioma_ativo == CP_IDIOMA_PT_BR);
        gui_retangulo(cx, cy, btn_w, 32, pt ? CP_COR_HOVER : CP_COR_CARD);
        gui_borda(cx, cy, btn_w, 32, pt ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
        cp_desenhar_texto(cx + 14, cy + 8, "Portugues (Brasil)", pt ? CP_COR_CIANO_NEON : CP_COR_TEXTO_BRANCO);

        gui_retangulo(cx + btn_w + 12, cy, btn_w, 32, !pt ? CP_COR_HOVER : CP_COR_CARD);
        gui_borda(cx + btn_w + 12, cy, btn_w, 32, !pt ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
        cp_desenhar_texto(cx + btn_w + 26, cy + 8, "English (US)", !pt ? CP_COR_CIANO_NEON : CP_COR_TEXTO_BRANCO);

        cy += 50;
        cp_desenhar_texto(cx, cy, en ? "Locale : en_US.UTF-8 (Salvador / TZ)"
                             : "Regiao : pt_BR (Salvador - Bahia)",
                  CP_COR_TEXTO_SUAVE);
    } else if (painel->aba_ativa == CP_ABA_VIDEO_IDX) {
        cp_desenhar_texto(cx, cy, en ? "Screen Resolution (VESA FB)" : "Resolucao de Video (VESA FB)",
                  CP_COR_CIANO_NEON);
        cy += 26;

        cp_desenhar_texto(cx, cy, en ? "Select target resolution:" : "Escolha a resolucao desejada:",
                  CP_COR_TEXTO_SUAVE);
        cy += 24;

        int col_gap = 12;
        int row_gap = 12;
        int btn_w = (cw - col_gap) / 2;
        int btn_h = 34;

        for (int i = 0; i < CP_TOTAL_MODOS_VIDEO; i++) {
            int col = i % 2;
            int row = i / 2;
            int bx = cx + col * (btn_w + col_gap);
            int by = cy + row * (btn_h + row_gap);
            int ativa = ((int)fb_largura == g_modos_video[i].largura &&
                         (int)fb_altura  == g_modos_video[i].altura);

            gui_retangulo(bx, by, btn_w, btn_h, ativa ? CP_COR_HOVER : CP_COR_CARD);
            gui_borda(bx, by, btn_w, btn_h, ativa ? CP_COR_CIANO_NEON : CP_COR_BORDA_SUTIL);
            cp_desenhar_texto(bx + 16, by + 9, g_modos_video[i].rotulo,
                      ativa ? CP_COR_VERDE_NEON : CP_COR_TEXTO_BRANCO);
        }

        /* Imagem de fundo: previa BMP/PNG/JPG, aplicar, padrao */
        int fundo_y = cy + 148;
        cp_desenhar_texto(cx, fundo_y - 20, "Imagem de fundo do desktop:",
                          CP_COR_CIANO_NEON);
        fyd_fundo_desenhar_previa(cx, fundo_y, 176, 99);
        gui_borda(cx, fundo_y, 176, 99, CP_COR_BORDA_SUTIL);
        const char *fundo_btns[6] = { "Arquivo", "BMP", "PNG", "JPG",
                                      "Aplicar fundo", "Padrao" };
        int fb_x = cx + 188, fb_w = (cw - 188 - 8) / 2;
        for (int i = 0; i < 6; i++) {
            int bx = fb_x + (i % 2) * (fb_w + 8);
            int by = fundo_y + (i / 2) * 32;
            int bw2 = (i >= 4) ? fb_w : fb_w;
            gui_retangulo(bx, by, bw2, 26, CP_COR_CARD);
            gui_borda(bx, by, bw2, 26,
                      i == 4 ? CP_COR_VERDE_NEON : CP_COR_BORDA_SUTIL);
            cp_desenhar_texto(bx + 10, by + 6, fundo_btns[i],
                              i == 4 ? CP_COR_VERDE_NEON : CP_COR_TEXTO_BRANCO);
        }
        gui_texto_limite(cx, fundo_y + 104, fyd_fundo_estado(),
                         CP_COR_TEXTO_SUAVE, cw);
    }

    if (painel->aba_ativa >= 4) {
        const char *linhas[4][5] = {
          {"Perfil isolado por uid/fydperm","Outro usuario nao le nem lista","Admin acessa com auditoria","Bloqueio de tela com senha","Inatividade padrao: 10 min"},
          {"Rede: use status_rede no commandas","DHCP/ping disponiveis","Som: driver quando presente","Sem promessa de hardware ausente","Mudanca sensivel pede confirmacao"},
          {"fydb: usuarios/config/auditoria","Neuralese: comando neuralese","fydelisbot: comando fydai","Monitor registra falhas","Memoria Neuralese no fydb"},
          {"Auditoria somente admin","Cadeia SHA-256 verificavel","Login/bloqueio/criacao registrados","Diagnostico: versao + fydelisbot + fydb","Atualizacoes: manual, sem publicar"}
        };
        cp_desenhar_texto(cx,cy,abas_rotulos[painel->aba_ativa],CP_COR_CIANO_NEON);
        for(int i=0;i<5;i++)cp_desenhar_texto(cx,cy+34+i*28,linhas[painel->aba_ativa-4][i],CP_COR_TEXTO_BRANCO);
        if(painel->aba_ativa==7){char buf[64];size_t p=0;const char*pre="Eventos: ";while(pre[p]){buf[p]=pre[p];p++;}
          uint64_t n=audit_contar();char tmp[24];int t=0;if(!n)tmp[t++]='0';while(n){tmp[t++]='0'+n%10;n/=10;}while(t)buf[p++]=tmp[--t];buf[p]=0;
          cp_desenhar_texto(cx,cy+190,buf,CP_COR_VERDE_NEON);}
    }
    gui_retangulo(px + 2, py + ph - 22, pw - 4, 20, CP_COR_PAINEL);
    cp_desenhar_texto(cx, py + ph - 18, painel->msg_status, CP_COR_CIANO_NEON);
}

int control_panel_processar_clique(PainelControleWin7 *painel, int mx, int my) {
    if (!painel || !painel->aberta) return 0;

    int px = painel->x;
    int py = painel->y;
    int pw = painel->w;
    int ph = painel->h;

    if (!cp_ponto_no_retangulo(mx, my, px, py, pw, ph)) return 0;

    if (cp_ponto_no_retangulo(mx, my, px + pw - 26, py + 5, 20, 20)) {
        painel->aberta = 0;
        return 1;
    }

    if (cp_ponto_no_retangulo(mx, my, px, py, pw - 30, 30)) {
        painel->arrastando = 1;
        painel->drag_off_x = mx - px;
        painel->drag_off_y = my - py;
        return 1;
    }

    int corpo_y = py + 32;
    int nav_w   = (pw < 560) ? 156 : 188;

    for (int i = 0; i < 8; i++) {
        int by = corpo_y + 38 + (i * 40);
        if (cp_ponto_no_retangulo(mx, my, px + 10, by, nav_w - 18, 32)) {
            painel->aba_ativa = i;
            return 1;
        }
    }

    int cx = px + nav_w + 18;
    int cy = corpo_y + 14;
    int cw = pw - nav_w - 32;

    if (painel->aba_ativa == CP_ABA_SESSAO) {
        int lock_y = cy + 118;
        if (cp_ponto_no_retangulo(mx, my, cx, lock_y, 175, 30)) {
            fyd_sessao_bloquear();
            painel->aberta = 0;
            painel->travar_solicitado = 1;
            return 1;
        }

        if (fydperm_pode_cadastrar_usuario()) {
            int cad_y = lock_y + 64;
            if (cp_ponto_no_retangulo(mx, my, cx + 48, cad_y, 124, 24)) {
                painel->campo_cadastro = 0; return 1;
            }
            if (cp_ponto_no_retangulo(mx, my, cx + 228, cad_y, 124, 24)) {
                painel->campo_cadastro = 1; return 1;
            }
            int btn_row_y = cad_y + 32;
            if (cp_ponto_no_retangulo(mx, my, cx, btn_row_y, 135, 26)) {
                painel->novo_nivel_admin = !painel->novo_nivel_admin; return 1;
            }
            if (cp_ponto_no_retangulo(mx, my, cx + 146, btn_row_y, 150, 26)) {
                FydPermNivel nv = painel->novo_nivel_admin ? FYD_PERM_ADMIN : FYD_PERM_USUARIO;
                int rc = auth_registrar_usuario(painel->novo_user, painel->novo_pass, nv);
                if (rc == 0) {
                    cp_mem_zerar(painel->novo_user, sizeof(painel->novo_user));
                    cp_mem_zerar(painel->novo_pass, sizeof(painel->novo_pass));
                    cp_str_copy(painel->msg_status, "Usuario criado com sucesso!", sizeof(painel->msg_status));
                } else {
                    cp_str_copy(painel->msg_status, "Falha ao criar usuario (verifique dados)", sizeof(painel->msg_status));
                }
                return 1;
            }
        }
    } else if (painel->aba_ativa == CP_ABA_TECLADO) {
        int btn_y = cy + 26;
        int btn_w = (cw - 12) / 2;
        if (cp_ponto_no_retangulo(mx, my, cx, btn_y, btn_w, 30)) {
            painel->layout_teclado = FYD_LAYOUT_TECLADO_ABNT2;
            cp_str_copy(painel->msg_status, "Layout ativo: PT-BR / ABNT2", sizeof(painel->msg_status));
            return 1;
        }
        if (cp_ponto_no_retangulo(mx, my, cx + btn_w + 12, btn_y, btn_w, 30)) {
            painel->layout_teclado = FYD_LAYOUT_TECLADO_US;
            cp_str_copy(painel->msg_status, "Layout ativo: EN-US / QWERTY", sizeof(painel->msg_status));
            return 1;
        }
    } else if (painel->aba_ativa == CP_ABA_IDIOMA) {
        int btn_y = cy + 26;
        int btn_w = (cw - 12) / 2;
        if (cp_ponto_no_retangulo(mx, my, cx, btn_y, btn_w, 32)) {
            painel->idioma_ativo = CP_IDIOMA_PT_BR;
            cp_str_copy(painel->msg_status, "Idioma alterado para Portugues (Brasil)", sizeof(painel->msg_status));
            return 1;
        }
        if (cp_ponto_no_retangulo(mx, my, cx + btn_w + 12, btn_y, btn_w, 32)) {
            painel->idioma_ativo = CP_IDIOMA_EN_US;
            cp_str_copy(painel->msg_status, "Language changed to English (US)", sizeof(painel->msg_status));
            return 1;
        }
    } else if (painel->aba_ativa == CP_ABA_VIDEO_IDX) {
        int grid_y = cy + 50;
        int col_gap = 12;
        int row_gap = 12;
        int btn_w = (cw - col_gap) / 2;
        int btn_h = 34;

        for (int i = 0; i < CP_TOTAL_MODOS_VIDEO; i++) {
            int col = i % 2;
            int row = i / 2;
            int bx = cx + col * (btn_w + col_gap);
            int by = grid_y + row * (btn_h + row_gap);
            if (cp_ponto_no_retangulo(mx, my, bx, by, btn_w, btn_h)) {
                cp_aplicar_resolucao(painel,
                                     g_modos_video[i].largura,
                                     g_modos_video[i].altura,
                                     g_modos_video[i].rotulo);
                return 1;
            }
        }
        int fundo_y = grid_y + 148;
        int fb_x = cx + 188, fb_w = (cw - 188 - 8) / 2;
        for (int i = 0; i < 6; i++) {
            int bx = fb_x + (i % 2) * (fb_w + 8);
            int by = fundo_y + (i / 2) * 32;
            if (cp_ponto_no_retangulo(mx, my, bx, by, fb_w, 26)) {
                if (i < 4) fyd_fundo_previa(i);
                else if (i == 4) fyd_fundo_aplicar();
                else fyd_fundo_padrao();
                cp_str_copy(painel->msg_status, fyd_fundo_estado(),
                            sizeof(painel->msg_status));
                return 1;
            }
        }
    }

    return 1;
}

void control_panel_on_key(PainelControleWin7 *painel, char tecla) {
    if (!painel || !painel->aberta) return;
    if (tecla == 27) { painel->aberta = 0; return; }

    if (painel->aba_ativa == CP_ABA_TECLADO) {
        size_t len = cp_str_len(painel->teste_teclado);
        if (tecla == '\b') {
            if (len > 0) painel->teste_teclado[len - 1] = '\0';
        } else if (tecla >= 32 && tecla <= 126 && len < sizeof(painel->teste_teclado) - 1) {
            painel->teste_teclado[len] = tecla;
            painel->teste_teclado[len + 1] = '\0';
        }
        return;
    }

    if (painel->aba_ativa == CP_ABA_SESSAO && fydperm_pode_cadastrar_usuario()) {
        if (tecla == '\t') {
            painel->campo_cadastro = !painel->campo_cadastro;
            return;
        }
        char *alvo = (painel->campo_cadastro == 0) ? painel->novo_user : painel->novo_pass;
        size_t max_c = (painel->campo_cadastro == 0)
            ? sizeof(painel->novo_user) - 1
            : sizeof(painel->novo_pass) - 1;
        size_t len = cp_str_len(alvo);
        if (tecla == '\b') {
            if (len > 0) alvo[len - 1] = '\0';
        } else if (tecla >= 32 && tecla <= 126 && len < max_c) {
            alvo[len] = tecla;
            alvo[len + 1] = '\0';
        }
    }
}
