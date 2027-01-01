#ifndef FYD_JPARSE_H
#define FYD_JPARSE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define FJPARSE_MAX_ENTRADAS 64
#define FJPARSE_MAX_CHAVE    128
#define FJPARSE_MAX_VALOR    4096

typedef enum {
    FJPARSE_TIPO_NULO = 0,
    FJPARSE_TIPO_TRUE,
    FJPARSE_TIPO_FALSE,
    FJPARSE_TIPO_NUMERO,
    FJPARSE_TIPO_STRING,
    FJPARSE_TIPO_OBJETO,
    FJPARSE_TIPO_ARRAY
} FjParse_Tipo;

typedef struct {
    char chave[FJPARSE_MAX_CHAVE];
    char valor[FJPARSE_MAX_VALOR];
    int64_t numero;
    FjParse_Tipo tipo;
} FjParse_Entrada;

typedef struct {
    const char *fonte;
    size_t comprimento;
    size_t posicao;
    int linha;
    int coluna;
    FjParse_Entrada entradas[FJPARSE_MAX_ENTRADAS];
    size_t qtd_entradas;
    bool valido;
    char mensagem_erro[128];
} FjParse;

void fjparse_inicializar(FjParse *js, const char *dados, size_t tam);
bool fjparse_executar(FjParse *js);
const char* fjparse_buscar_string(FjParse *js, const char *chave);
int64_t fjparse_buscar_numero(FjParse *js, const char *chave, int64_t padrao);
bool fjparse_buscar_bool(FjParse *js, const char *chave, bool padrao);
const FjParse_Entrada* fjparse_buscar_aninhado(FjParse *js, const char *caminho);
const char* fjparse_localizar_subobjeto(FjParse *js, const char *chave, size_t *tam_saida);
size_t fjparse_contar(FjParse *js);
const FjParse_Entrada* fjparse_obter_entrada(FjParse *js, size_t indice);
const char* fjparse_erro(FjParse *js);
void fjparse_posicao_erro(FjParse *js, int *linha, int *coluna);

#endif /* FYD_JPARSE_H */
