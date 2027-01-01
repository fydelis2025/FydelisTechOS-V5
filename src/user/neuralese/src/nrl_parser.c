#include "neuralese.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *fyd_p;
    const char *fyd_inicio;
    char *fyd_erro;
    size_t fyd_erro_max;
    bool fyd_falhou;
} FydParser;

static FydExpr *fyd_parse_expr(FydParser *fyd_ps);
static FydStmt *fyd_parse_stmt(FydParser *fyd_ps);
static FydStmt *fyd_parse_bloco(FydParser *fyd_ps);

static int fyd_linha(FydParser *fyd_ps) {
    int fyd_n = 1;
    for (const char *fyd_q = fyd_ps->fyd_inicio; fyd_q < fyd_ps->fyd_p && *fyd_q; fyd_q++)
        if (*fyd_q == '\n') fyd_n++;
    return fyd_n;
}

static const char *fyd_sugestao(const char *fyd_msg) {
    if (strstr(fyd_msg, "embed")) return "escreva vec nome = embed(\"texto\")";
    if (strstr(fyd_msg, "se")) return "escreva se condicao { ... } senao { ... }";
    if (strstr(fyd_msg, "repita")) return "escreva repita 3 { ... } ou repita i de 1 ate 3 { ... }";
    if (strstr(fyd_msg, "enquanto")) return "escreva enquanto condicao { ... } e altere a condicao dentro do bloco";
    if (strstr(fyd_msg, "funcao")) return "escreva funcao nome(parametro) { retornar parametro }";
    if (strstr(fyd_msg, "importar")) return "escreva importar \"modulo.nrl\" com caminho relativo seguro";
    if (strstr(fyd_msg, "wire") || strstr(fyd_msg, "canal") || strstr(fyd_msg, "Campo"))
        return "use protocol/protocolo, mode/modo e weights/pesos dentro de wire nome { ... }";
    if (strstr(fyd_msg, "hadamard")) return "escreva vec sinal = hadamard(vetor_a, vetor_b)";
    if (strstr(fyd_msg, "pack")) return "escreva frame quadro = pack(canal, sinal, foco)";
    if (strstr(fyd_msg, "send_recv")) return "escreva resposta resp = send_recv(IA_A -> IA_B, quadro)";
    if (strstr(fyd_msg, "decode") || strstr(fyd_msg, "return"))
        return "termine com return decode(vetor_final, resp)";
    if (strstr(fyd_msg, "vetor") || strstr(fyd_msg, "Vetor") || strstr(fyd_msg, "weights"))
        return "confira os nomes declarados antes e use no maximo 8 numeros";
    return "compare a linha com os exemplos em examples/";
}

static bool fyd_falhar(FydParser *fyd_ps, const char *fyd_msg) {
    if (!fyd_ps->fyd_falhou && fyd_ps->fyd_erro && fyd_ps->fyd_erro_max) {
        snprintf(fyd_ps->fyd_erro, fyd_ps->fyd_erro_max,
                 "linha %d: %s. Sugestao: %s.", fyd_linha(fyd_ps), fyd_msg, fyd_sugestao(fyd_msg));
    }
    fyd_ps->fyd_falhou = true;
    return false;
}

static bool fyd_falhar_linha(FydParser *fyd_ps, int fyd_linha_erro, const char *fyd_msg) {
    if (!fyd_ps->fyd_falhou && fyd_ps->fyd_erro && fyd_ps->fyd_erro_max) {
        snprintf(fyd_ps->fyd_erro, fyd_ps->fyd_erro_max,
                 "linha %d: %s. Sugestao: %s.", fyd_linha_erro, fyd_msg, fyd_sugestao(fyd_msg));
    }
    fyd_ps->fyd_falhou = true;
    return false;
}

static void fyd_pular(FydParser *fyd_ps) {
    for (;;) {
        while (*fyd_ps->fyd_p && (unsigned char)*fyd_ps->fyd_p <= 32) fyd_ps->fyd_p++;
        if (*fyd_ps->fyd_p == '#' ||
            (fyd_ps->fyd_p[0] == '/' && fyd_ps->fyd_p[1] == '/')) {
            while (*fyd_ps->fyd_p && *fyd_ps->fyd_p != '\n') fyd_ps->fyd_p++;
        } else break;
    }
}

static bool fyd_eh_ident_inicio(unsigned char fyd_c) {
    return isalpha(fyd_c) || fyd_c == '_' || fyd_c >= 128;
}
static bool fyd_eh_ident(unsigned char fyd_c) {
    return isalnum(fyd_c) || fyd_c == '_' || fyd_c >= 128;
}

