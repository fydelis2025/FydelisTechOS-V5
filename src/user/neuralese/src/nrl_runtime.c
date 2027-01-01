#define _POSIX_C_SOURCE 200809L
#include "neuralese.h"
#include <ctype.h>
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define FYD_MAX_ITERACOES 100000
#define FYD_MAX_CHAMADAS 64
#define FYD_MAX_MODULOS 64

typedef struct FydVariavel {
    char fyd_nome[NRL_MAX_NAME];
    FydValor fyd_valor;
    struct FydVariavel *fyd_proxima;
} FydVariavel;

typedef struct FydAmbiente {
    FydVariavel *fyd_vars;
    struct FydAmbiente *fyd_pai;
} FydAmbiente;

typedef struct FydFuncao {
    char fyd_nome[NRL_MAX_NAME];
    FydStmt *fyd_decl;
    struct FydFuncao *fyd_proxima;
} FydFuncao;

typedef enum { FYD_OK = 0, FYD_RETORNO, FYD_FINAL, FYD_ERRO } FydFluxo;

typedef struct {
    NrlRuntime *fyd_rt;
    FydAmbiente fyd_global;
    FydFuncao *fyd_funcoes;
    int fyd_chamadas;
    long fyd_iteracoes;
    bool fyd_erro_mostrado;
    char *fyd_eventos[1024];
    int fyd_qtd_eventos;
    char fyd_modulos[FYD_MAX_MODULOS][PATH_MAX];
    int fyd_qtd_modulos;
    char fyd_pilha_modulos[FYD_MAX_MODULOS][PATH_MAX];
    int fyd_topo_modulos;
    char fyd_pasta_atual[PATH_MAX];
} FydContexto;

static bool fyd_avaliar(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydExpr *fyd_e, FydValor *fyd_out);
static FydFluxo fyd_executar_lista(FydContexto *fyd_ctx, FydAmbiente *fyd_amb,
                                   FydStmt *fyd_s, FydValor *fyd_retorno);

static const char *fyd_nome_tipo(FydTipo fyd_tipo) {
    switch (fyd_tipo) {
        case FYD_TIPO_NUMERO: return "numero";
        case FYD_TIPO_TEXTO: return "texto";
        case FYD_TIPO_BOOLEANO: return "booleano";
        case FYD_TIPO_VETOR: return "vetor";
        case FYD_TIPO_CANAL: return "canal";
        case FYD_TIPO_FRAME: return "frame";
        case FYD_TIPO_RESPOSTA: return "resposta";
        default: return "nulo";
    }
}

static bool fyd_erro(FydContexto *fyd_ctx, int fyd_linha, const char *fyd_msg,
                     const char *fyd_sugestao) {
    if (!fyd_ctx->fyd_erro_mostrado) {
        fprintf(stderr, "[ERRO] linha %d: %s. Sugestao: %s.\n",
                fyd_linha > 0 ? fyd_linha : 1, fyd_msg, fyd_sugestao);
        fyd_ctx->fyd_erro_mostrado = true;
    }
    return false;
}

static void fyd_trace(FydContexto *fyd_ctx, const char *fyd_fmt, ...) {
    char fyd_buf[4096];
    va_list fyd_ap;
    va_start(fyd_ap, fyd_fmt);
    vsnprintf(fyd_buf, sizeof(fyd_buf), fyd_fmt, fyd_ap);
    va_end(fyd_ap);
    if (fyd_ctx->fyd_rt->trace_mode) printf("%s\n", fyd_buf);
    if (fyd_ctx->fyd_qtd_eventos < 1024)
        fyd_ctx->fyd_eventos[fyd_ctx->fyd_qtd_eventos++] = strdup(fyd_buf);
}

static FydVariavel *fyd_buscar_local(FydAmbiente *fyd_amb, const char *fyd_nome) {
    for (FydVariavel *fyd_v = fyd_amb ? fyd_amb->fyd_vars : NULL; fyd_v; fyd_v = fyd_v->fyd_proxima)
        if (strcmp(fyd_v->fyd_nome, fyd_nome) == 0) return fyd_v;
    return NULL;
}
static FydVariavel *fyd_buscar(FydAmbiente *fyd_amb, const char *fyd_nome) {
    for (; fyd_amb; fyd_amb = fyd_amb->fyd_pai) {
        FydVariavel *fyd_v = fyd_buscar_local(fyd_amb, fyd_nome);
        if (fyd_v) return fyd_v;
    }
    return NULL;
}
static void fyd_definir(FydAmbiente *fyd_amb, const char *fyd_nome, const FydValor *fyd_valor) {
    FydVariavel *fyd_v = fyd_buscar_local(fyd_amb, fyd_nome);
    if (!fyd_v) {
        fyd_v = (FydVariavel *)calloc(1, sizeof(FydVariavel));
        snprintf(fyd_v->fyd_nome, sizeof(fyd_v->fyd_nome), "%s", fyd_nome);
        fyd_v->fyd_proxima = fyd_amb->fyd_vars;
        fyd_amb->fyd_vars = fyd_v;
    }
    fyd_v->fyd_valor = *fyd_valor;
    if (fyd_v->fyd_valor.fyd_tipo == FYD_TIPO_VETOR)
        snprintf(fyd_v->fyd_valor.fyd_vetor.name, sizeof(fyd_v->fyd_valor.fyd_vetor.name), "%s", fyd_nome);
    if (fyd_v->fyd_valor.fyd_tipo == FYD_TIPO_CANAL)
        snprintf(fyd_v->fyd_valor.fyd_canal.name, sizeof(fyd_v->fyd_valor.fyd_canal.name), "%s", fyd_nome);
    if (fyd_v->fyd_valor.fyd_tipo == FYD_TIPO_FRAME ||
        fyd_v->fyd_valor.fyd_tipo == FYD_TIPO_RESPOSTA)
        snprintf(fyd_v->fyd_valor.fyd_frame.name, sizeof(fyd_v->fyd_valor.fyd_frame.name), "%s", fyd_nome);
}

static FydValor fyd_valor_numero(double fyd_n) {
    FydValor fyd_v; memset(&fyd_v, 0, sizeof(fyd_v));
    fyd_v.fyd_tipo = FYD_TIPO_NUMERO; fyd_v.fyd_numero = fyd_n; return fyd_v;
}
static FydValor fyd_valor_texto(const char *fyd_t) {
    FydValor fyd_v; memset(&fyd_v, 0, sizeof(fyd_v));
    fyd_v.fyd_tipo = FYD_TIPO_TEXTO;
    snprintf(fyd_v.fyd_texto, sizeof(fyd_v.fyd_texto), "%s", fyd_t ? fyd_t : "");
    return fyd_v;
}
static FydValor fyd_valor_bool(bool fyd_b) {
    FydValor fyd_v; memset(&fyd_v, 0, sizeof(fyd_v));
    fyd_v.fyd_tipo = FYD_TIPO_BOOLEANO; fyd_v.fyd_booleano = fyd_b; return fyd_v;
}

static void fyd_formatar_numero(double fyd_n, char *fyd_buf, size_t fyd_max) {
    if (fabs(fyd_n - round(fyd_n)) < 1e-9 && fabs(fyd_n) < 1e15)
        snprintf(fyd_buf, fyd_max, "%.0f", fyd_n);
    else {
        snprintf(fyd_buf, fyd_max, "%.6f", fyd_n);
        size_t fyd_len = strlen(fyd_buf);
        while (fyd_len > 0 && fyd_buf[fyd_len - 1] == '0') fyd_buf[--fyd_len] = '\0';
        if (fyd_len > 0 && fyd_buf[fyd_len - 1] == '.') fyd_buf[--fyd_len] = '\0';
    }
}

static void fyd_formatar_valor(const FydValor *fyd_v, char *fyd_buf, size_t fyd_max) {
    switch (fyd_v->fyd_tipo) {
        case FYD_TIPO_NUMERO: fyd_formatar_numero(fyd_v->fyd_numero, fyd_buf, fyd_max); break;
        case FYD_TIPO_TEXTO: snprintf(fyd_buf, fyd_max, "%s", fyd_v->fyd_texto); break;
        case FYD_TIPO_BOOLEANO: snprintf(fyd_buf, fyd_max, "%s", fyd_v->fyd_booleano ? "verdadeiro" : "falso"); break;
        case FYD_TIPO_VETOR: nrl_vec_format(&fyd_v->fyd_vetor, fyd_buf, fyd_max); break;
        case FYD_TIPO_CANAL: snprintf(fyd_buf, fyd_max, "<canal %s %s>", fyd_v->fyd_canal.name, fyd_v->fyd_canal.protocol); break;
        case FYD_TIPO_FRAME: snprintf(fyd_buf, fyd_max, "%s", fyd_v->fyd_frame.encoded_code); break;
        case FYD_TIPO_RESPOSTA: snprintf(fyd_buf, fyd_max, "%s", fyd_v->fyd_frame.decoded_reply); break;
        default: snprintf(fyd_buf, fyd_max, "nulo"); break;
    }
}

static bool fyd_como_vetor(FydContexto *fyd_ctx, int fyd_linha, const FydValor *fyd_v,
                           NrlVec *fyd_out, const char *fyd_contexto) {
    if (fyd_v->fyd_tipo == FYD_TIPO_VETOR) { *fyd_out = fyd_v->fyd_vetor; return true; }
    if (fyd_v->fyd_tipo == FYD_TIPO_RESPOSTA) { *fyd_out = fyd_v->fyd_frame.signal_vec; return true; }
    char fyd_msg[256];
    snprintf(fyd_msg, sizeof(fyd_msg), "%s esperava vetor, mas recebeu %s",
             fyd_contexto, fyd_nome_tipo(fyd_v->fyd_tipo));
    return fyd_erro(fyd_ctx, fyd_linha, fyd_msg, "use embed(\"texto\"), vec([...]) ou uma variavel vetor");
}

