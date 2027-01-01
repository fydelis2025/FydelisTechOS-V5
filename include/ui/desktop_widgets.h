#ifndef FYDELIS_UI_DESKTOP_WIDGETS_H
#define FYDELIS_UI_DESKTOP_WIDGETS_H

#include <stdint.h>

typedef struct {
    char     cpu_vendor[16];
    int      cpu_uso_pct;
    uint32_t ram_total_mb;
    uint32_t ram_usada_mb;
    uint32_t disco_total_mb;
    int      disco_online;
} TelemetriaSistema;

void desktop_widgets_inicializar(TelemetriaSistema *tel, int largura_tela, int altura_tela);
void desktop_widgets_desenhar(int largura_tela, const TelemetriaSistema *tel);

#endif /* FYDELIS_UI_DESKTOP_WIDGETS_H */