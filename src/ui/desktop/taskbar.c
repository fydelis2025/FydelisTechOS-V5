#include "ui/taskbar.h"
#include "core/exec.h"
#include "icones.h"
#include "fontes_ui.h"
#include <stdint.h>
#include <stddef.h>

#define TB_COR_PAINEL       0xFF1E0E3D
#define TB_COR_PAINEL_SEC   0xFF160A2E
#define TB_COR_CARD         0xFF281352
#define TB_COR_INPUT_BG     0xFF160A2E
#define TB_COR_HOVER        0xFF3B1D75
#define TB_COR_ROXO_NEON    0xFF9D4EDD
#define TB_COR_ROXO_CLARO   0xFFC77DFF
#define TB_COR_CIANO_NEON   0xFF00F5D4
#define TB_COR_VERDE_NEON   0xFF00FF9C
#define TB_COR_VERMELHO     0xFFFF4D6D
#define TB_COR_TEXTO        0xFFF8FAFC
#define TB_COR_SUAVE        0xFFCBD5E1
#define TB_COR_BORDA_SUTIL  0xFF4C2889

extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;

enum {
    TB_MODO_SISTEMA = 1,
    TB_MODO_APPS    = 3,
    TB_MODO_CONFIG  = 4
};

extern void gui_texto(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
static void tb_desenhar_texto(int x, int y, const char *str, uint32_t cor) {
    gui_texto(x, y, str, cor);  /* fonte padrao Fydelis UI */
}

static int tb_dentro(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < (rx + rw) && py >= ry && py < (ry + rh));
}

static void tb_formatar_2dig(uint8_t val, char *out) {
    out[0] = (char)('0' + ((val / 10) % 10));
    out[1] = (char)('0' + (val % 10));
}