static bool fyd_verdadeiro(FydContexto *fyd_ctx, int fyd_linha, const FydValor *fyd_v, bool *fyd_out) {
    if (fyd_v->fyd_tipo == FYD_TIPO_BOOLEANO) { *fyd_out = fyd_v->fyd_booleano; return true; }
    if (fyd_v->fyd_tipo == FYD_TIPO_NUMERO) { *fyd_out = fabs(fyd_v->fyd_numero) > 1e-12; return true; }
    char fyd_msg[224];
    snprintf(fyd_msg, sizeof(fyd_msg), "condicao esperava booleano, mas recebeu %s", fyd_nome_tipo(fyd_v->fyd_tipo));
    return fyd_erro(fyd_ctx, fyd_linha, fyd_msg, "use uma comparacao, por exemplo se numero > 0 { ... }");
}

static bool fyd_caminho_seguro(const char *fyd_caminho) {
    if (!fyd_caminho || !fyd_caminho[0] || fyd_caminho[0] == '/' || fyd_caminho[0] == '~')
        return false;
    const char *fyd_p = fyd_caminho;
    while (*fyd_p) {
        const char *fyd_barra = strchr(fyd_p, '/');
        size_t fyd_len = fyd_barra ? (size_t)(fyd_barra - fyd_p) : strlen(fyd_p);
        if ((fyd_len == 2 && strncmp(fyd_p, "..", 2) == 0) || fyd_len == 0) return false;
        if (!fyd_barra) break;
        fyd_p = fyd_barra + 1;
    }
    return strchr(fyd_caminho, '\\') == NULL;
}

static void fyd_juntar_caminho(char *fyd_out, size_t fyd_max, const char *fyd_base, const char *fyd_rel) {
    if (fyd_base && fyd_base[0] && strcmp(fyd_base, ".") != 0)
        snprintf(fyd_out, fyd_max, "%s/%s", fyd_base, fyd_rel);
    else
        snprintf(fyd_out, fyd_max, "%s", fyd_rel);
}

static char *fyd_ler_arquivo_limite(const char *fyd_caminho, long fyd_limite) {
    FILE *fyd_f = fopen(fyd_caminho, "rb");
    if (!fyd_f) return NULL;
    if (fseek(fyd_f, 0, SEEK_END) != 0) { fclose(fyd_f); return NULL; }
    long fyd_tam = ftell(fyd_f);
    if (fyd_tam < 0 || fyd_tam > fyd_limite || fseek(fyd_f, 0, SEEK_SET) != 0) {
        fclose(fyd_f); return NULL;
    }
    char *fyd_buf = (char *)malloc((size_t)fyd_tam + 1);
    if (!fyd_buf) { fclose(fyd_f); return NULL; }
    size_t fyd_lidos = fread(fyd_buf, 1, (size_t)fyd_tam, fyd_f);
    fclose(fyd_f);
    if (fyd_lidos != (size_t)fyd_tam || memchr(fyd_buf, '\0', fyd_lidos)) {
        free(fyd_buf); return NULL;
    }
    fyd_buf[fyd_lidos] = '\0';
    return fyd_buf;
}

static void fyd_escapar_memoria(const char *fyd_in, char *fyd_out, size_t fyd_max) {
    size_t fyd_j = 0;
    for (size_t fyd_i = 0; fyd_in[fyd_i] && fyd_j + 2 < fyd_max; fyd_i++) {
        if (fyd_in[fyd_i] == '\\' || fyd_in[fyd_i] == '\n' || fyd_in[fyd_i] == '\t' || fyd_in[fyd_i] == '\r') {
            fyd_out[fyd_j++] = '\\';
            fyd_out[fyd_j++] = fyd_in[fyd_i] == '\n' ? 'n' :
                               fyd_in[fyd_i] == '\t' ? 't' :
                               fyd_in[fyd_i] == '\r' ? 'r' : '\\';
        } else fyd_out[fyd_j++] = fyd_in[fyd_i];
    }
    fyd_out[fyd_j] = '\0';
}
static void fyd_desescapar_memoria(char *fyd_txt) {
    char *fyd_r = fyd_txt, *fyd_w = fyd_txt;
    while (*fyd_r) {
        if (*fyd_r == '\\' && fyd_r[1]) {
            fyd_r++;
            *fyd_w++ = *fyd_r == 'n' ? '\n' : *fyd_r == 't' ? '\t' : *fyd_r == 'r' ? '\r' : *fyd_r;
            fyd_r++;
        } else *fyd_w++ = *fyd_r++;
    }
    *fyd_w = '\0';
}

static bool fyd_chave_memoria_valida(const char *fyd_chave) {
    if (!fyd_chave[0]) return false;
    for (const unsigned char *fyd_p = (const unsigned char *)fyd_chave; *fyd_p; fyd_p++)
        if (!isalnum(*fyd_p) && *fyd_p != '_' && *fyd_p != '-' && *fyd_p != '.') return false;
    return true;
}

static bool fyd_memoria_guardar(FydContexto *fyd_ctx, int fyd_linha,
                                const char *fyd_chave, const char *fyd_valor) {
    if (!fyd_chave_memoria_valida(fyd_chave))
        return fyd_erro(fyd_ctx, fyd_linha, "chave de memoria invalida",
                        "use letras, numeros, _, - ou . na chave");
    char fyd_caminho[PATH_MAX];
    fyd_juntar_caminho(fyd_caminho, sizeof(fyd_caminho),
                       fyd_ctx->fyd_rt->fyd_pasta_projeto, ".neuralese-memoria.txt");
    char *fyd_antigo = fyd_ler_arquivo_limite(fyd_caminho, 1024 * 1024);
    FILE *fyd_f = fopen(fyd_caminho, "w");
    if (!fyd_f) { free(fyd_antigo); return fyd_erro(fyd_ctx, fyd_linha, "nao consegui gravar a memoria local", "confira permissao de escrita na pasta do projeto"); }
    if (fyd_antigo) {
        char *fyd_salvar = NULL;
        for (char *fyd_linha_txt = strtok_r(fyd_antigo, "\n", &fyd_salvar);
             fyd_linha_txt; fyd_linha_txt = strtok_r(NULL, "\n", &fyd_salvar)) {
            char *fyd_tab = strchr(fyd_linha_txt, '\t');
            if (!fyd_tab) continue;
            *fyd_tab = '\0';
            if (strcmp(fyd_linha_txt, fyd_chave) != 0)
                fprintf(fyd_f, "%s\t%s\n", fyd_linha_txt, fyd_tab + 1);
        }
    }
    char fyd_esc[NRL_MAX_TEXT * 2];
    fyd_escapar_memoria(fyd_valor, fyd_esc, sizeof(fyd_esc));
    fprintf(fyd_f, "%s\t%s\n", fyd_chave, fyd_esc);
    fclose(fyd_f);
    free(fyd_antigo);
    fyd_trace(fyd_ctx, "[MEMORIA] guardado '%s' em .neuralese-memoria.txt", fyd_chave);
    return true;
}

static bool fyd_memoria_lembrar(FydContexto *fyd_ctx, int fyd_linha,
                                const char *fyd_chave, char *fyd_out, size_t fyd_max) {
    if (!fyd_chave_memoria_valida(fyd_chave))
        return fyd_erro(fyd_ctx, fyd_linha, "chave de memoria invalida", "use a mesma chave usada em guardar_memoria");
    char fyd_caminho[PATH_MAX];
    fyd_juntar_caminho(fyd_caminho, sizeof(fyd_caminho),
                       fyd_ctx->fyd_rt->fyd_pasta_projeto, ".neuralese-memoria.txt");
    char *fyd_conteudo = fyd_ler_arquivo_limite(fyd_caminho, 1024 * 1024);
    if (!fyd_conteudo) {
        fyd_trace(fyd_ctx, "[MEMORIA] '%s' ainda nao existe", fyd_chave);
        snprintf(fyd_out, fyd_max, "%s", "");
        return true;
    }
    bool fyd_achou = false;
    char *fyd_salvar = NULL;
    for (char *fyd_linha_txt = strtok_r(fyd_conteudo, "\n", &fyd_salvar);
         fyd_linha_txt; fyd_linha_txt = strtok_r(NULL, "\n", &fyd_salvar)) {
        char *fyd_tab = strchr(fyd_linha_txt, '\t');
        if (!fyd_tab) continue;
        *fyd_tab = '\0';
        if (strcmp(fyd_linha_txt, fyd_chave) == 0) {
            snprintf(fyd_out, fyd_max, "%s", fyd_tab + 1);
            fyd_desescapar_memoria(fyd_out);
            fyd_achou = true;
            break;
        }
    }
    free(fyd_conteudo);
    if (!fyd_achou) snprintf(fyd_out, fyd_max, "%s", "");
    fyd_trace(fyd_ctx, "[MEMORIA] lembrado '%s'%s", fyd_chave, fyd_achou ? "" : " (vazio)");
    return true;
}

static FydFuncao *fyd_buscar_funcao(FydContexto *fyd_ctx, const char *fyd_nome) {
    for (FydFuncao *fyd_f = fyd_ctx->fyd_funcoes; fyd_f; fyd_f = fyd_f->fyd_proxima)
        if (strcmp(fyd_f->fyd_nome, fyd_nome) == 0) return fyd_f;
    return NULL;
}

