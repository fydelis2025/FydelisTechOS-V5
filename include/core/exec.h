#ifndef FYDELIS_CORE_EXEC_H

#define FYDELIS_CORE_EXEC_H



#include <stdint.h>

#include <stddef.h>



/* Ponto de entrada principal do ambiente grafico (chamado pelo Kernel) */

int kernel_exec_bin(void);



/* Primitivas graficas publicas exportadas para aplicativos nativos */

void gpu_desenhar_icone(const uint32_t *pixels, int x, int y, int w, int h);

void gpu_escrever_texto(const char *texto, int x, int y, uint32_t cor);



void gui_retangulo(int x, int y, int w, int h, uint32_t cor);

void gui_borda(int x, int y, int w, int h, uint32_t cor);

void gui_texto(int x, int y, const char *str, uint32_t cor);



#endif /* FYDELIS_CORE_EXEC_H */