void taskbar_systray_desenhar(const TaskbarEstado *est) {
    if (!est || est->largura_tela <= 0 || est->altura_tela <= 0 || !est->dt) return;

    int L = est->largura_tela;
    int taskbar_y = est->altura_tela - TASKBAR_ALTURA;
    int tray_w = TASKBAR_SYSTRAY_W;
    int tray_h = TASKBAR_ALTURA - 6;
    int tray_x = L - tray_w - 8;
    int tray_y = taskbar_y + 3;

    int hover_tray = tb_dentro(est->mouse_x, est->mouse_y, tray_x, tray_y, tray_w, tray_h);

    gui_retangulo(tray_x, tray_y, tray_w, tray_h, hover_tray ? TB_COR_HOVER : TB_COR_PAINEL_SEC);
    gui_borda(tray_x, tray_y, tray_w, tray_h, hover_tray ? TB_COR_CIANO_NEON : TB_COR_BORDA_SUTIL);

    int ico_y = tray_y + 6;

    /* 0. fydelisbot (IA do sistema, sempre carregado no systray) */
    int bot_x = tray_x + 6;
    gpu_desenhar_icone(icone_sistema, bot_x, ico_y, ICONE_TAM, ICONE_TAM);
    uint32_t cor_bot = TB_COR_VERMELHO;
    if (est->fydelisbot_estado == 1) cor_bot = TB_COR_VERDE_NEON;
    else if (est->fydelisbot_estado == 2) cor_bot = TB_COR_ROXO_CLARO;
    else if (est->fydelisbot_estado == 3) cor_bot = 0xFFFFC300U;
    gui_retangulo(bot_x + ICONE_TAM - 4, ico_y + ICONE_TAM - 4, 5, 5, cor_bot);
    tb_desenhar_texto(bot_x + 22, tray_y + 9, "bot", cor_bot);

    /* 0b. Camera: LED vermelho + CAM so com streaming real */
    int cam_x = tray_x + 54;
    gui_retangulo(cam_x, ico_y + 3, 12, 12,
                  est->camera_estado ? TB_COR_VERMELHO : TB_COR_BORDA_SUTIL);
    tb_desenhar_texto(cam_x + 15, tray_y + 9, "CAM",
                      est->camera_estado ? TB_COR_VERMELHO : TB_COR_SUAVE);

    /* 1. Rede cabeada */
    int eth_x = tray_x + 106;
    gpu_desenhar_icone(icone_ethernet, eth_x, ico_y, ICONE_TAM, ICONE_TAM);
    gui_retangulo(eth_x + ICONE_TAM - 4, ico_y + ICONE_TAM - 4, 5, 5,
                  est->link_rede_ativo ? TB_COR_VERDE_NEON : TB_COR_ROXO_CLARO);

    /* 2. Wi-Fi */
    int wifi_x = eth_x + 26;
    gpu_desenhar_icone(icone_wifi, wifi_x, ico_y, ICONE_TAM, ICONE_TAM);

    /* 3. Bluetooth */
    int bt_x = wifi_x + 26;
    gpu_desenhar_icone(icone_bluetooth, bt_x, ico_y, ICONE_TAM, ICONE_TAM);
    uint32_t cor_led_bt = TB_COR_BORDA_SUTIL;
    if (est->bt_estado == 2)      cor_led_bt = TB_COR_VERDE_NEON;
    else if (est->bt_estado == 1) cor_led_bt = TB_COR_CIANO_NEON;
    gui_retangulo(bt_x + ICONE_TAM - 4, ico_y + ICONE_TAM - 4, 5, 5, cor_led_bt);

    /* 4. Audio */
    int aud_x = bt_x + 26;
    gpu_desenhar_icone(icone_audio, aud_x, ico_y, ICONE_TAM, ICONE_TAM);
    uint32_t cor_led_aud = TB_COR_BORDA_SUTIL;
    if (est->audio_estado == 1)      cor_led_aud = TB_COR_VERDE_NEON;
    else if (est->audio_estado == 2) cor_led_aud = TB_COR_VERMELHO;
    gui_retangulo(aud_x + ICONE_TAM - 4, ico_y + ICONE_TAM - 4, 5, 5, cor_led_aud);

    /* 5. Disco ATA */
    int disk_x = aud_x + 26;
    gpu_desenhar_icone(icone_disco, disk_x, ico_y, ICONE_TAM, ICONE_TAM);
    gui_retangulo(disk_x + ICONE_TAM - 4, ico_y + ICONE_TAM - 4, 5, 5,
                  est->disco_detectado ? TB_COR_VERDE_NEON : TB_COR_VERMELHO);

    /* Divisor e relogio/data */
    int sep_x = disk_x + 26;
    gui_retangulo(sep_x, tray_y + 5, 1, tray_h - 10, TB_COR_BORDA_SUTIL);

    char hora_str[8];
    char data_str[12];

    tb_formatar_2dig(est->dt->hora, &hora_str[0]);
    hora_str[2] = ':';
    tb_formatar_2dig(est->dt->min, &hora_str[3]);
    hora_str[5] = '\0';

    tb_formatar_2dig(est->dt->dia, &data_str[0]);
    data_str[2] = '/';
    tb_formatar_2dig(est->dt->mes, &data_str[3]);
    data_str[5] = '/';
    data_str[6] = '2';
    data_str[7] = '0';
    tb_formatar_2dig(est->dt->ano, &data_str[8]);
    data_str[10] = '\0';

    int relogio_x = sep_x + 12;
    tb_desenhar_texto(relogio_x + (gui_texto_largura(data_str) - gui_texto_largura(hora_str)) / 2, tray_y + 1, hora_str, TB_COR_TEXTO);
    tb_desenhar_texto(relogio_x, tray_y + 16, data_str, TB_COR_SUAVE);
}