static bool fyd_exigir_args(FydContexto *fyd_ctx, FydExpr *fyd_e, int fyd_qtd) {
    if (fyd_e->fyd_qtd_args == fyd_qtd) return true;
    char fyd_msg[224];
    snprintf(fyd_msg, sizeof(fyd_msg), "%s espera %d argumento(s), mas recebeu %d",
             fyd_e->fyd_nome, fyd_qtd, fyd_e->fyd_qtd_args);
    return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "confira o exemplo do comando no README");
}

static bool fyd_arg_texto(FydContexto *fyd_ctx, FydExpr *fyd_e, FydValor *fyd_args,
                          int fyd_i, const char **fyd_out) {
    if (fyd_args[fyd_i].fyd_tipo == FYD_TIPO_TEXTO) { *fyd_out = fyd_args[fyd_i].fyd_texto; return true; }
    char fyd_msg[256];
    snprintf(fyd_msg, sizeof(fyd_msg), "%s esperava texto no argumento %d, mas recebeu %s",
             fyd_e->fyd_nome, fyd_i + 1, fyd_nome_tipo(fyd_args[fyd_i].fyd_tipo));
    return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "coloque o valor entre aspas ou use uma variavel texto");
}
static bool fyd_arg_numero(FydContexto *fyd_ctx, FydExpr *fyd_e, FydValor *fyd_args,
                           int fyd_i, double *fyd_out) {
    if (fyd_args[fyd_i].fyd_tipo == FYD_TIPO_NUMERO) { *fyd_out = fyd_args[fyd_i].fyd_numero; return true; }
    char fyd_msg[256];
    snprintf(fyd_msg, sizeof(fyd_msg), "%s esperava numero no argumento %d, mas recebeu %s",
             fyd_e->fyd_nome, fyd_i + 1, fyd_nome_tipo(fyd_args[fyd_i].fyd_tipo));
    return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "use um numero ou uma variavel numero");
}

static bool fyd_chamar(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydExpr *fyd_e, FydValor *fyd_out) {
    const char *fyd_nome = fyd_e->fyd_nome;
    FydValor fyd_args[NRL_MAX_ARGS];
    memset(fyd_args, 0, sizeof(fyd_args));
    for (int fyd_i = 0; fyd_i < fyd_e->fyd_qtd_args; fyd_i++)
        if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_args[fyd_i], &fyd_args[fyd_i])) return false;

    if (strcmp(fyd_nome, "mostrar") == 0) {
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1)) return false;
        char fyd_buf[4096];
        fyd_formatar_valor(&fyd_args[0], fyd_buf, sizeof(fyd_buf));
        printf("%s\n", fyd_buf);
        fyd_trace(fyd_ctx, "[MOSTRAR] %s", fyd_buf);
        *fyd_out = fyd_args[0];
        return true;
    }
    if (strcmp(fyd_nome, "embed") == 0) {
        const char *fyd_txt;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1) || !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_txt)) return false;
        memset(fyd_out, 0, sizeof(*fyd_out));
        fyd_out->fyd_tipo = FYD_TIPO_VETOR;
        nrl_vec_embed_text(fyd_txt, &fyd_out->fyd_vetor);
        return true;
    }
    if (strcmp(fyd_nome, "hadamard") == 0) {
        NrlVec fyd_a, fyd_b;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 2) ||
            !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[0], &fyd_a, "hadamard") ||
            !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[1], &fyd_b, "hadamard")) return false;
        memset(fyd_out, 0, sizeof(*fyd_out));
        fyd_out->fyd_tipo = FYD_TIPO_VETOR;
        nrl_vec_hadamard(&fyd_a, &fyd_b, &fyd_out->fyd_vetor);
        return true;
    }
    if (strcmp(fyd_nome, "similaridade") == 0 || strcmp(fyd_nome, "alinhamento") == 0) {
        NrlVec fyd_a, fyd_b;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 2) ||
            !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[0], &fyd_a, fyd_nome) ||
            !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[1], &fyd_b, fyd_nome)) return false;
        *fyd_out = fyd_valor_numero(nrl_vec_cosine_sim(&fyd_a, &fyd_b));
        return true;
    }
    if (strcmp(fyd_nome, "pack") == 0) {
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 3)) return false;
        if (fyd_args[0].fyd_tipo != FYD_TIPO_CANAL) {
            char fyd_msg[256];
            snprintf(fyd_msg, sizeof(fyd_msg), "pack esperava canal no primeiro argumento, mas recebeu %s",
                     fyd_nome_tipo(fyd_args[0].fyd_tipo));
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "declare wire/canal antes do pack");
        }
        NrlVec fyd_sinal, fyd_foco;
        if (!fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[1], &fyd_sinal, "pack") ||
            !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[2], &fyd_foco, "pack")) return false;
        memset(fyd_out, 0, sizeof(*fyd_out));
        fyd_out->fyd_tipo = FYD_TIPO_FRAME;
        nrl_wire_encode_frame(&fyd_args[0].fyd_canal, &fyd_sinal, &fyd_foco, &fyd_out->fyd_frame);
        fyd_trace(fyd_ctx, "[PACK] Frame codificado em %s:\n  %s",
                  fyd_args[0].fyd_canal.protocol, fyd_out->fyd_frame.encoded_code);
        return true;
    }
    if (strcmp(fyd_nome, "decode") == 0) {
        NrlVec fyd_final;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 2) ||
            !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_args[0], &fyd_final, "decode")) return false;
        if (fyd_args[1].fyd_tipo != FYD_TIPO_RESPOSTA && fyd_args[1].fyd_tipo != FYD_TIPO_FRAME) {
            char fyd_msg[256];
            snprintf(fyd_msg, sizeof(fyd_msg), "decode esperava resposta no segundo argumento, mas recebeu %s",
                     fyd_nome_tipo(fyd_args[1].fyd_tipo));
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "use a resposta criada por send_recv");
        }
        *fyd_out = fyd_valor_texto(fyd_args[1].fyd_frame.decoded_reply[0]
                                   ? fyd_args[1].fyd_frame.decoded_reply
                                   : fyd_final.source_text);
        return true;
    }
    if (strcmp(fyd_nome, "tipo") == 0) {
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1)) return false;
        *fyd_out = fyd_valor_texto(fyd_nome_tipo(fyd_args[0].fyd_tipo));
        return true;
    }
    if (strcmp(fyd_nome, "maiusculas") == 0 || strcmp(fyd_nome, "minusculas") == 0) {
        const char *fyd_txt;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1) || !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_txt)) return false;
        *fyd_out = fyd_valor_texto(fyd_txt);
        for (char *fyd_p = fyd_out->fyd_texto; *fyd_p; fyd_p++)
            *fyd_p = (char)(strcmp(fyd_nome, "maiusculas") == 0
                            ? toupper((unsigned char)*fyd_p) : tolower((unsigned char)*fyd_p));
        return true;
    }
    if (strcmp(fyd_nome, "tamanho") == 0) {
        const char *fyd_txt;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1) || !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_txt)) return false;
        *fyd_out = fyd_valor_numero((double)strlen(fyd_txt));
        return true;
    }
    if (strcmp(fyd_nome, "contem") == 0) {
        const char *fyd_a, *fyd_b;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 2) ||
            !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_a) ||
            !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 1, &fyd_b)) return false;
        *fyd_out = fyd_valor_bool(strstr(fyd_a, fyd_b) != NULL);
        return true;
    }
    if (strcmp(fyd_nome, "juntar") == 0) {
        if (fyd_e->fyd_qtd_args < 1) return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "juntar espera pelo menos 1 argumento", "use juntar(\"Ola, \", nome)");
        char fyd_buf[NRL_MAX_TEXT] = "";
        for (int fyd_i = 0; fyd_i < fyd_e->fyd_qtd_args; fyd_i++) {
            char fyd_parte[4096];
            fyd_formatar_valor(&fyd_args[fyd_i], fyd_parte, sizeof(fyd_parte));
            size_t fyd_usado = strlen(fyd_buf);
            size_t fyd_copia = strlen(fyd_parte);
            if (fyd_copia > sizeof(fyd_buf) - fyd_usado - 1) fyd_copia = sizeof(fyd_buf) - fyd_usado - 1;
            memcpy(fyd_buf + fyd_usado, fyd_parte, fyd_copia);
            fyd_buf[fyd_usado + fyd_copia] = '\0';
        }
        *fyd_out = fyd_valor_texto(fyd_buf);
        return true;
    }
    if (strcmp(fyd_nome, "raiz") == 0 || strcmp(fyd_nome, "absoluto") == 0 ||
        strcmp(fyd_nome, "arredondar") == 0) {
        double fyd_n;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1) || !fyd_arg_numero(fyd_ctx, fyd_e, fyd_args, 0, &fyd_n)) return false;
        if (strcmp(fyd_nome, "raiz") == 0 && fyd_n < 0)
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "raiz de numero negativo", "use numero maior ou igual a zero");
        *fyd_out = fyd_valor_numero(strcmp(fyd_nome, "raiz") == 0 ? sqrt(fyd_n) :
                                    strcmp(fyd_nome, "absoluto") == 0 ? fabs(fyd_n) : round(fyd_n));
        return true;
    }
    if (strcmp(fyd_nome, "potencia") == 0 || strcmp(fyd_nome, "minimo") == 0 ||
        strcmp(fyd_nome, "maximo") == 0) {
        double fyd_a, fyd_b;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 2) ||
            !fyd_arg_numero(fyd_ctx, fyd_e, fyd_args, 0, &fyd_a) ||
            !fyd_arg_numero(fyd_ctx, fyd_e, fyd_args, 1, &fyd_b)) return false;
        *fyd_out = fyd_valor_numero(strcmp(fyd_nome, "potencia") == 0 ? pow(fyd_a, fyd_b) :
                                    strcmp(fyd_nome, "minimo") == 0 ? fmin(fyd_a, fyd_b) : fmax(fyd_a, fyd_b));
        return true;
    }
    if (strcmp(fyd_nome, "agora") == 0 || strcmp(fyd_nome, "hoje") == 0) {
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 0)) return false;
        time_t fyd_t = time(NULL);
        struct tm fyd_tm;
        localtime_r(&fyd_t, &fyd_tm);
        char fyd_buf[64];
        strftime(fyd_buf, sizeof(fyd_buf),
                 strcmp(fyd_nome, "agora") == 0 ? "%Y-%m-%d %H:%M:%S" : "%Y-%m-%d", &fyd_tm);
        *fyd_out = fyd_valor_texto(fyd_buf);
        return true;
    }
    if (strcmp(fyd_nome, "guardar_memoria") == 0) {
        const char *fyd_chave;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 2) ||
            !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_chave)) return false;
        char fyd_valor[4096];
        fyd_formatar_valor(&fyd_args[1], fyd_valor, sizeof(fyd_valor));
        if (!fyd_memoria_guardar(fyd_ctx, fyd_e->fyd_linha, fyd_chave, fyd_valor)) return false;
        *fyd_out = fyd_valor_texto(fyd_valor);
        return true;
    }
    if (strcmp(fyd_nome, "lembrar_memoria") == 0) {
        const char *fyd_chave;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, 1) ||
            !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_chave)) return false;
        char fyd_buf[NRL_MAX_TEXT];
        if (!fyd_memoria_lembrar(fyd_ctx, fyd_e->fyd_linha, fyd_chave, fyd_buf, sizeof(fyd_buf))) return false;
        *fyd_out = fyd_valor_texto(fyd_buf);
        return true;
    }
    if (strcmp(fyd_nome, "ler_arquivo") == 0 || strcmp(fyd_nome, "escrever_arquivo") == 0) {
        const char *fyd_rel;
        int fyd_qtd = strcmp(fyd_nome, "ler_arquivo") == 0 ? 1 : 2;
        if (!fyd_exigir_args(fyd_ctx, fyd_e, fyd_qtd) ||
            !fyd_arg_texto(fyd_ctx, fyd_e, fyd_args, 0, &fyd_rel)) return false;
        if (!fyd_caminho_seguro(fyd_rel))
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "caminho de arquivo inseguro",
                            "use caminho relativo dentro da pasta do projeto, sem ..");
        char fyd_caminho[PATH_MAX];
        fyd_juntar_caminho(fyd_caminho, sizeof(fyd_caminho), fyd_ctx->fyd_rt->fyd_pasta_projeto, fyd_rel);
        if (fyd_qtd == 1) {
            char *fyd_conteudo = fyd_ler_arquivo_limite(fyd_caminho, NRL_MAX_TEXT - 1);
            if (!fyd_conteudo)
                return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "arquivo nao encontrado ou grande demais",
                                "confira o nome dentro da pasta do projeto; limite de leitura e 2047 bytes");
            *fyd_out = fyd_valor_texto(fyd_conteudo);
            free(fyd_conteudo);
            fyd_trace(fyd_ctx, "[ARQUIVO] lido '%s'", fyd_rel);
            return true;
        }
        char fyd_valor[4096];
        fyd_formatar_valor(&fyd_args[1], fyd_valor, sizeof(fyd_valor));
        FILE *fyd_f = fopen(fyd_caminho, "w");
        if (!fyd_f) return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "nao consegui escrever o arquivo", "confira a pasta e a permissao de escrita");
        fputs(fyd_valor, fyd_f);
        fclose(fyd_f);
        fyd_trace(fyd_ctx, "[ARQUIVO] escrito '%s'", fyd_rel);
        *fyd_out = fyd_valor_texto(fyd_valor);
        return true;
    }

    FydFuncao *fyd_fn = fyd_buscar_funcao(fyd_ctx, fyd_nome);
    if (!fyd_fn) {
        char fyd_msg[224];
        snprintf(fyd_msg, sizeof(fyd_msg), "funcao '%s' nao encontrada", fyd_nome);
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg,
                        "defina com funcao nome(...) { ... } ou confira o nome");
    }
    if (fyd_e->fyd_qtd_args != fyd_fn->fyd_decl->fyd_qtd_parametros) {
        char fyd_msg[256];
        snprintf(fyd_msg, sizeof(fyd_msg), "funcao '%s' espera %d argumento(s), mas recebeu %d",
                 fyd_nome, fyd_fn->fyd_decl->fyd_qtd_parametros, fyd_e->fyd_qtd_args);
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "confira a definicao da funcao");
    }
    if (fyd_ctx->fyd_chamadas >= FYD_MAX_CHAMADAS)
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "chamadas de funcao demais", "confira recursao sem parada");
    FydAmbiente fyd_local = {NULL, &fyd_ctx->fyd_global};
    for (int fyd_i = 0; fyd_i < fyd_e->fyd_qtd_args; fyd_i++)
        fyd_definir(&fyd_local, fyd_fn->fyd_decl->fyd_parametros[fyd_i], &fyd_args[fyd_i]);
    fyd_trace(fyd_ctx, "[FUNCAO] chamando %s(...) linha %d", fyd_nome, fyd_e->fyd_linha);
    fyd_ctx->fyd_chamadas++;
    FydValor fyd_retorno;
    memset(&fyd_retorno, 0, sizeof(fyd_retorno));
    FydFluxo fyd_fluxo = fyd_executar_lista(fyd_ctx, &fyd_local, fyd_fn->fyd_decl->fyd_bloco, &fyd_retorno);
    fyd_ctx->fyd_chamadas--;
    if (fyd_fluxo == FYD_ERRO) return false;
    if (fyd_fluxo == FYD_FINAL)
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "return final dentro de funcao", "use retornar valor dentro da funcao");
    *fyd_out = fyd_retorno;
    char fyd_buf[4096];
    fyd_formatar_valor(fyd_out, fyd_buf, sizeof(fyd_buf));
    fyd_trace(fyd_ctx, "[FUNCAO] %s retornou %s", fyd_nome, fyd_buf);
    return true;
}

