#ifndef FYDELIS_UI_TASKBAR_H
#define FYDELIS_UI_TASKBAR_H

#include <stdint.h>

#define TASKBAR_ALTURA      38
#define TASKBAR_SYSTRAY_W   374

typedef struct {
    uint8_t seg;
    uint8_t min;
    uint8_t hora;
    uint8_t dia;
    uint8_t mes;
    uint8_t ano;
} TaskbarDataHora;

typedef struct {
    int  largura_tela;
    int  altura_tela;
    int  menu_aberto;
    int  janela_principal_aberta;
    int  modo_janela_principal;
    int  link_rede_ativo;
    int  disco_detectado;
    int  bt_estado;
    int  audio_estado;
    int  explorer_aberta;
    int  explorer_minimizada;
    int  browser_aberta;
    int  browser_minimizada;
    int  notepad_aberta;
    int  notepad_minimizada;
    int  fydelisbot_estado; /*0 erro 1 ativo 2 pausado 3 alerta*/
    int  camera_estado; /*1 so com streaming UVC real (LED CAM)*/
    int  mouse_x;
    int  mouse_y;
    const TaskbarDataHora *dt;
} TaskbarEstado;

typedef enum {
    TASKBAR_ACAO_NENHUMA = 0,
    TASKBAR_ACAO_MENU_INICIAR,
    TASKBAR_ACAO_JANELA_PRINCIPAL,
    TASKBAR_ACAO_APP_EXPLORER,
    TASKBAR_ACAO_APP_BROWSER,
    TASKBAR_ACAO_APP_NOTEPAD,
    TASKBAR_ACAO_SYSTRAY_ETH,
    TASKBAR_ACAO_SYSTRAY_WIFI,
    TASKBAR_ACAO_SYSTRAY_CONFIG,
    TASKBAR_ACAO_ABRIR_TERMINAL,
    TASKBAR_ACAO_FYDELISBOT
} TaskbarAcao;

void taskbar_desenhar(const TaskbarEstado *est);
void taskbar_systray_desenhar(const TaskbarEstado *est);
TaskbarAcao taskbar_processar_clique(const TaskbarEstado *est, int mx, int my);

#endif /* FYDELIS_UI_TASKBAR_H */