#ifndef FYDELIS_APPS_H
#define FYDELIS_APPS_H

#include <stdint.h>

// Primitivas gráficas exportadas pelo compositor (kernel/exec.c)
extern void gui_retangulo(int x, int y, int w, int h, uint32_t cor);
extern void gui_borda(int x, int y, int w, int h, uint32_t cor);
extern void gui_texto(int x, int y, const char *str, uint32_t cor);
/* Fonte padrao Fydelis UI: medir antes de desenhar, cortar no limite. */
extern int  gui_texto_largura(const char *str);
extern void gui_texto_limite(int x, int y, const char *str, uint32_t cor, int largura_max);
extern void gui_texto_titulo(int x, int y, const char *str, uint32_t cor);
extern void gui_texto_fixo(int x, int y, const char *str, uint32_t cor, int passo);

// Categorias oficiais do Menu Iniciar
typedef enum {
    CAT_ACESSORIOS = 0,
    CAT_SISTEMA    = 1,
    CAT_REDE       = 2,
    CAT_MULTIMIDIA = 3
} AppCategoria;

// Estrutura descritora de um aplicativo nativo
typedef struct {
    const char  *nome;
    AppCategoria categoria;
    int          aberta;
    int          x, y, w, h;
    void (*abrir)(void);
    void (*desenhar)(void);
    void (*on_click)(int rel_x, int rel_y);
    void (*on_key)(char tecla);
} FydelisApp;

// Instâncias dos aplicativos nativos
extern FydelisApp app_calculadora;
extern FydelisApp app_visualizador_logs;
extern FydelisApp app_explorer;
extern FydelisApp app_browser;
extern FydelisApp app_notepad;
extern FydelisApp app_conversor, app_asm_studio, app_cam, app_capture;
extern FydelisApp app_monitor, app_imagem, app_paint, app_lixeira;
extern FydelisApp app_writer, app_calc, app_slide;
extern FydelisApp *fyd_apps_novos[8];
void fyd_paint_arrastar(int mx, int my, int botao);

// Controles de minimizar/restaurar na barra de tarefas
extern void notepad_alternar_minimizar(void);
extern int  notepad_esta_minimizado(void);

#endif