static bool fyd_avaliar_envio(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydExpr *fyd_e, FydValor *fyd_out) {
    FydValor fyd_frame;
    if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_args[0], &fyd_frame)) return false;
    if (fyd_frame.fyd_tipo != FYD_TIPO_FRAME) {
        char fyd_msg[256];
        snprintf(fyd_msg, sizeof(fyd_msg), "send_recv esperava frame, mas recebeu %s",
                 fyd_nome_tipo(fyd_frame.fyd_tipo));
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "crie o frame com pack antes do send_recv");
    }
    NrlFrame fyd_decodificado;
    memset(&fyd_decodificado, 0, sizeof(fyd_decodificado));
    if (!nrl_wire_decode_frame(fyd_frame.fyd_frame.encoded_code, &fyd_decodificado))
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "frame NRL1 invalido para troca local", "gere o frame novamente com pack");
    memset(fyd_out, 0, sizeof(*fyd_out));
    fyd_out->fyd_tipo = FYD_TIPO_RESPOSTA;
    fyd_out->fyd_frame = fyd_frame.fyd_frame;
    snprintf(fyd_out->fyd_frame.sender, sizeof(fyd_out->fyd_frame.sender), "%s", fyd_e->fyd_emissor);
    snprintf(fyd_out->fyd_frame.receiver, sizeof(fyd_out->fyd_frame.receiver), "%s", fyd_e->fyd_receptor);
    nrl_vec_hadamard(&fyd_decodificado.signal_vec, &fyd_frame.fyd_frame.weight_vec,
                     &fyd_out->fyd_frame.signal_vec);
    snprintf(fyd_out->fyd_frame.decoded_reply, sizeof(fyd_out->fyd_frame.decoded_reply),
             "[%s -> %s | Proto NRL1] Resposta local sintetizada para '%.512s'.",
             fyd_e->fyd_emissor, fyd_e->fyd_receptor, fyd_frame.fyd_frame.signal_vec.source_text);
    fyd_out->fyd_frame.alignment_score =
        nrl_vec_cosine_sim(&fyd_frame.fyd_frame.signal_vec, &fyd_out->fyd_frame.signal_vec);
    fyd_trace(fyd_ctx, "[WIRE-EXCHANGE] %s -> %s | Alinhamento: %.4f\n  Resposta decodificada: %s",
              fyd_e->fyd_emissor, fyd_e->fyd_receptor,
              fyd_out->fyd_frame.alignment_score, fyd_out->fyd_frame.decoded_reply);
    return true;
}

