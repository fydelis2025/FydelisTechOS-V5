#ifndef FYDAI_MONITOR_GUI_H
#define FYDAI_MONITOR_GUI_H
#include <stdint.h>
#include <stddef.h>
#include "core/fydai_monitor.h"
#define FYD_ALTURA_BARRA 32
#define FYD_TAM_BOTAO 24
#define FYD_COR_ROXO_ACCENT 0xFF9D4EDD
#define FYD_COR_BORDA_NEON 0xFF00F5D4
#define FYD_COR_BARRA_TOPO 0xFF1E0E3D
#define FYD_COR_TEXTO_PRIM 0xFFF8FAFC
#define FYD_COR_FUNDO_JANELA 0xFF160A2E
#define FYD_COR_BTN_MIN 0xFFFDE047
#define FYD_COR_BTN_MAX 0xFF00FF9C
#define FYD_COR_SEV_CRITICA 0xFFFF4D6D
#define FYD_COR_SEV_OK 0xFF00FF9C
#define FYD_COR_TEXTO_MUTED 0xFFCBD5E1

typedef struct{int32_t x,y,largura,altura,tela_largura,tela_altura,x_restaurar,y_restaurar,largura_restaurar,altura_restaurar,drag_offset_x,drag_offset_y;uint32_t visivel,minimizada,maximizada,arrastando;}FydAI_Janela;
void fydai_janela_iniciar(FydAI_Janela*,int32_t,int32_t,int32_t,int32_t,int32_t,int32_t);
void fydai_janela_minimizar(FydAI_Janela*);void fydai_janela_maximizar(FydAI_Janela*);
int fydai_janela_mouse_down(FydAI_Janela*,int32_t,int32_t);
void fydai_janela_mouse_move(FydAI_Janela*,int32_t,int32_t);
void fydai_janela_mouse_up(FydAI_Janela*);
void fydai_janela_desenhar(uint32_t*fb,int32_t fb_w,int32_t fb_h,FydAI_Janela*jan,FydAI_Monitor*mon);
#endif