static bool fyd_ler_ident(FydParser *fyd_ps, char *fyd_out, size_t fyd_max) {
    fyd_pular(fyd_ps);
    if (!fyd_eh_ident_inicio((unsigned char)*fyd_ps->fyd_p)) return false;
    size_t fyd_i = 0;
    while (fyd_eh_ident((unsigned char)*fyd_ps->fyd_p)) {
        if (fyd_i + 1 < fyd_max) fyd_out[fyd_i++] = *fyd_ps->fyd_p;
        fyd_ps->fyd_p++;
    }
    fyd_out[fyd_i] = '\0';
    return true;
}

static bool fyd_olhar_ident(FydParser *fyd_ps, char *fyd_out, size_t fyd_max) {
    const char *fyd_salvo = fyd_ps->fyd_p;
    bool fyd_ok = fyd_ler_ident(fyd_ps, fyd_out, fyd_max);
    fyd_ps->fyd_p = fyd_salvo;
    return fyd_ok;
}

static bool fyd_consumir_palavra(FydParser *fyd_ps, const char *fyd_palavra) {
    char fyd_id[NRL_MAX_NAME];
    const char *fyd_salvo = fyd_ps->fyd_p;
    if (fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id)) && strcmp(fyd_id, fyd_palavra) == 0)
        return true;
    fyd_ps->fyd_p = fyd_salvo;
    return false;
}

static bool fyd_esperar(FydParser *fyd_ps, char fyd_ch) {
    fyd_pular(fyd_ps);
    if (*fyd_ps->fyd_p == fyd_ch) { fyd_ps->fyd_p++; return true; }
    return false;
}

static bool fyd_ler_texto(FydParser *fyd_ps, char *fyd_out, size_t fyd_max) {
    fyd_pular(fyd_ps);
    if (*fyd_ps->fyd_p != '"') return false;
    fyd_ps->fyd_p++;
    size_t fyd_i = 0;
    while (*fyd_ps->fyd_p && *fyd_ps->fyd_p != '"') {
        char fyd_c = *fyd_ps->fyd_p++;
        if (fyd_c == '\\' && *fyd_ps->fyd_p) {
            fyd_c = *fyd_ps->fyd_p++;
            if (fyd_c == 'n') fyd_c = '\n';
            else if (fyd_c == 't') fyd_c = '\t';
            else if (fyd_c == 'r') fyd_c = '\r';
        }
        if (fyd_i + 1 < fyd_max) fyd_out[fyd_i++] = fyd_c;
    }
    fyd_out[fyd_i] = '\0';
    if (*fyd_ps->fyd_p != '"') return false;
    fyd_ps->fyd_p++;
    return true;
}

static FydExpr *fyd_nova_expr(FydParser *fyd_ps, FydExprTipo fyd_tipo) {
    FydExpr *fyd_e = (FydExpr *)calloc(1, sizeof(FydExpr));
    if (fyd_e) { fyd_e->fyd_tipo = fyd_tipo; fyd_e->fyd_linha = fyd_linha(fyd_ps); }
    return fyd_e;
}
static FydStmt *fyd_novo_stmt(FydParser *fyd_ps, FydStmtTipo fyd_tipo) {
    FydStmt *fyd_s = (FydStmt *)calloc(1, sizeof(FydStmt));
    if (fyd_s) { fyd_s->fyd_tipo = fyd_tipo; fyd_s->fyd_linha = fyd_linha(fyd_ps); }
    return fyd_s;
}

static int fyd_ler_lista_numeros(FydParser *fyd_ps, double *fyd_arr, int fyd_max) {
    if (!fyd_esperar(fyd_ps, '[')) return -1;
    int fyd_n = 0;
    for (;;) {
        fyd_pular(fyd_ps);
        if (*fyd_ps->fyd_p == ']') { fyd_ps->fyd_p++; break; }
        char *fyd_fim = NULL;
        double fyd_v = strtod(fyd_ps->fyd_p, &fyd_fim);
        if (fyd_fim == fyd_ps->fyd_p || !isfinite(fyd_v)) return -1;
        fyd_ps->fyd_p = fyd_fim;
        if (fyd_n >= fyd_max) return -2;
        fyd_arr[fyd_n++] = fyd_v;
        fyd_pular(fyd_ps);
        if (*fyd_ps->fyd_p == ',') fyd_ps->fyd_p++;
    }
    return fyd_n;
}