static bool fyd_avaliar_binaria(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydExpr *fyd_e, FydValor *fyd_out) {
    const char *fyd_op = fyd_e->fyd_operador;
    FydValor fyd_a, fyd_b;
    if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_esq, &fyd_a)) return false;
    if (strcmp(fyd_op, "e") == 0 || strcmp(fyd_op, "&&") == 0 ||
        strcmp(fyd_op, "ou") == 0 || strcmp(fyd_op, "||") == 0) {
        bool fyd_va;
        if (!fyd_verdadeiro(fyd_ctx, fyd_e->fyd_linha, &fyd_a, &fyd_va)) return false;
        bool fyd_eh_e = strcmp(fyd_op, "e") == 0 || strcmp(fyd_op, "&&") == 0;
        if ((fyd_eh_e && !fyd_va) || (!fyd_eh_e && fyd_va)) {
            *fyd_out = fyd_valor_bool(fyd_va);
            return true;
        }
        if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_dir, &fyd_b)) return false;
        bool fyd_vb;
        if (!fyd_verdadeiro(fyd_ctx, fyd_e->fyd_linha, &fyd_b, &fyd_vb)) return false;
        *fyd_out = fyd_valor_bool(fyd_vb);
        return true;
    }
    if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_dir, &fyd_b)) return false;

    if (strcmp(fyd_op, "==") == 0 || strcmp(fyd_op, "!=") == 0) {
        bool fyd_iguais = false;
        if (fyd_a.fyd_tipo == FYD_TIPO_NUMERO && fyd_b.fyd_tipo == FYD_TIPO_NUMERO)
            fyd_iguais = fabs(fyd_a.fyd_numero - fyd_b.fyd_numero) < 1e-12;
        else if (fyd_a.fyd_tipo == FYD_TIPO_TEXTO && fyd_b.fyd_tipo == FYD_TIPO_TEXTO)
            fyd_iguais = strcmp(fyd_a.fyd_texto, fyd_b.fyd_texto) == 0;
        else if (fyd_a.fyd_tipo == FYD_TIPO_BOOLEANO && fyd_b.fyd_tipo == FYD_TIPO_BOOLEANO)
            fyd_iguais = fyd_a.fyd_booleano == fyd_b.fyd_booleano;
        else {
            char fyd_msg[256];
            snprintf(fyd_msg, sizeof(fyd_msg), "nao da para comparar %s com %s",
                     fyd_nome_tipo(fyd_a.fyd_tipo), fyd_nome_tipo(fyd_b.fyd_tipo));
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "compare valores do mesmo tipo");
        }
        *fyd_out = fyd_valor_bool(strcmp(fyd_op, "==") == 0 ? fyd_iguais : !fyd_iguais);
        return true;
    }
    if (strcmp(fyd_op, "<") == 0 || strcmp(fyd_op, "<=") == 0 ||
        strcmp(fyd_op, ">") == 0 || strcmp(fyd_op, ">=") == 0) {
        if (fyd_a.fyd_tipo != FYD_TIPO_NUMERO || fyd_b.fyd_tipo != FYD_TIPO_NUMERO) {
            char fyd_msg[256];
            snprintf(fyd_msg, sizeof(fyd_msg), "comparacao %s esperava numeros, mas recebeu %s e %s",
                     fyd_op, fyd_nome_tipo(fyd_a.fyd_tipo), fyd_nome_tipo(fyd_b.fyd_tipo));
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "use numero dos dois lados da comparacao");
        }
        bool fyd_r = strcmp(fyd_op, "<") == 0 ? fyd_a.fyd_numero < fyd_b.fyd_numero :
                     strcmp(fyd_op, "<=") == 0 ? fyd_a.fyd_numero <= fyd_b.fyd_numero :
                     strcmp(fyd_op, ">") == 0 ? fyd_a.fyd_numero > fyd_b.fyd_numero :
                     fyd_a.fyd_numero >= fyd_b.fyd_numero;
        *fyd_out = fyd_valor_bool(fyd_r);
        return true;
    }
    if (strcmp(fyd_op, "+") == 0 &&
        (fyd_a.fyd_tipo == FYD_TIPO_TEXTO || fyd_b.fyd_tipo == FYD_TIPO_TEXTO)) {
        char fyd_sa[4096], fyd_sb[4096], fyd_buf[NRL_MAX_TEXT];
        fyd_formatar_valor(&fyd_a, fyd_sa, sizeof(fyd_sa));
        fyd_formatar_valor(&fyd_b, fyd_sb, sizeof(fyd_sb));
        snprintf(fyd_buf, sizeof(fyd_buf), "%.1023s%.1023s", fyd_sa, fyd_sb);
        *fyd_out = fyd_valor_texto(fyd_buf);
        return true;
    }
    bool fyd_a_vetor = fyd_a.fyd_tipo == FYD_TIPO_VETOR || fyd_a.fyd_tipo == FYD_TIPO_RESPOSTA;
    bool fyd_b_vetor = fyd_b.fyd_tipo == FYD_TIPO_VETOR || fyd_b.fyd_tipo == FYD_TIPO_RESPOSTA;
    if (fyd_a_vetor || fyd_b_vetor) {
        NrlVec fyd_va, fyd_vb;
        memset(fyd_out, 0, sizeof(*fyd_out));
        fyd_out->fyd_tipo = FYD_TIPO_VETOR;
        if (strcmp(fyd_op, "*") == 0 && fyd_a.fyd_tipo == FYD_TIPO_NUMERO && fyd_b_vetor) {
            if (!fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_b, &fyd_vb, "multiplicacao")) return false;
            nrl_vec_scale(&fyd_vb, fyd_a.fyd_numero, &fyd_out->fyd_vetor);
            return true;
        }
        if (strcmp(fyd_op, "*") == 0 && fyd_a_vetor && fyd_b.fyd_tipo == FYD_TIPO_NUMERO) {
            if (!fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_a, &fyd_va, "multiplicacao")) return false;
            nrl_vec_scale(&fyd_va, fyd_b.fyd_numero, &fyd_out->fyd_vetor);
            return true;
        }
        if ((strcmp(fyd_op, "+") == 0 || strcmp(fyd_op, "-") == 0) && fyd_a_vetor && fyd_b_vetor) {
            if (!fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_a, &fyd_va, "algebra vetorial") ||
                !fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_b, &fyd_vb, "algebra vetorial")) return false;
            if (strcmp(fyd_op, "+") == 0) nrl_vec_add(&fyd_va, &fyd_vb, &fyd_out->fyd_vetor);
            else nrl_vec_sub(&fyd_va, &fyd_vb, &fyd_out->fyd_vetor);
            return true;
        }
        char fyd_msg[256];
        snprintf(fyd_msg, sizeof(fyd_msg), "operacao %s nao funciona entre %s e %s",
                 fyd_op, fyd_nome_tipo(fyd_a.fyd_tipo), fyd_nome_tipo(fyd_b.fyd_tipo));
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg,
                        "vetor aceita vetor + vetor, vetor - vetor e numero * vetor");
    }
    if (fyd_a.fyd_tipo != FYD_TIPO_NUMERO || fyd_b.fyd_tipo != FYD_TIPO_NUMERO) {
        char fyd_msg[256];
        snprintf(fyd_msg, sizeof(fyd_msg), "operacao %s esperava numeros, mas recebeu %s e %s",
                 fyd_op, fyd_nome_tipo(fyd_a.fyd_tipo), fyd_nome_tipo(fyd_b.fyd_tipo));
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg, "confira os tipos dos dois lados");
    }
    double fyd_r;
    if (strcmp(fyd_op, "+") == 0) fyd_r = fyd_a.fyd_numero + fyd_b.fyd_numero;
    else if (strcmp(fyd_op, "-") == 0) fyd_r = fyd_a.fyd_numero - fyd_b.fyd_numero;
    else if (strcmp(fyd_op, "*") == 0) fyd_r = fyd_a.fyd_numero * fyd_b.fyd_numero;
    else if (strcmp(fyd_op, "/") == 0) {
        if (fabs(fyd_b.fyd_numero) < 1e-12)
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "divisao por zero", "confira o divisor antes de dividir");
        fyd_r = fyd_a.fyd_numero / fyd_b.fyd_numero;
    } else if (strcmp(fyd_op, "%") == 0) {
        if (fabs(fyd_b.fyd_numero) < 1e-12)
            return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "resto por zero", "confira o divisor antes de usar %");
        fyd_r = fmod(fyd_a.fyd_numero, fyd_b.fyd_numero);
    } else {
        return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "operador desconhecido", "use +, -, *, / ou %");
    }
    *fyd_out = fyd_valor_numero(fyd_r);
    return true;
}

static bool fyd_avaliar(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydExpr *fyd_e, FydValor *fyd_out) {
    memset(fyd_out, 0, sizeof(*fyd_out));
    switch (fyd_e->fyd_tipo) {
        case FYD_EXPR_NUMERO: *fyd_out = fyd_valor_numero(fyd_e->fyd_numero); return true;
        case FYD_EXPR_TEXTO: *fyd_out = fyd_valor_texto(fyd_e->fyd_texto); return true;
        case FYD_EXPR_BOOLEANO: *fyd_out = fyd_valor_bool(fyd_e->fyd_booleano); return true;
        case FYD_EXPR_VARIAVEL: {
            FydVariavel *fyd_v = fyd_buscar(fyd_amb, fyd_e->fyd_nome);
            if (!fyd_v) {
                char fyd_msg[224];
                snprintf(fyd_msg, sizeof(fyd_msg), "variavel '%s' nao encontrada", fyd_e->fyd_nome);
                return fyd_erro(fyd_ctx, fyd_e->fyd_linha, fyd_msg,
                                "declare essa variavel antes desta linha ou confira o nome");
            }
            *fyd_out = fyd_v->fyd_valor;
            return true;
        }
        case FYD_EXPR_VETOR_LITERAL: {
            fyd_out->fyd_tipo = FYD_TIPO_VETOR;
            fyd_out->fyd_vetor.dim = NRL_VEC_DIM;
            for (int fyd_i = 0; fyd_i < NRL_VEC_DIM; fyd_i++)
                fyd_out->fyd_vetor.data[fyd_i] =
                    fyd_i < fyd_e->fyd_qtd_literais ? fyd_e->fyd_literais[fyd_i] : 1.0;
            return true;
        }
        case FYD_EXPR_UNARIA: {
            FydValor fyd_v;
            if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_esq, &fyd_v)) return false;
            if (strcmp(fyd_e->fyd_operador, "-") == 0) {
                if (fyd_v.fyd_tipo == FYD_TIPO_NUMERO) { *fyd_out = fyd_valor_numero(-fyd_v.fyd_numero); return true; }
                NrlVec fyd_vec;
                if (!fyd_como_vetor(fyd_ctx, fyd_e->fyd_linha, &fyd_v, &fyd_vec, "menos")) return false;
                fyd_out->fyd_tipo = FYD_TIPO_VETOR;
                nrl_vec_scale(&fyd_vec, -1.0, &fyd_out->fyd_vetor);
                return true;
            }
            bool fyd_b;
            if (!fyd_verdadeiro(fyd_ctx, fyd_e->fyd_linha, &fyd_v, &fyd_b)) return false;
            *fyd_out = fyd_valor_bool(!fyd_b);
            return true;
        }
        case FYD_EXPR_BINARIA: return fyd_avaliar_binaria(fyd_ctx, fyd_amb, fyd_e, fyd_out);
        case FYD_EXPR_CHAMADA: return fyd_chamar(fyd_ctx, fyd_amb, fyd_e, fyd_out);
        case FYD_EXPR_ENVIO: return fyd_avaliar_envio(fyd_ctx, fyd_amb, fyd_e, fyd_out);
    }
    return fyd_erro(fyd_ctx, fyd_e->fyd_linha, "expressao desconhecida", "compare com os exemplos");
}