void taskbar_desenhar(const TaskbarEstado *est) {
    if (!est || est->largura_tela <= 0 || est->altura_tela <= 0) return;

    int L = est->largura_tela;
    int taskbar_y = est->altura_tela - TASKBAR_ALTURA;
    int btn_f_x = 8;
    int btn_f_y = taskbar_y + 3;
    int btn_f_w = 42;
    int btn_f_h = 32;

    gui_retangulo(0, taskbar_y, L, TASKBAR_ALTURA, TB_COR_PAINEL);
    gui_retangulo(0, taskbar_y, L, 2, TB_COR_CIANO_NEON);

    /* Botao [F] Menu Iniciar */
    gui_retangulo(btn_f_x, btn_f_y, btn_f_w, btn_f_h, est->menu_aberto ? TB_COR_HOVER : TB_COR_CARD);
    gui_borda(btn_f_x, btn_f_y, btn_f_w, btn_f_h, est->menu_aberto ? TB_COR_CIANO_NEON : TB_COR_ROXO_NEON);
    gpu_desenhar_icone(icone_fydelis_f, btn_f_x + 11, btn_f_y + 6, ICONE_TAM, ICONE_TAM);

    /* Aba da janela principal */
    int tab_x = btn_f_x + btn_f_w + 10;
    gui_retangulo(tab_x, btn_f_y + 1, 185, 30, est->janela_principal_aberta ? TB_COR_HOVER : TB_COR_INPUT_BG);
    gui_borda(tab_x, btn_f_y + 1, 185, 30, est->janela_principal_aberta ? TB_COR_CIANO_NEON : TB_COR_BORDA_SUTIL);

    const char *rotulo_aba = "Painel do Sistema";
    if (est->modo_janela_principal == TB_MODO_APPS)        rotulo_aba = "Aplicativos";
    else if (est->modo_janela_principal == TB_MODO_CONFIG) rotulo_aba = "Configuracoes";
    tb_desenhar_texto(tab_x + 14, btn_f_y + 8, rotulo_aba, TB_COR_TEXTO);

    int term_btn_w = 132;
    int term_btn_x = L - TASKBAR_SYSTRAY_W - term_btn_w - 16;
    int prox_tab_x = tab_x + 193;

    if (est->explorer_aberta && (prox_tab_x + 124 < term_btn_x)) {
        int ativo = !est->explorer_minimizada;
        gui_retangulo(prox_tab_x, btn_f_y + 1, 120, 30, ativo ? TB_COR_HOVER : TB_COR_INPUT_BG);
        gui_borda(prox_tab_x, btn_f_y + 1, 120, 30, ativo ? TB_COR_CIANO_NEON : TB_COR_ROXO_NEON);
        gpu_desenhar_icone(icone_pasta_aberta, prox_tab_x + 8, btn_f_y + 6, ICONE_TAM, ICONE_TAM);
        tb_desenhar_texto(prox_tab_x + 32, btn_f_y + 8, "Explorer", TB_COR_TEXTO);
        prox_tab_x += 126;
    }

    if (est->browser_aberta && (prox_tab_x + 124 < term_btn_x)) {
        int ativo = !est->browser_minimizada;
        gui_retangulo(prox_tab_x, btn_f_y + 1, 120, 30, ativo ? TB_COR_HOVER : TB_COR_INPUT_BG);
        gui_borda(prox_tab_x, btn_f_y + 1, 120, 30, ativo ? TB_COR_CIANO_NEON : TB_COR_ROXO_NEON);
        gpu_desenhar_icone(icone_ethernet, prox_tab_x + 8, btn_f_y + 6, ICONE_TAM, ICONE_TAM);
        tb_desenhar_texto(prox_tab_x + 32, btn_f_y + 8, "Browser", TB_COR_TEXTO);
        prox_tab_x += 126;
    }

    if (est->notepad_aberta && (prox_tab_x + 124 < term_btn_x)) {
        int ativo = !est->notepad_minimizada;
        gui_retangulo(prox_tab_x, btn_f_y + 1, 120, 30, ativo ? TB_COR_HOVER : TB_COR_INPUT_BG);
        gui_borda(prox_tab_x, btn_f_y + 1, 120, 30, ativo ? TB_COR_CIANO_NEON : TB_COR_ROXO_NEON);
        gpu_desenhar_icone(icone_arquivo, prox_tab_x + 8, btn_f_y + 6, ICONE_TAM, ICONE_TAM);
        tb_desenhar_texto(prox_tab_x + 32, btn_f_y + 8, "Notes", TB_COR_TEXTO);
        prox_tab_x += 126;
    }

    taskbar_systray_desenhar(est);

    /* Botao FydelTerm */
    gui_retangulo(term_btn_x, btn_f_y + 1, term_btn_w, 30, TB_COR_CARD);
    gui_borda(term_btn_x, btn_f_y + 1, term_btn_w, 30, TB_COR_ROXO_NEON);
    gpu_desenhar_icone(icone_terminal, term_btn_x + 8, btn_f_y + 6, ICONE_TAM, ICONE_TAM);
    tb_desenhar_texto(term_btn_x + 34, btn_f_y + 8, "FydelTerm", TB_COR_VERDE_NEON);
}