static FydExpr *fyd_parse_primaria(FydParser *fyd_ps) {
    fyd_pular(fyd_ps);
    int fyd_linha_expr = fyd_linha(fyd_ps);
    if (*fyd_ps->fyd_p == '(') {
        fyd_ps->fyd_p++;
        FydExpr *fyd_e = fyd_parse_expr(fyd_ps);
        if (!fyd_e || !fyd_esperar(fyd_ps, ')')) {
            fyd_falhar(fyd_ps, "Esperado ')' para fechar a expressao");
            return NULL;
        }
        return fyd_e;
    }
    if (*fyd_ps->fyd_p == '"') {
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_TEXTO);
        if (!fyd_ler_texto(fyd_ps, fyd_e->fyd_texto, sizeof(fyd_e->fyd_texto))) {
            fyd_falhar(fyd_ps, "Texto nao fechado com aspas");
            return NULL;
        }
        return fyd_e;
    }
    if (isdigit((unsigned char)*fyd_ps->fyd_p) ||
        (*fyd_ps->fyd_p == '.' && isdigit((unsigned char)fyd_ps->fyd_p[1]))) {
        char *fyd_fim = NULL;
        double fyd_v;
        if (fyd_ps->fyd_p[0] == '0' && (fyd_ps->fyd_p[1] == 'x' || fyd_ps->fyd_p[1] == 'X'))
            fyd_v = (double)strtol(fyd_ps->fyd_p, &fyd_fim, 0);
        else
            fyd_v = strtod(fyd_ps->fyd_p, &fyd_fim);
        if (fyd_fim == fyd_ps->fyd_p || !isfinite(fyd_v)) {
            fyd_falhar(fyd_ps, "Numero invalido");
            return NULL;
        }
        fyd_ps->fyd_p = fyd_fim;
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_NUMERO);
        fyd_e->fyd_numero = fyd_v;
        return fyd_e;
    }
    char fyd_id[NRL_MAX_NAME];
    if (!fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id))) {
        fyd_falhar(fyd_ps, "Expressao invalida");
        return NULL;
    }
    if (strcmp(fyd_id, "verdadeiro") == 0 || strcmp(fyd_id, "true") == 0 ||
        strcmp(fyd_id, "falso") == 0 || strcmp(fyd_id, "false") == 0) {
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_BOOLEANO);
        fyd_e->fyd_booleano = strcmp(fyd_id, "verdadeiro") == 0 || strcmp(fyd_id, "true") == 0;
        return fyd_e;
    }
    fyd_pular(fyd_ps);
    if (*fyd_ps->fyd_p != '(') {
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_VARIAVEL);
        fyd_e->fyd_linha = fyd_linha_expr;
        snprintf(fyd_e->fyd_nome, sizeof(fyd_e->fyd_nome), "%s", fyd_id);
        return fyd_e;
    }
    fyd_ps->fyd_p++;
    if (strcmp(fyd_id, "vec") == 0 || strcmp(fyd_id, "vetor") == 0) {
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_VETOR_LITERAL);
        fyd_e->fyd_linha = fyd_linha_expr;
        fyd_e->fyd_qtd_literais = fyd_ler_lista_numeros(fyd_ps, fyd_e->fyd_literais, NRL_VEC_DIM);
        if (fyd_e->fyd_qtd_literais == -2) {
            fyd_falhar(fyd_ps, "Vetor passa de 8 numeros");
            return NULL;
        }
        if (fyd_e->fyd_qtd_literais <= 0 || !fyd_esperar(fyd_ps, ')')) {
            fyd_falhar(fyd_ps, "Uso esperado: vec([v1, v2, ...])");
            return NULL;
        }
        return fyd_e;
    }
    if (strcmp(fyd_id, "send_recv") == 0) {
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_ENVIO);
        fyd_e->fyd_linha = fyd_linha_expr;
        snprintf(fyd_e->fyd_nome, sizeof(fyd_e->fyd_nome), "%s", fyd_id);
        if (!fyd_ler_ident(fyd_ps, fyd_e->fyd_emissor, sizeof(fyd_e->fyd_emissor))) {
            fyd_falhar(fyd_ps, "Esperado agente emissor em send_recv");
            return NULL;
        }
        fyd_pular(fyd_ps);
        if (!(fyd_ps->fyd_p[0] == '-' && fyd_ps->fyd_p[1] == '>')) {
            fyd_falhar(fyd_ps, "Esperado '->' entre inteligencias em send_recv");
            return NULL;
        }
        fyd_ps->fyd_p += 2;
        if (!fyd_ler_ident(fyd_ps, fyd_e->fyd_receptor, sizeof(fyd_e->fyd_receptor)) ||
            !fyd_esperar(fyd_ps, ',')) {
            fyd_falhar(fyd_ps, "Uso esperado: send_recv(IA_A -> IA_B, quadro)");
            return NULL;
        }
        fyd_e->fyd_args[0] = fyd_parse_expr(fyd_ps);
        fyd_e->fyd_qtd_args = 1;
        if (!fyd_e->fyd_args[0] || !fyd_esperar(fyd_ps, ')')) {
            fyd_falhar(fyd_ps, "Uso esperado: send_recv(IA_A -> IA_B, quadro)");
            return NULL;
        }
        return fyd_e;
    }
    FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_CHAMADA);
    fyd_e->fyd_linha = fyd_linha_expr;
    snprintf(fyd_e->fyd_nome, sizeof(fyd_e->fyd_nome), "%s", fyd_id);
    fyd_pular(fyd_ps);
    if (*fyd_ps->fyd_p == ')') { fyd_ps->fyd_p++; return fyd_e; }
    for (;;) {
        if (fyd_e->fyd_qtd_args >= NRL_MAX_ARGS) {
            fyd_falhar(fyd_ps, "Chamada com argumentos demais");
            return NULL;
        }
        FydExpr *fyd_arg = fyd_parse_expr(fyd_ps);
        if (!fyd_arg) return NULL;
        fyd_e->fyd_args[fyd_e->fyd_qtd_args++] = fyd_arg;
        if (fyd_esperar(fyd_ps, ',')) continue;
        if (fyd_esperar(fyd_ps, ')')) break;
        char fyd_msg[160];
        snprintf(fyd_msg, sizeof(fyd_msg), "Uso esperado: %s(argumento, ...)", fyd_id);
        fyd_falhar_linha(fyd_ps, fyd_linha_expr, fyd_msg);
        return NULL;
    }
    return fyd_e;
}

