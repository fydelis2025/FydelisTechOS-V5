/* JSON padrao do FydelisTechOS (fyd_): parser/validador leve em C,
   freestanding, sem executar conteudo. Usado pela Neuralese, pela
   configuracao do desktop (fundo) e disponivel para aplicativos.
   Erro sempre com posicao (byte, linha, coluna). Autor: Adiel Santos Fontes. */
#ifndef FYD_JSON_H
#define FYD_JSON_H
#include <stddef.h>

typedef struct {
    int pos;      /* byte onde o erro foi encontrado (0-based) */
    int linha;    /* 1-based */
    int coluna;   /* 1-based */
    char msg[64];
} FydJsonErro;

/* 0 = JSON valido (qualquer raiz: objeto, lista, texto, numero,
   true/false/null). -1 = invalido; erro preenchido se nao for NULL. */
int fyd_json_validar(const char *dados, size_t tam, FydJsonErro *erro);

/* Le um campo texto do objeto raiz. 0 ok, -1 invalido, -2 nao achou,
   -3 campo nao e texto. O conteudo e dado: nunca vira comando. */
int fyd_json_obter_texto(const char *dados, size_t tam, const char *chave,
                         char *saida, size_t tam_saida, FydJsonErro *erro);

/* Le um campo numero inteiro do objeto raiz. */
int fyd_json_obter_numero(const char *dados, size_t tam, const char *chave,
                          long *saida, FydJsonErro *erro);

/* Escapa texto para colocar entre aspas num JSON. Retorna bytes
   escritos (sem o NUL) ou -1 se nao couber. */
int fyd_json_escapar(const char *texto, char *saida, size_t tam_saida);

#endif