static bool fyd_conferir_tipo(FydContexto *fyd_ctx, FydStmt *fyd_s, FydValor *fyd_v) {
    const char *fyd_decl = fyd_s->fyd_tipo_declarado;
    bool fyd_ok =
        (strcmp(fyd_decl, "numero") == 0 && fyd_v->fyd_tipo == FYD_TIPO_NUMERO) ||
        (strcmp(fyd_decl, "texto") == 0 && fyd_v->fyd_tipo == FYD_TIPO_TEXTO) ||
        (strcmp(fyd_decl, "booleano") == 0 && fyd_v->fyd_tipo == FYD_TIPO_BOOLEANO) ||
        (strcmp(fyd_decl, "vetor") == 0 &&
         (fyd_v->fyd_tipo == FYD_TIPO_VETOR || fyd_v->fyd_tipo == FYD_TIPO_RESPOSTA)) ||
        (strcmp(fyd_decl, "frame") == 0 &&
         (fyd_v->fyd_tipo == FYD_TIPO_FRAME || fyd_v->fyd_tipo == FYD_TIPO_RESPOSTA)) ||
        (strcmp(fyd_decl, "resposta") == 0 && fyd_v->fyd_tipo == FYD_TIPO_RESPOSTA);
    if (!fyd_ok) {
        char fyd_msg[320];
        snprintf(fyd_msg, sizeof(fyd_msg), "'%s' foi declarado como %s, mas recebeu %s",
                 fyd_s->fyd_nome, fyd_decl, fyd_nome_tipo(fyd_v->fyd_tipo));
        return fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg,
                        "troque o tipo declarado ou o valor atribuido");
    }
    if (strcmp(fyd_decl, "vetor") == 0 && fyd_v->fyd_tipo == FYD_TIPO_RESPOSTA) {
        NrlVec fyd_vec = fyd_v->fyd_frame.signal_vec;
        memset(fyd_v, 0, sizeof(*fyd_v));
        fyd_v->fyd_tipo = FYD_TIPO_VETOR;
        fyd_v->fyd_vetor = fyd_vec;
    }
    return true;
}

static void fyd_trace_declaracao(FydContexto *fyd_ctx, FydStmt *fyd_s, const FydValor *fyd_v) {
    if ((fyd_v->fyd_tipo == FYD_TIPO_FRAME || fyd_v->fyd_tipo == FYD_TIPO_RESPOSTA) &&
        fyd_s->fyd_expr && fyd_s->fyd_expr->fyd_tipo == FYD_EXPR_CHAMADA &&
        strcmp(fyd_s->fyd_expr->fyd_nome, "pack") == 0) {
        fyd_trace(fyd_ctx, "[PACK] Frame '%s' pronto", fyd_s->fyd_nome);
        return;
    }
    if (fyd_v->fyd_tipo != FYD_TIPO_VETOR) return;
    char fyd_buf[256];
    nrl_vec_format(&fyd_v->fyd_vetor, fyd_buf, sizeof(fyd_buf));
    if (fyd_s->fyd_expr && fyd_s->fyd_expr->fyd_tipo == FYD_EXPR_CHAMADA &&
        strcmp(fyd_s->fyd_expr->fyd_nome, "embed") == 0)
        fyd_trace(fyd_ctx, "[VEC] %s = embed(...) -> %s", fyd_s->fyd_nome, fyd_buf);
    else if (fyd_s->fyd_expr && fyd_s->fyd_expr->fyd_tipo == FYD_EXPR_VETOR_LITERAL)
        fyd_trace(fyd_ctx, "[VEC] %s = %s", fyd_s->fyd_nome, fyd_buf);
    else
        fyd_trace(fyd_ctx, "[ALGEBRA] %s -> %s", fyd_s->fyd_nome, fyd_buf);
}

static FydFluxo fyd_importar(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydStmt *fyd_s,
                             FydValor *fyd_retorno) {
    if (!fyd_caminho_seguro(fyd_s->fyd_texto) ||
        strlen(fyd_s->fyd_texto) < 4 ||
        strcmp(fyd_s->fyd_texto + strlen(fyd_s->fyd_texto) - 4, ".nrl") != 0) {
        fyd_erro(fyd_ctx, fyd_s->fyd_linha, "modulo com caminho inseguro ou sem .nrl",
                 "use importar \"modulo.nrl\" dentro da pasta do projeto, sem ..");
        return FYD_ERRO;
    }
    char fyd_caminho[PATH_MAX];
    fyd_juntar_caminho(fyd_caminho, sizeof(fyd_caminho), fyd_ctx->fyd_pasta_atual, fyd_s->fyd_texto);
    char fyd_canonico[PATH_MAX];
    if (!realpath(fyd_caminho, fyd_canonico)) {
        char fyd_msg[320];
        snprintf(fyd_msg, sizeof(fyd_msg), "modulo '%s' nao encontrado", fyd_s->fyd_texto);
        fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg, "confira o nome e a pasta do modulo .nrl");
        return FYD_ERRO;
    }
    for (int fyd_i = 0; fyd_i < fyd_ctx->fyd_topo_modulos; fyd_i++) {
        if (strcmp(fyd_ctx->fyd_pilha_modulos[fyd_i], fyd_canonico) == 0) {
            char fyd_msg[320];
            snprintf(fyd_msg, sizeof(fyd_msg), "importacao em circulo envolvendo '%s'", fyd_s->fyd_texto);
            fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg, "remova um dos importar que fecha o circulo");
            return FYD_ERRO;
        }
    }
    for (int fyd_i = 0; fyd_i < fyd_ctx->fyd_qtd_modulos; fyd_i++) {
        if (strcmp(fyd_ctx->fyd_modulos[fyd_i], fyd_canonico) == 0) {
            fyd_trace(fyd_ctx, "[MODULO] '%s' ja importado, pulando", fyd_s->fyd_texto);
            return FYD_OK;
        }
    }
    if (fyd_ctx->fyd_qtd_modulos >= FYD_MAX_MODULOS || fyd_ctx->fyd_topo_modulos >= FYD_MAX_MODULOS) {
        fyd_erro(fyd_ctx, fyd_s->fyd_linha, "modulos demais", "reduza o numero de importar");
        return FYD_ERRO;
    }
    char *fyd_src = fyd_ler_arquivo_limite(fyd_canonico, 1024 * 1024);
    if (!fyd_src) {
        fyd_erro(fyd_ctx, fyd_s->fyd_linha, "nao consegui ler o modulo", "confira se e texto .nrl de ate 1 MiB");
        return FYD_ERRO;
    }
    NrlRuntime fyd_rt_modulo;
    nrl_runtime_init(&fyd_rt_modulo);
    char fyd_err[768];
    if (!nrl_parse_file_source(&fyd_rt_modulo, fyd_src, fyd_err, sizeof(fyd_err))) {
        fprintf(stderr, "Erro de sintaxe no modulo '%s': %s\n", fyd_s->fyd_texto, fyd_err);
        fyd_ctx->fyd_erro_mostrado = true;
        free(fyd_src);
        return FYD_ERRO;
    }
    snprintf(fyd_ctx->fyd_modulos[fyd_ctx->fyd_qtd_modulos++], PATH_MAX, "%s", fyd_canonico);
    snprintf(fyd_ctx->fyd_pilha_modulos[fyd_ctx->fyd_topo_modulos++], PATH_MAX, "%s", fyd_canonico);
    char fyd_pasta_antiga[PATH_MAX];
    snprintf(fyd_pasta_antiga, sizeof(fyd_pasta_antiga), "%s", fyd_ctx->fyd_pasta_atual);
    snprintf(fyd_ctx->fyd_pasta_atual, sizeof(fyd_ctx->fyd_pasta_atual), "%s", fyd_canonico);
    char *fyd_barra = strrchr(fyd_ctx->fyd_pasta_atual, '/');
    if (fyd_barra) *fyd_barra = '\0';
    fyd_trace(fyd_ctx, "[MODULO] importando '%s'", fyd_s->fyd_texto);
    FydFluxo fyd_fluxo = fyd_executar_lista(fyd_ctx, fyd_amb, fyd_rt_modulo.fyd_programa, fyd_retorno);
    snprintf(fyd_ctx->fyd_pasta_atual, sizeof(fyd_ctx->fyd_pasta_atual), "%s", fyd_pasta_antiga);
    fyd_ctx->fyd_topo_modulos--;
    free(fyd_src);
    return fyd_fluxo;
}