static FydExpr *fyd_parse_unaria(FydParser *fyd_ps) {
    fyd_pular(fyd_ps);
    if (*fyd_ps->fyd_p == '-' || *fyd_ps->fyd_p == '!') {
        char fyd_op = *fyd_ps->fyd_p++;
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_UNARIA);
        snprintf(fyd_e->fyd_operador, sizeof(fyd_e->fyd_operador), "%c", fyd_op);
        fyd_e->fyd_esq = fyd_parse_unaria(fyd_ps);
        return fyd_e->fyd_esq ? fyd_e : NULL;
    }
    if (fyd_consumir_palavra(fyd_ps, "nao")) {
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_UNARIA);
        snprintf(fyd_e->fyd_operador, sizeof(fyd_e->fyd_operador), "!");
        fyd_e->fyd_esq = fyd_parse_unaria(fyd_ps);
        return fyd_e->fyd_esq ? fyd_e : NULL;
    }
    return fyd_parse_primaria(fyd_ps);
}

typedef FydExpr *(*FydNivelFn)(FydParser *);
static FydExpr *fyd_parse_binario(FydParser *fyd_ps, FydNivelFn fyd_proximo,
                                  const char *const *fyd_ops, int fyd_qtd_ops) {
    FydExpr *fyd_esq = fyd_proximo(fyd_ps);
    if (!fyd_esq) return NULL;
    for (;;) {
        fyd_pular(fyd_ps);
        const char *fyd_op = NULL;
        const char *fyd_salvo = fyd_ps->fyd_p;
        for (int fyd_i = 0; fyd_i < fyd_qtd_ops; fyd_i++) {
            const char *fyd_cand = fyd_ops[fyd_i];
            size_t fyd_len = strlen(fyd_cand);
            if (isalpha((unsigned char)fyd_cand[0])) {
                char fyd_id[NRL_MAX_NAME];
                const char *fyd_antes = fyd_ps->fyd_p;
                if (fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id)) && strcmp(fyd_id, fyd_cand) == 0) {
                    fyd_op = fyd_cand;
                    break;
                }
                fyd_ps->fyd_p = fyd_antes;
            } else if (strncmp(fyd_ps->fyd_p, fyd_cand, fyd_len) == 0) {
                if (strcmp(fyd_cand, "=") == 0 && fyd_ps->fyd_p[1] == '=') continue;
                if ((strcmp(fyd_cand, "<") == 0 || strcmp(fyd_cand, ">") == 0) &&
                    fyd_ps->fyd_p[1] == '=') continue;
                fyd_ps->fyd_p += fyd_len;
                fyd_op = fyd_cand;
                break;
            }
        }
        if (!fyd_op) { fyd_ps->fyd_p = fyd_salvo; break; }
        FydExpr *fyd_dir = fyd_proximo(fyd_ps);
        if (!fyd_dir) return NULL;
        FydExpr *fyd_e = fyd_nova_expr(fyd_ps, FYD_EXPR_BINARIA);
        fyd_e->fyd_linha = fyd_esq->fyd_linha;
        snprintf(fyd_e->fyd_operador, sizeof(fyd_e->fyd_operador), "%s", fyd_op);
        fyd_e->fyd_esq = fyd_esq;
        fyd_e->fyd_dir = fyd_dir;
        fyd_esq = fyd_e;
    }
    return fyd_esq;
}

