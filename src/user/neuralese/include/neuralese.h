#ifndef NEURALESE_H
#define NEURALESE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "fyd_jparse.h"

#define NRL_VEC_DIM         8
#define NRL_MAX_NAME        64
#define NRL_MAX_TEXT        2048
#define NRL_MAX_WIRE_HEX    512
#define NRL_MAX_ARGS        8
#define FYD_NEURALESE_VERSAO "3.0"

typedef struct {
    char name[NRL_MAX_NAME];
    double data[NRL_VEC_DIM];
    int dim;
    char source_text[NRL_MAX_TEXT];
} NrlVec;

typedef struct {
    char name[NRL_MAX_NAME];
    char protocol[16];
    uint8_t mode;
    double weights[NRL_VEC_DIM];
    int weight_count;
} NrlWire;

typedef struct {
    char name[NRL_MAX_NAME];
    char wire_name[NRL_MAX_NAME];
    char sender[NRL_MAX_NAME];
    char receiver[NRL_MAX_NAME];
    uint8_t mode;
    NrlVec signal_vec;
    NrlVec weight_vec;
    char encoded_code[NRL_MAX_WIRE_HEX];
    char decoded_reply[NRL_MAX_TEXT];
    double alignment_score;
} NrlFrame;

typedef enum {
    FYD_TIPO_NULO = 0,
    FYD_TIPO_NUMERO,
    FYD_TIPO_TEXTO,
    FYD_TIPO_BOOLEANO,
    FYD_TIPO_VETOR,
    FYD_TIPO_CANAL,
    FYD_TIPO_FRAME,
    FYD_TIPO_RESPOSTA
} FydTipo;

typedef struct {
    FydTipo fyd_tipo;
    double fyd_numero;
    bool fyd_booleano;
    char fyd_texto[NRL_MAX_TEXT];
    NrlVec fyd_vetor;
    NrlWire fyd_canal;
    NrlFrame fyd_frame;
} FydValor;

typedef enum {
    FYD_EXPR_NUMERO = 0,
    FYD_EXPR_TEXTO,
    FYD_EXPR_BOOLEANO,
    FYD_EXPR_VARIAVEL,
    FYD_EXPR_VETOR_LITERAL,
    FYD_EXPR_BINARIA,
    FYD_EXPR_UNARIA,
    FYD_EXPR_CHAMADA,
    FYD_EXPR_ENVIO
} FydExprTipo;

typedef struct FydExpr {
    FydExprTipo fyd_tipo;
    int fyd_linha;
    char fyd_nome[NRL_MAX_NAME];
    char fyd_operador[8];
    char fyd_texto[NRL_MAX_TEXT];
    double fyd_numero;
    bool fyd_booleano;
    double fyd_literais[NRL_VEC_DIM];
    int fyd_qtd_literais;
    struct FydExpr *fyd_esq;
    struct FydExpr *fyd_dir;
    struct FydExpr *fyd_args[NRL_MAX_ARGS];
    int fyd_qtd_args;
    char fyd_emissor[NRL_MAX_NAME];
    char fyd_receptor[NRL_MAX_NAME];
} FydExpr;

typedef enum {
    FYD_STMT_DECLARAR = 0,
    FYD_STMT_ATRIBUIR,
    FYD_STMT_CANAL,
    FYD_STMT_SE,
    FYD_STMT_REPITA,
    FYD_STMT_ENQUANTO,
    FYD_STMT_FUNCAO,
    FYD_STMT_RETORNAR,
    FYD_STMT_RETORNO_FINAL,
    FYD_STMT_EXPRESSAO,
    FYD_STMT_IMPORTAR
} FydStmtTipo;

typedef struct FydStmt {
    FydStmtTipo fyd_tipo;
    int fyd_linha;
    char fyd_nome[NRL_MAX_NAME];
    char fyd_tipo_declarado[24];
    char fyd_texto[NRL_MAX_TEXT];
    FydExpr *fyd_expr;
    FydExpr *fyd_expr2;
    struct FydStmt *fyd_bloco;
    struct FydStmt *fyd_senao;
    struct FydStmt *fyd_proximo;
    char fyd_parametros[NRL_MAX_ARGS][NRL_MAX_NAME];
    int fyd_qtd_parametros;
    NrlWire fyd_canal;
} FydStmt;

typedef struct {
    FydStmt *fyd_programa;
    bool trace_mode;
    bool mock_mode;
    char fyd_arquivo[1024];
    char fyd_pasta_projeto[1024];
    char fyd_trace_html[1024];
} NrlRuntime;

void nrl_vec_embed_text(const char *text, NrlVec *out);
void nrl_vec_scale(const NrlVec *a, double s, NrlVec *out);
void nrl_vec_add(const NrlVec *a, const NrlVec *b, NrlVec *out);
void nrl_vec_sub(const NrlVec *a, const NrlVec *b, NrlVec *out);
void nrl_vec_hadamard(const NrlVec *a, const NrlVec *b, NrlVec *out);
double nrl_vec_cosine_sim(const NrlVec *a, const NrlVec *b);
void nrl_vec_format(const NrlVec *v, char *buf, size_t max);

void nrl_wire_encode_frame(const NrlWire *wire, const NrlVec *sig, const NrlVec *w, NrlFrame *out);
bool nrl_wire_decode_frame(const char *wire_code, NrlFrame *out);

void nrl_runtime_init(NrlRuntime *rt);
bool nrl_parse_file_source(NrlRuntime *rt, const char *src, char *err, size_t err_max);
int nrl_run(NrlRuntime *rt);

size_t nrl_json_escape(const char *src, char *dst, size_t dst_max);
bool nrl_extract_json_field(const char *raw_json, size_t len, const char *field, char *out, size_t max);

#endif /* NEURALESE_H */
