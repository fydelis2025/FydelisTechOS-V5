/* Lixeira do FydelisTechOS (fyd_): enviar nao apaga definitivo.
   Itens ficam em /fyd/lixeira com indice JSON (nome+origem);
   restaurar devolve ao lugar, esvaziar exige confirmacao na tela.
   Autor: Adiel Santos Fontes. */
#ifndef FYD_LIXEIRA_H
#define FYD_LIXEIRA_H
#include <stddef.h>

typedef struct {
    char nome[64];    /* nome guardado dentro da lixeira */
    char origem[160]; /* caminho de onde veio */
} FydLixeiraItem;

int fyd_lixeira_enviar(const char *caminho, char *msg, size_t tam_msg);
int fyd_lixeira_listar(FydLixeiraItem *itens, int max_itens);
int fyd_lixeira_restaurar(int indice, char *msg, size_t tam_msg);
int fyd_lixeira_esvaziar(char *msg, size_t tam_msg);

#endif