static FydExpr *fyd_parse_multiplicativo(FydParser *fyd_ps) {
    static const char *const fyd_ops[] = {"*", "/", "%"};
    return fyd_parse_binario(fyd_ps, fyd_parse_unaria, fyd_ops, 3);
}
static FydExpr *fyd_parse_aditivo(FydParser *fyd_ps) {
    static const char *const fyd_ops[] = {"+", "-"};
    return fyd_parse_binario(fyd_ps, fyd_parse_multiplicativo, fyd_ops, 2);
}
static FydExpr *fyd_parse_comparacao(FydParser *fyd_ps) {
    static const char *const fyd_ops[] = {"<=", ">=", "<", ">"};
    return fyd_parse_binario(fyd_ps, fyd_parse_aditivo, fyd_ops, 4);
}
static FydExpr *fyd_parse_igualdade(FydParser *fyd_ps) {
    static const char *const fyd_ops[] = {"==", "!="};
    return fyd_parse_binario(fyd_ps, fyd_parse_comparacao, fyd_ops, 2);
}
static FydExpr *fyd_parse_e(FydParser *fyd_ps) {
    static const char *const fyd_ops[] = {"e", "&&"};
    return fyd_parse_binario(fyd_ps, fyd_parse_igualdade, fyd_ops, 2);
}
static FydExpr *fyd_parse_expr(FydParser *fyd_ps) {
    static const char *const fyd_ops[] = {"ou", "||"};
    return fyd_parse_binario(fyd_ps, fyd_parse_e, fyd_ops, 2);
}

static bool fyd_eh_tipo(const char *fyd_id) {
    return strcmp(fyd_id, "texto") == 0 || strcmp(fyd_id, "numero") == 0 ||
           strcmp(fyd_id, "booleano") == 0 || strcmp(fyd_id, "vetor") == 0 ||
           strcmp(fyd_id, "vec") == 0 || strcmp(fyd_id, "frame") == 0 ||
           strcmp(fyd_id, "resposta") == 0;
}

static FydStmt *fyd_parse_canal(FydParser *fyd_ps) {
    FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_CANAL);
    snprintf(fyd_s->fyd_tipo_declarado, sizeof(fyd_s->fyd_tipo_declarado), "canal");
    snprintf(fyd_s->fyd_canal.protocol, sizeof(fyd_s->fyd_canal.protocol), "NRL1");
    fyd_s->fyd_canal.mode = 0x01;
    if (!fyd_ler_ident(fyd_ps, fyd_s->fyd_nome, sizeof(fyd_s->fyd_nome)) ||
        !fyd_esperar(fyd_ps, '{')) {
        fyd_falhar(fyd_ps, "Esperado nome e '{' na declaracao wire/canal");
        return NULL;
    }
    snprintf(fyd_s->fyd_canal.name, sizeof(fyd_s->fyd_canal.name), "%s", fyd_s->fyd_nome);
    for (;;) {
        fyd_pular(fyd_ps);
        if (*fyd_ps->fyd_p == '}') { fyd_ps->fyd_p++; return fyd_s; }
        if (*fyd_ps->fyd_p == '\0') {
            fyd_falhar(fyd_ps, "Bloco wire/canal nao fechado");
            return NULL;
        }
        char fyd_campo[NRL_MAX_NAME];
        if (!fyd_ler_ident(fyd_ps, fyd_campo, sizeof(fyd_campo)) || !fyd_esperar(fyd_ps, ':')) {
            fyd_falhar(fyd_ps, "Campo invalido em wire/canal");
            return NULL;
        }
        if (strcmp(fyd_campo, "protocol") == 0 || strcmp(fyd_campo, "protocolo") == 0) {
            char fyd_proto[64];
            if (!fyd_ler_texto(fyd_ps, fyd_proto, sizeof(fyd_proto))) {
                fyd_falhar(fyd_ps, "Protocol invalido em wire; use protocol: \"NRL1\"");
                return NULL;
            }
            if (strcmp(fyd_proto, "NRL1") != 0) {
                char fyd_msg[160];
                snprintf(fyd_msg, sizeof(fyd_msg), "Protocolo '%s' nao suportado nesta versao; use NRL1", fyd_proto);
                fyd_falhar(fyd_ps, fyd_msg);
                return NULL;
            }
            snprintf(fyd_s->fyd_canal.protocol, sizeof(fyd_s->fyd_canal.protocol), "%.15s", fyd_proto);
        } else if (strcmp(fyd_campo, "mode") == 0 || strcmp(fyd_campo, "modo") == 0) {
            fyd_pular(fyd_ps);
            char *fyd_fim = NULL;
            long fyd_m = strtol(fyd_ps->fyd_p, &fyd_fim, 0);
            if (fyd_fim == fyd_ps->fyd_p || fyd_m < 1 || fyd_m > 4) {
                fyd_falhar(fyd_ps, "Mode invalido em wire; use 0x01, 0x02, 0x03 ou 0x04");
                return NULL;
            }
            fyd_ps->fyd_p = fyd_fim;
            fyd_s->fyd_canal.mode = (uint8_t)fyd_m;
        } else if (strcmp(fyd_campo, "weights") == 0 || strcmp(fyd_campo, "pesos") == 0) {
            int fyd_n = fyd_ler_lista_numeros(fyd_ps, fyd_s->fyd_canal.weights, NRL_VEC_DIM);
            if (fyd_n == -2) {
                fyd_falhar(fyd_ps, "Weights de wire passa de 8 numeros");
                return NULL;
            }
            if (fyd_n <= 0) {
                fyd_falhar(fyd_ps, "Lista de weights invalida em wire");
                return NULL;
            }
            fyd_s->fyd_canal.weight_count = fyd_n;
            for (int fyd_i = fyd_n; fyd_i < NRL_VEC_DIM; fyd_i++)
                fyd_s->fyd_canal.weights[fyd_i] = 1.0;
        } else {
            char fyd_msg[224];
            snprintf(fyd_msg, sizeof(fyd_msg),
                     "Campo '%s' desconhecido em wire; campos aceitos: protocol, mode, weights", fyd_campo);
            fyd_falhar(fyd_ps, fyd_msg);
            return NULL;
        }
        fyd_esperar(fyd_ps, ',');
        fyd_esperar(fyd_ps, ';');
    }
}

