#ifndef FYD_ENERGIA_H
#define FYD_ENERGIA_H
/* Energia ACPI (fyd_): retorna 0 se a maquina/VM recusou desligar ou
   reiniciar, para a interface avisar em vez de congelar a tela.
   Autor: Adiel Santos Fontes. */
int energia_desligar_agora(void);
int energia_reiniciar_agora(void);
const char *energia_ultimo_erro(void);
#endif