static FydFluxo fyd_retorno_final(FydContexto *fyd_ctx, FydAmbiente *fyd_amb, FydStmt *fyd_s) {
    FydExpr *fyd_e = fyd_s->fyd_expr;
    if (fyd_e->fyd_tipo == FYD_EXPR_CHAMADA && strcmp(fyd_e->fyd_nome, "decode") == 0 &&
        fyd_e->fyd_qtd_args == 2) {
        FydValor fyd_final, fyd_resp;
        if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_args[0], &fyd_final) ||
            !fyd_avaliar(fyd_ctx, fyd_amb, fyd_e->fyd_args[1], &fyd_resp)) return FYD_ERRO;
        NrlVec fyd_vec;
        if (!fyd_como_vetor(fyd_ctx, fyd_s->fyd_linha, &fyd_final, &fyd_vec, "return decode")) return FYD_ERRO;
        if (fyd_resp.fyd_tipo != FYD_TIPO_RESPOSTA && fyd_resp.fyd_tipo != FYD_TIPO_FRAME) {
            char fyd_msg[256];
            snprintf(fyd_msg, sizeof(fyd_msg), "frame de resposta esperava resposta, mas recebeu %s",
                     fyd_nome_tipo(fyd_resp.fyd_tipo));
            fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg, "use o nome criado por send_recv ou confira o nome");
            return FYD_ERRO;
        }
        const char *fyd_nome_final = fyd_e->fyd_args[0]->fyd_tipo == FYD_EXPR_VARIAVEL
                                     ? fyd_e->fyd_args[0]->fyd_nome : "final";
        char fyd_vbuf[256];
        nrl_vec_format(&fyd_vec, fyd_vbuf, sizeof(fyd_vbuf));
        double fyd_sim = nrl_vec_cosine_sim(&fyd_vec, &fyd_resp.fyd_frame.signal_vec);
        const char *fyd_texto = fyd_resp.fyd_frame.decoded_reply[0]
                                ? fyd_resp.fyd_frame.decoded_reply : fyd_vec.source_text;
        char fyd_esc[NRL_MAX_TEXT * 2];
        nrl_json_escape(fyd_texto, fyd_esc, sizeof(fyd_esc));
        char fyd_json[NRL_MAX_TEXT * 2 + 512];
        snprintf(fyd_json, sizeof(fyd_json),
                 "{\"linguagem\":\"Neuralese\",\"protocolo\":\"NRL1\",\"alinhamento_vetorial\":%.4f,\"resultado\":\"%s\"}",
                 fyd_sim, fyd_esc);
        FjParse fyd_check;
        fjparse_inicializar(&fyd_check, fyd_json, strlen(fyd_json));
        if (!fjparse_executar(&fyd_check)) {
            fprintf(stderr, "[ERRO] linha %d: JSON final invalido: %s. Sugestao: confira caracteres especiais do texto.\n",
                    fyd_s->fyd_linha, fjparse_erro(&fyd_check));
            fyd_ctx->fyd_erro_mostrado = true;
            return FYD_ERRO;
        }
        printf("\n=== RETORNO NEURALESE ===\n");
        printf("Vetor Final (%s): %s\n", fyd_nome_final, fyd_vbuf);
        printf("Alinhamento Vetorial: %.4f\n", fyd_sim);
        printf("Entrega ao Usuario:\n%s\n", fyd_texto);
        printf("\nJSON Validado (fyd_jparse):\n%s\n", fyd_json);
        fyd_trace(fyd_ctx, "[RETORNO] alinhamento %.4f", fyd_sim);
        return FYD_FINAL;
    }
    FydValor fyd_v;
    if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_e, &fyd_v)) return FYD_ERRO;
    char fyd_buf[4096], fyd_esc[8192], fyd_json[8704];
    fyd_formatar_valor(&fyd_v, fyd_buf, sizeof(fyd_buf));
    nrl_json_escape(fyd_buf, fyd_esc, sizeof(fyd_esc));
    snprintf(fyd_json, sizeof(fyd_json),
             "{\"linguagem\":\"Neuralese\",\"protocolo\":\"NRL1\",\"tipo\":\"%s\",\"resultado\":\"%s\"}",
             fyd_nome_tipo(fyd_v.fyd_tipo), fyd_esc);
    printf("\n=== RETORNO NEURALESE ===\n%s\n\nJSON Validado (fyd_jparse):\n%s\n", fyd_buf, fyd_json);
    return FYD_FINAL;
}