static FydStmt *fyd_parse_bloco(FydParser *fyd_ps) {
    if (!fyd_esperar(fyd_ps, '{')) {
        fyd_falhar(fyd_ps, "Esperado '{' para abrir o bloco do se");
        return NULL;
    }
    FydStmt *fyd_primeiro = NULL, *fyd_ultimo = NULL;
    for (;;) {
        fyd_pular(fyd_ps);
        while (*fyd_ps->fyd_p == ';') { fyd_ps->fyd_p++; fyd_pular(fyd_ps); }
        if (*fyd_ps->fyd_p == '}') { fyd_ps->fyd_p++; break; }
        if (*fyd_ps->fyd_p == '\0') {
            fyd_falhar(fyd_ps, "Bloco nao fechado com '}'");
            return NULL;
        }
        FydStmt *fyd_s = fyd_parse_stmt(fyd_ps);
        if (!fyd_s) return NULL;
        if (!fyd_primeiro) fyd_primeiro = fyd_s;
        else fyd_ultimo->fyd_proximo = fyd_s;
        fyd_ultimo = fyd_s;
    }
    return fyd_primeiro;
}

static FydStmt *fyd_parse_stmt(FydParser *fyd_ps) {
    fyd_pular(fyd_ps);
    while (*fyd_ps->fyd_p == ';') { fyd_ps->fyd_p++; fyd_pular(fyd_ps); }
    char fyd_id[NRL_MAX_NAME];
    if (!fyd_olhar_ident(fyd_ps, fyd_id, sizeof(fyd_id))) {
        fyd_falhar(fyd_ps, "Comando invalido");
        return NULL;
    }

    if (strcmp(fyd_id, "importar") == 0 || strcmp(fyd_id, "import") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_IMPORTAR);
        if (!fyd_ler_texto(fyd_ps, fyd_s->fyd_texto, sizeof(fyd_s->fyd_texto))) {
            fyd_falhar(fyd_ps, "Uso esperado: importar \"modulo.nrl\"");
            return NULL;
        }
        return fyd_s;
    }
    if (strcmp(fyd_id, "wire") == 0 || strcmp(fyd_id, "canal") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        return fyd_parse_canal(fyd_ps);
    }
    if (strcmp(fyd_id, "funcao") == 0 || strcmp(fyd_id, "função") == 0 ||
        strcmp(fyd_id, "func") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_FUNCAO);
        if (!fyd_ler_ident(fyd_ps, fyd_s->fyd_nome, sizeof(fyd_s->fyd_nome)) ||
            !fyd_esperar(fyd_ps, '(')) {
            fyd_falhar(fyd_ps, "Uso esperado: funcao nome(parametro) { ... }");
            return NULL;
        }
        fyd_pular(fyd_ps);
        if (*fyd_ps->fyd_p != ')') {
            for (;;) {
                if (fyd_s->fyd_qtd_parametros >= NRL_MAX_ARGS ||
                    !fyd_ler_ident(fyd_ps, fyd_s->fyd_parametros[fyd_s->fyd_qtd_parametros],
                                   NRL_MAX_NAME)) {
                    fyd_falhar(fyd_ps, "Parametro invalido em funcao");
                    return NULL;
                }
                fyd_s->fyd_qtd_parametros++;
                if (!fyd_esperar(fyd_ps, ',')) break;
            }
        }
        if (!fyd_esperar(fyd_ps, ')')) {
            fyd_falhar(fyd_ps, "Esperado ')' nos parametros da funcao");
            return NULL;
        }
        fyd_s->fyd_bloco = fyd_parse_bloco(fyd_ps);
        return fyd_ps->fyd_falhou ? NULL : fyd_s;
    }
    if (strcmp(fyd_id, "se") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_SE);
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        if (!fyd_s->fyd_expr) return NULL;
        fyd_s->fyd_bloco = fyd_parse_bloco(fyd_ps);
        if (fyd_ps->fyd_falhou) return NULL;
        char fyd_prox[NRL_MAX_NAME];
        if (fyd_olhar_ident(fyd_ps, fyd_prox, sizeof(fyd_prox)) &&
            (strcmp(fyd_prox, "senao") == 0 || strcmp(fyd_prox, "senão") == 0)) {
            fyd_ler_ident(fyd_ps, fyd_prox, sizeof(fyd_prox));
            char fyd_depois[NRL_MAX_NAME];
            if (fyd_olhar_ident(fyd_ps, fyd_depois, sizeof(fyd_depois)) &&
                strcmp(fyd_depois, "se") == 0) {
                fyd_s->fyd_senao = fyd_parse_stmt(fyd_ps);
            } else {
                fyd_s->fyd_senao = fyd_parse_bloco(fyd_ps);
            }
            if (fyd_ps->fyd_falhou) return NULL;
        }
        return fyd_s;
    }
    if (strcmp(fyd_id, "repita") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_REPITA);
        const char *fyd_salvo = fyd_ps->fyd_p;
        char fyd_var[NRL_MAX_NAME], fyd_de[NRL_MAX_NAME];
        bool fyd_com_var = false;
        if (fyd_ler_ident(fyd_ps, fyd_var, sizeof(fyd_var)) &&
            fyd_ler_ident(fyd_ps, fyd_de, sizeof(fyd_de)) && strcmp(fyd_de, "de") == 0) {
            fyd_com_var = true;
            snprintf(fyd_s->fyd_nome, sizeof(fyd_s->fyd_nome), "%s", fyd_var);
        } else {
            fyd_ps->fyd_p = fyd_salvo;
        }
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        if (!fyd_s->fyd_expr) return NULL;
        if (fyd_com_var) {
            if (!fyd_consumir_palavra(fyd_ps, "ate") && !fyd_consumir_palavra(fyd_ps, "até")) {
                fyd_falhar(fyd_ps, "Uso esperado: repita i de 1 ate 3 { ... }");
                return NULL;
            }
            fyd_s->fyd_expr2 = fyd_parse_expr(fyd_ps);
            if (!fyd_s->fyd_expr2) return NULL;
        } else {
            fyd_consumir_palavra(fyd_ps, "vezes");
        }
        fyd_s->fyd_bloco = fyd_parse_bloco(fyd_ps);
        return fyd_ps->fyd_falhou ? NULL : fyd_s;
    }
    if (strcmp(fyd_id, "enquanto") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_ENQUANTO);
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        if (!fyd_s->fyd_expr) return NULL;
        fyd_s->fyd_bloco = fyd_parse_bloco(fyd_ps);
        return fyd_ps->fyd_falhou ? NULL : fyd_s;
    }
    if (strcmp(fyd_id, "retornar") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_RETORNAR);
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        return fyd_s->fyd_expr ? fyd_s : NULL;
    }
    if (strcmp(fyd_id, "return") == 0) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_RETORNO_FINAL);
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        return fyd_s->fyd_expr ? fyd_s : NULL;
    }
    if (strcmp(fyd_id, "mostrar") == 0) {
        const char *fyd_salvo = fyd_ps->fyd_p;
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        fyd_pular(fyd_ps);
        if (*fyd_ps->fyd_p != '(') {
            FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_EXPRESSAO);
            FydExpr *fyd_chamada = fyd_nova_expr(fyd_ps, FYD_EXPR_CHAMADA);
            snprintf(fyd_chamada->fyd_nome, sizeof(fyd_chamada->fyd_nome), "mostrar");
            fyd_chamada->fyd_args[0] = fyd_parse_expr(fyd_ps);
            fyd_chamada->fyd_qtd_args = 1;
            fyd_s->fyd_expr = fyd_chamada;
            return fyd_chamada->fyd_args[0] ? fyd_s : NULL;
        }
        fyd_ps->fyd_p = fyd_salvo;
    }
    if (fyd_eh_tipo(fyd_id)) {
        fyd_ler_ident(fyd_ps, fyd_id, sizeof(fyd_id));
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_DECLARAR);
        snprintf(fyd_s->fyd_tipo_declarado, sizeof(fyd_s->fyd_tipo_declarado), "%.23s",
                 strcmp(fyd_id, "vec") == 0 ? "vetor" : fyd_id);
        if (!fyd_ler_ident(fyd_ps, fyd_s->fyd_nome, sizeof(fyd_s->fyd_nome)) ||
            !fyd_esperar(fyd_ps, '=')) {
            char fyd_msg[160];
            snprintf(fyd_msg, sizeof(fyd_msg), "Sintaxe esperada: %s <nome> = <expressao>", fyd_id);
            fyd_falhar(fyd_ps, fyd_msg);
            return NULL;
        }
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        return fyd_s->fyd_expr ? fyd_s : NULL;
    }

    /* Atribuicao ou chamada de funcao/comando. */
    const char *fyd_salvo = fyd_ps->fyd_p;
    char fyd_nome[NRL_MAX_NAME];
    fyd_ler_ident(fyd_ps, fyd_nome, sizeof(fyd_nome));
    fyd_pular(fyd_ps);
    if ((fyd_ps->fyd_p[0] == '+' || fyd_ps->fyd_p[0] == '-') && fyd_ps->fyd_p[1] == '=') {
        char fyd_op = fyd_ps->fyd_p[0];
        fyd_ps->fyd_p += 2;
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_ATRIBUIR);
        snprintf(fyd_s->fyd_nome, sizeof(fyd_s->fyd_nome), "%s", fyd_nome);
        FydExpr *fyd_var = fyd_nova_expr(fyd_ps, FYD_EXPR_VARIAVEL);
        snprintf(fyd_var->fyd_nome, sizeof(fyd_var->fyd_nome), "%s", fyd_nome);
        FydExpr *fyd_bin = fyd_nova_expr(fyd_ps, FYD_EXPR_BINARIA);
        snprintf(fyd_bin->fyd_operador, sizeof(fyd_bin->fyd_operador), "%c", fyd_op);
        fyd_bin->fyd_esq = fyd_var;
        fyd_bin->fyd_dir = fyd_parse_expr(fyd_ps);
        fyd_s->fyd_expr = fyd_bin;
        return fyd_bin->fyd_dir ? fyd_s : NULL;
    }
    if (*fyd_ps->fyd_p == '=' && fyd_ps->fyd_p[1] != '=') {
        fyd_ps->fyd_p++;
        FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_ATRIBUIR);
        snprintf(fyd_s->fyd_nome, sizeof(fyd_s->fyd_nome), "%s", fyd_nome);
        fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
        return fyd_s->fyd_expr ? fyd_s : NULL;
    }
    fyd_ps->fyd_p = fyd_salvo;
    FydStmt *fyd_s = fyd_novo_stmt(fyd_ps, FYD_STMT_EXPRESSAO);
    fyd_s->fyd_expr = fyd_parse_expr(fyd_ps);
    if (!fyd_s->fyd_expr) return NULL;
    if (fyd_s->fyd_expr->fyd_tipo != FYD_EXPR_CHAMADA &&
        fyd_s->fyd_expr->fyd_tipo != FYD_EXPR_ENVIO) {
        fyd_falhar(fyd_ps, "Comando desconhecido; use mostrar, se, repita, enquanto, funcao ou uma chamada");
        return NULL;
    }
    return fyd_s;
}

