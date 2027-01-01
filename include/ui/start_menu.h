#ifndef FYDELIS_UI_START_MENU_H
#define FYDELIS_UI_START_MENU_H

#include <stdint.h>

typedef enum {
    START_MENU_ACAO_NENHUMA = 0,
    START_MENU_ACAO_EXPLORER,
    START_MENU_ACAO_APPS,
    START_MENU_ACAO_TERMINAL,
    START_MENU_ACAO_AGENDA,
    START_MENU_ACAO_SISTEMA,
    START_MENU_ACAO_CONFIG,
    START_MENU_ACAO_REDE,
    START_MENU_ACAO_CALCULADORA,
    START_MENU_ACAO_LOGS,
    START_MENU_ACAO_BROWSER,
    START_MENU_ACAO_NOTEPAD,
    START_MENU_ACAO_TRAVAR_SESSAO,
    START_MENU_ACAO_REINICIAR,
    START_MENU_ACAO_DESLIGAR,
    START_MENU_ACAO_FYDELISBOT,
    START_MENU_ACAO_NEURALESE,
    START_MENU_ACAO_FYDB,
    START_MENU_ACAO_AUDITORIA,
    START_MENU_ACAO_COMMANDAS,
    START_MENU_ACAO_WIFI,
    START_MENU_ACAO_PYTHON,
    START_MENU_ACAO_OFFICE_QT,
    START_MENU_ACAO_CONVERSOR,
    START_MENU_ACAO_ASM_STUDIO,
    START_MENU_ACAO_CAM,
    START_MENU_ACAO_CAPTURE,
    START_MENU_ACAO_MONITOR,
    START_MENU_ACAO_IMAGEM,
    START_MENU_ACAO_PAINT,
    START_MENU_ACAO_LIXEIRA,
    START_MENU_ACAO_WRITER,
    START_MENU_ACAO_CALC_OFFICE,
    START_MENU_ACAO_SLIDE
} StartMenuAcao;

typedef struct {
    int x;
    int y;
    int w;
    int h;
    int sub_x;
    int sub_y;
    int sub_w;
    int sub_h;
} StartMenuGeometria;

void          start_menu_recarregar(void);
void          start_menu_calcular_geometria(int largura_tela, int taskbar_y, StartMenuGeometria *geo);
void          start_menu_desenhar(const StartMenuGeometria *geo, int mx, int my);
StartMenuAcao start_menu_processar_clique(const StartMenuGeometria *geo, int mx, int my);
/* V5.3: contexto (usuario/relogio), busca e teclado. Teclas especiais:
   0x81 cima 0x82 baixo 0x83 esquerda 0x84 direita; Esc fecha (retorna
   START_MENU_ACAO_NENHUMA com *fechar=1). */
void start_menu_definir_contexto(const char *usuario, int admin, const char *relogio);
StartMenuAcao start_menu_on_key(int tecla, int *fechar);
void start_menu_limpar_busca(void);
int  start_menu_itens_invalidos(void);

#endif /* FYDELIS_UI_START_MENU_H */