TaskbarAcao taskbar_processar_clique(const TaskbarEstado *est, int mx, int my) {
    if (!est || est->largura_tela <= 0 || est->altura_tela <= 0) return TASKBAR_ACAO_NENHUMA;

    int L = est->largura_tela;
    int taskbar_y = est->altura_tela - TASKBAR_ALTURA;
    if (my < taskbar_y) return TASKBAR_ACAO_NENHUMA;

    int btn_f_x = 8;
    int btn_f_y = taskbar_y + 3;
    int btn_f_w = 42;
    int btn_f_h = 32;

    if (tb_dentro(mx, my, btn_f_x, btn_f_y, btn_f_w, btn_f_h)) {
        return TASKBAR_ACAO_MENU_INICIAR;
    }

    int tab_x = btn_f_x + btn_f_w + 10;
    if (tb_dentro(mx, my, tab_x, btn_f_y + 1, 185, 30)) {
        return TASKBAR_ACAO_JANELA_PRINCIPAL;
    }

    int term_btn_w = 132;
    int term_btn_x = L - TASKBAR_SYSTRAY_W - term_btn_w - 16;
    int tray_x     = L - TASKBAR_SYSTRAY_W - 8;

    if (tb_dentro(mx, my, tray_x, btn_f_y, TASKBAR_SYSTRAY_W, 32)) {
        int eth_ico_x  = tray_x + 106;
        int wifi_ico_x = tray_x + 132;
        if (tb_dentro(mx, my, tray_x + 2, btn_f_y, 48, 32)) {
            return TASKBAR_ACAO_FYDELISBOT;
        }

        if (tb_dentro(mx, my, eth_ico_x - 2, btn_f_y, 26, 32)) {
            return TASKBAR_ACAO_SYSTRAY_ETH;
        }
        if (tb_dentro(mx, my, wifi_ico_x - 2, btn_f_y, 26, 32)) {
            return TASKBAR_ACAO_SYSTRAY_WIFI;
        }
        return TASKBAR_ACAO_SYSTRAY_CONFIG;
    }

    if (tb_dentro(mx, my, term_btn_x, btn_f_y + 1, term_btn_w, 30)) {
        return TASKBAR_ACAO_ABRIR_TERMINAL;
    }

    int prox_tab_x = tab_x + 193;
    if (est->explorer_aberta && (prox_tab_x + 124 < term_btn_x)) {
        if (tb_dentro(mx, my, prox_tab_x, btn_f_y + 1, 120, 30)) {
            return TASKBAR_ACAO_APP_EXPLORER;
        }
        prox_tab_x += 126;
    }

    if (est->browser_aberta && (prox_tab_x + 124 < term_btn_x)) {
        if (tb_dentro(mx, my, prox_tab_x, btn_f_y + 1, 120, 30)) {
            return TASKBAR_ACAO_APP_BROWSER;
        }
        prox_tab_x += 126;
    }

    if (est->notepad_aberta && (prox_tab_x + 124 < term_btn_x)) {
        if (tb_dentro(mx, my, prox_tab_x, btn_f_y + 1, 120, 30)) {
            return TASKBAR_ACAO_APP_NOTEPAD;
        }
        prox_tab_x += 126;
    }

    return TASKBAR_ACAO_NENHUMA;
}