void nrl_runtime_init(NrlRuntime *rt) {
    if (!rt) return;
    memset(rt, 0, sizeof(NrlRuntime));
}

bool nrl_parse_file_source(NrlRuntime *rt, const char *src, char *err, size_t err_max) {
    if (!rt || !src) return false;
    bool fyd_trace = rt->trace_mode, fyd_mock = rt->mock_mode;
    char fyd_arquivo[1024], fyd_pasta[1024], fyd_html[1024];
    snprintf(fyd_arquivo, sizeof(fyd_arquivo), "%s", rt->fyd_arquivo);
    snprintf(fyd_pasta, sizeof(fyd_pasta), "%s", rt->fyd_pasta_projeto);
    snprintf(fyd_html, sizeof(fyd_html), "%s", rt->fyd_trace_html);
    nrl_runtime_init(rt);
    rt->trace_mode = fyd_trace;
    rt->mock_mode = fyd_mock;
    snprintf(rt->fyd_arquivo, sizeof(rt->fyd_arquivo), "%s", fyd_arquivo);
    snprintf(rt->fyd_pasta_projeto, sizeof(rt->fyd_pasta_projeto), "%s", fyd_pasta);
    snprintf(rt->fyd_trace_html, sizeof(rt->fyd_trace_html), "%s", fyd_html);
    if (err && err_max) err[0] = '\0';

    FydParser fyd_ps = {src, src, err, err_max, false};
    FydStmt *fyd_primeiro = NULL, *fyd_ultimo = NULL;
    for (;;) {
        fyd_pular(&fyd_ps);
        while (*fyd_ps.fyd_p == ';') { fyd_ps.fyd_p++; fyd_pular(&fyd_ps); }
        if (*fyd_ps.fyd_p == '\0') break;
        FydStmt *fyd_s = fyd_parse_stmt(&fyd_ps);
        if (!fyd_s) return false;
        if (!fyd_primeiro) fyd_primeiro = fyd_s;
        else fyd_ultimo->fyd_proximo = fyd_s;
        fyd_ultimo = fyd_s;
    }
    rt->fyd_programa = fyd_primeiro;
    return true;
}