static FydFluxo fyd_executar_stmt(FydContexto *fyd_ctx, FydAmbiente *fyd_amb,
                                  FydStmt *fyd_s, FydValor *fyd_retorno) {
    switch (fyd_s->fyd_tipo) {
        case FYD_STMT_CANAL: {
            if (fyd_buscar_local(fyd_amb, fyd_s->fyd_nome)) {
                char fyd_msg[224];
                snprintf(fyd_msg, sizeof(fyd_msg), "canal '%s' ja foi declarado", fyd_s->fyd_nome);
                fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg, "use outro nome para o novo canal");
                return FYD_ERRO;
            }
            FydValor fyd_v;
            memset(&fyd_v, 0, sizeof(fyd_v));
            fyd_v.fyd_tipo = FYD_TIPO_CANAL;
            fyd_v.fyd_canal = fyd_s->fyd_canal;
            fyd_definir(fyd_amb, fyd_s->fyd_nome, &fyd_v);
            fyd_trace(fyd_ctx, "[WIRE] Canal '%s' registrado (protocolo=%s, mode=0x%02X)",
                      fyd_s->fyd_nome, fyd_s->fyd_canal.protocol, fyd_s->fyd_canal.mode);
            return FYD_OK;
        }
        case FYD_STMT_DECLARAR: {
            FydValor fyd_v;
            if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, &fyd_v) ||
                !fyd_conferir_tipo(fyd_ctx, fyd_s, &fyd_v)) return FYD_ERRO;
            fyd_definir(fyd_amb, fyd_s->fyd_nome, &fyd_v);
            fyd_trace_declaracao(fyd_ctx, fyd_s, &fyd_v);
            return FYD_OK;
        }
        case FYD_STMT_ATRIBUIR: {
            FydVariavel *fyd_var = fyd_buscar(fyd_amb, fyd_s->fyd_nome);
            if (!fyd_var) {
                char fyd_msg[224];
                snprintf(fyd_msg, sizeof(fyd_msg), "variavel '%s' nao encontrada para atribuir", fyd_s->fyd_nome);
                fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg,
                         "declare antes com texto, numero, vetor ou outro tipo");
                return FYD_ERRO;
            }
            FydValor fyd_v;
            if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, &fyd_v)) return FYD_ERRO;
            bool fyd_compativel = fyd_var->fyd_valor.fyd_tipo == fyd_v.fyd_tipo ||
                (fyd_var->fyd_valor.fyd_tipo == FYD_TIPO_VETOR && fyd_v.fyd_tipo == FYD_TIPO_RESPOSTA);
            if (!fyd_compativel) {
                char fyd_msg[320];
                snprintf(fyd_msg, sizeof(fyd_msg), "'%s' e %s, mas recebeu %s",
                         fyd_s->fyd_nome, fyd_nome_tipo(fyd_var->fyd_valor.fyd_tipo),
                         fyd_nome_tipo(fyd_v.fyd_tipo));
                fyd_erro(fyd_ctx, fyd_s->fyd_linha, fyd_msg, "atribua valor do mesmo tipo da variavel");
                return FYD_ERRO;
            }
            if (fyd_var->fyd_valor.fyd_tipo == FYD_TIPO_VETOR && fyd_v.fyd_tipo == FYD_TIPO_RESPOSTA) {
                NrlVec fyd_vec = fyd_v.fyd_frame.signal_vec;
                memset(&fyd_v, 0, sizeof(fyd_v));
                fyd_v.fyd_tipo = FYD_TIPO_VETOR;
                fyd_v.fyd_vetor = fyd_vec;
            }
            fyd_var->fyd_valor = fyd_v;
            return FYD_OK;
        }
        case FYD_STMT_SE: {
            FydValor fyd_cond;
            bool fyd_v;
            if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, &fyd_cond) ||
                !fyd_verdadeiro(fyd_ctx, fyd_s->fyd_linha, &fyd_cond, &fyd_v)) return FYD_ERRO;
            fyd_trace(fyd_ctx, "[SE] linha %d: condicao %s", fyd_s->fyd_linha,
                      fyd_v ? "verdadeira" : "falsa");
            if (fyd_v) return fyd_executar_lista(fyd_ctx, fyd_amb, fyd_s->fyd_bloco, fyd_retorno);
            if (fyd_s->fyd_senao) {
                fyd_trace(fyd_ctx, "[SENAO] linha %d: executando alternativa", fyd_s->fyd_linha);
                return fyd_executar_lista(fyd_ctx, fyd_amb, fyd_s->fyd_senao, fyd_retorno);
            }
            return FYD_OK;
        }
        case FYD_STMT_REPITA: {
            FydValor fyd_inicio_v, fyd_fim_v;
            if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, &fyd_inicio_v)) return FYD_ERRO;
            double fyd_inicio = 1, fyd_fim;
            if (fyd_s->fyd_expr2) {
                if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr2, &fyd_fim_v)) return FYD_ERRO;
                if (fyd_inicio_v.fyd_tipo != FYD_TIPO_NUMERO || fyd_fim_v.fyd_tipo != FYD_TIPO_NUMERO) {
                    fyd_erro(fyd_ctx, fyd_s->fyd_linha, "repita esperava numeros no inicio e no fim",
                             "use repita i de 1 ate 3 { ... }");
                    return FYD_ERRO;
                }
                fyd_inicio = fyd_inicio_v.fyd_numero;
                fyd_fim = fyd_fim_v.fyd_numero;
            } else {
                if (fyd_inicio_v.fyd_tipo != FYD_TIPO_NUMERO) {
                    fyd_erro(fyd_ctx, fyd_s->fyd_linha, "repita esperava numero de vezes",
                             "use repita 3 { ... }");
                    return FYD_ERRO;
                }
                fyd_fim = fyd_inicio_v.fyd_numero;
            }
            long fyd_total = fyd_fim >= fyd_inicio ? (long)floor(fyd_fim - fyd_inicio) + 1 : 0;
            if (fyd_s->fyd_expr2 == NULL) fyd_total = fyd_fim > 0 ? (long)floor(fyd_fim) : 0;
            fyd_trace(fyd_ctx, "[REPITA] linha %d: %ld vez(es)", fyd_s->fyd_linha, fyd_total);
            for (long fyd_i = 0; fyd_i < fyd_total; fyd_i++) {
                if (++fyd_ctx->fyd_iteracoes > FYD_MAX_ITERACOES) {
                    fyd_erro(fyd_ctx, fyd_s->fyd_linha, "repeticoes demais", "reduza o repita ou confira a condicao");
                    return FYD_ERRO;
                }
                if (fyd_s->fyd_nome[0]) {
                    FydValor fyd_contador = fyd_valor_numero(fyd_inicio + (double)fyd_i);
                    FydVariavel *fyd_var = fyd_buscar(fyd_amb, fyd_s->fyd_nome);
                    if (fyd_var) fyd_var->fyd_valor = fyd_contador;
                    else fyd_definir(fyd_amb, fyd_s->fyd_nome, &fyd_contador);
                }
                fyd_trace(fyd_ctx, "[REPITA] volta %ld de %ld", fyd_i + 1, fyd_total);
                FydFluxo fyd_fluxo = fyd_executar_lista(fyd_ctx, fyd_amb, fyd_s->fyd_bloco, fyd_retorno);
                if (fyd_fluxo != FYD_OK) return fyd_fluxo;
            }
            return FYD_OK;
        }
        case FYD_STMT_ENQUANTO: {
            long fyd_volta = 0;
            for (;;) {
                FydValor fyd_cond;
                bool fyd_v;
                if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, &fyd_cond) ||
                    !fyd_verdadeiro(fyd_ctx, fyd_s->fyd_linha, &fyd_cond, &fyd_v)) return FYD_ERRO;
                fyd_trace(fyd_ctx, "[ENQUANTO] linha %d: condicao %s", fyd_s->fyd_linha,
                          fyd_v ? "verdadeira" : "falsa");
                if (!fyd_v) break;
                if (++fyd_ctx->fyd_iteracoes > FYD_MAX_ITERACOES) {
                    fyd_erro(fyd_ctx, fyd_s->fyd_linha, "enquanto repetiu demais",
                             "altere a variavel da condicao dentro do bloco");
                    return FYD_ERRO;
                }
                fyd_trace(fyd_ctx, "[ENQUANTO] volta %ld", ++fyd_volta);
                FydFluxo fyd_fluxo = fyd_executar_lista(fyd_ctx, fyd_amb, fyd_s->fyd_bloco, fyd_retorno);
                if (fyd_fluxo != FYD_OK) return fyd_fluxo;
            }
            return FYD_OK;
        }
        case FYD_STMT_FUNCAO: {
            FydFuncao *fyd_fn = fyd_buscar_funcao(fyd_ctx, fyd_s->fyd_nome);
            if (!fyd_fn) {
                fyd_fn = (FydFuncao *)calloc(1, sizeof(FydFuncao));
                snprintf(fyd_fn->fyd_nome, sizeof(fyd_fn->fyd_nome), "%s", fyd_s->fyd_nome);
                fyd_fn->fyd_proxima = fyd_ctx->fyd_funcoes;
                fyd_ctx->fyd_funcoes = fyd_fn;
            }
            fyd_fn->fyd_decl = fyd_s;
            fyd_trace(fyd_ctx, "[FUNCAO] definida %s(%d parametro(s))", fyd_s->fyd_nome, fyd_s->fyd_qtd_parametros);
            return FYD_OK;
        }
        case FYD_STMT_RETORNAR: {
            if (!fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, fyd_retorno)) return FYD_ERRO;
            return FYD_RETORNO;
        }
        case FYD_STMT_RETORNO_FINAL:
            return fyd_retorno_final(fyd_ctx, fyd_amb, fyd_s);
        case FYD_STMT_EXPRESSAO: {
            FydValor fyd_v;
            return fyd_avaliar(fyd_ctx, fyd_amb, fyd_s->fyd_expr, &fyd_v) ? FYD_OK : FYD_ERRO;
        }
        case FYD_STMT_IMPORTAR:
            return fyd_importar(fyd_ctx, fyd_amb, fyd_s, fyd_retorno);
    }
    return FYD_ERRO;
}

static FydFluxo fyd_executar_lista(FydContexto *fyd_ctx, FydAmbiente *fyd_amb,
                                   FydStmt *fyd_s, FydValor *fyd_retorno) {
    for (; fyd_s; fyd_s = fyd_s->fyd_proximo) {
        FydFluxo fyd_fluxo = fyd_executar_stmt(fyd_ctx, fyd_amb, fyd_s, fyd_retorno);
        if (fyd_fluxo != FYD_OK) return fyd_fluxo;
    }
    return FYD_OK;
}

static void fyd_escrever_trace_html(FydContexto *fyd_ctx) {
    const char *fyd_caminho = fyd_ctx->fyd_rt->fyd_trace_html;
    if (!fyd_caminho[0]) return;
    FILE *fyd_f = fopen(fyd_caminho, "w");
    if (!fyd_f) {
        fprintf(stderr, "[ERRO] nao consegui escrever trace HTML '%s'.\n", fyd_caminho);
        return;
    }
    fprintf(fyd_f, "<!doctype html><html lang=\"pt-BR\"><head><meta charset=\"utf-8\">"
                   "<title>Trace Neuralese %s</title>"
                   "<style>body{font-family:system-ui;background:#0d0718;color:#f4efff;margin:2rem}"
                   "h1{color:#b388ff}li{background:#1c1033;border:1px solid #4b2a85;border-radius:8px;"
                   "padding:.6rem;margin:.4rem 0;white-space:pre-wrap}code{color:#7ee7ff}</style></head><body>",
            FYD_NEURALESE_VERSAO);
    fprintf(fyd_f, "<h1>Trace Neuralese %s</h1><p>Autoria: Adiel Santos Fontes</p><ol>",
            FYD_NEURALESE_VERSAO);
    for (int fyd_i = 0; fyd_i < fyd_ctx->fyd_qtd_eventos; fyd_i++) {
        fprintf(fyd_f, "<li><code>");
        for (const char *fyd_p = fyd_ctx->fyd_eventos[fyd_i]; *fyd_p; fyd_p++) {
            if (*fyd_p == '<') fputs("&lt;", fyd_f);
            else if (*fyd_p == '>') fputs("&gt;", fyd_f);
            else if (*fyd_p == '&') fputs("&amp;", fyd_f);
            else fputc(*fyd_p, fyd_f);
        }
        fprintf(fyd_f, "</code></li>");
    }
    fprintf(fyd_f, "</ol></body></html>\n");
    fclose(fyd_f);
    if (fyd_ctx->fyd_rt->trace_mode) printf("[TRACE-HTML] %s\n", fyd_caminho);
}

int nrl_run(NrlRuntime *rt) {
    if (!rt || !rt->fyd_programa) return 1;
    FydContexto fyd_ctx;
    memset(&fyd_ctx, 0, sizeof(fyd_ctx));
    fyd_ctx.fyd_rt = rt;
    if (!rt->fyd_pasta_projeto[0]) snprintf(rt->fyd_pasta_projeto, sizeof(rt->fyd_pasta_projeto), ".");
    snprintf(fyd_ctx.fyd_pasta_atual, sizeof(fyd_ctx.fyd_pasta_atual), "%s", rt->fyd_pasta_projeto);
    if (rt->fyd_arquivo[0]) {
        char fyd_canonico[PATH_MAX];
        if (realpath(rt->fyd_arquivo, fyd_canonico)) {
            snprintf(fyd_ctx.fyd_modulos[fyd_ctx.fyd_qtd_modulos++], PATH_MAX, "%s", fyd_canonico);
            snprintf(fyd_ctx.fyd_pilha_modulos[fyd_ctx.fyd_topo_modulos++], PATH_MAX, "%s", fyd_canonico);
        }
    }
    FydValor fyd_retorno;
    memset(&fyd_retorno, 0, sizeof(fyd_retorno));
    FydFluxo fyd_fluxo = fyd_executar_lista(&fyd_ctx, &fyd_ctx.fyd_global, rt->fyd_programa, &fyd_retorno);
    fyd_escrever_trace_html(&fyd_ctx);
    return fyd_fluxo == FYD_ERRO ? 1 : 0;
}
