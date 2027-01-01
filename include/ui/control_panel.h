#ifndef FYDELIS_UI_CONTROL_PANEL_H
#define FYDELIS_UI_CONTROL_PANEL_H

#include <stdint.h>

#define CP_ABA_SESSAO   0
#define CP_ABA_TECLADO  1
#define CP_ABA_IDIOMA   2

#define CP_IDIOMA_PT_BR 0
#define CP_IDIOMA_EN_US 1

typedef struct {
    int  aberta;
    int  x, y, w, h;
    int  arrastando;
    int  drag_off_x;
    int  drag_off_y;
    int  aba_ativa;
    int  layout_teclado;
    int  idioma_ativo;
    int  travar_solicitado;
    char teste_teclado[36];
    char novo_user[20];
    char novo_pass[20];
    int  novo_nivel_admin;
    int  campo_cadastro;
    char msg_status[52];
} PainelControleWin7;

void control_panel_inicializar(PainelControleWin7 *painel);
void control_panel_ajustar_resolucao(PainelControleWin7 *painel, int L, int A, int taskbar_h);
void control_panel_abrir(PainelControleWin7 *painel, int L, int A, int taskbar_h);
void control_panel_desenhar(const PainelControleWin7 *painel);
int  control_panel_processar_clique(PainelControleWin7 *painel, int mx, int my);
void control_panel_on_key(PainelControleWin7 *painel, char tecla);

#endif /* FYDELIS_UI_CONTROL_PANEL_H */