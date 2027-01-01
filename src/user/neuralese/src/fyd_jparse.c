/* ============================================================================
 * FYDELIS JSON — Parser Mínimo · Sem Libc · Freestanding
 * Arquivo: fyd_jparse.c
 * Versão: 2.1
 * ============================================================================ */

#include "fyd_jparse.h"

static bool fjparse_eh_espaco(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static bool fjparse_eh_digito(char c) {
    return c >= '0' && c <= '9';
}

static void fjparse_copiar_string(char *dest, const char *origem, size_t max) {
    size_t i = 0;
    if (dest == NULL || max == 0) return;
    if (origem == NULL) {
        dest[0] = '\0';
        return;
    }
    while (i + 1 < max && origem[i] != '\0') {
        dest[i] = origem[i];
        i++;
    }
    dest[i] = '\0';
}

static void fjparse_mensagem_erro(FjParse *js, const char *texto) {
    if (js == NULL) return;
    fjparse_copiar_string(js->mensagem_erro, texto, sizeof(js->mensagem_erro));
}

static void fjparse_avancar_espacos(FjParse *js) {
    while (js->posicao < js->comprimento &&
           fjparse_eh_espaco(js->fonte[js->posicao])) {
        if (js->fonte[js->posicao] == '\n') {
            js->linha++;
            js->coluna = 1;
        } else {
            js->coluna++;
        }
        js->posicao++;
    }
}

static char fjparse_proximo_caractere(FjParse *js) {
    if (js->posicao >= js->comprimento) return '\0';
    char c = js->fonte[js->posicao];
    js->posicao++;
    if (c == '\n') {
        js->linha++;
        js->coluna = 1;
    } else {
        js->coluna++;
    }
    return c;
}

static char fjparse_ver_caractere(const FjParse *js) {
    if (js->posicao >= js->comprimento) return '\0';
    return js->fonte[js->posicao];
}

static uint32_t fjparse_hex4(FjParse *js) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        if (js->posicao >= js->comprimento) return 0xFFFFFFFFu;
        char c = fjparse_proximo_caractere(js);
        uint32_t d;
        if (c >= '0' && c <= '9')      d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else return 0xFFFFFFFFu;
        v = (v << 4) | d;
    }
    return v;
}

static size_t fjparse_utf8_emitir(uint32_t cp, char *saida, size_t max, size_t i) {
    if (saida == NULL || max == 0) return i;
    if (cp < 0x80) {
        if (i + 1 >= max) return i;
        saida[i++] = (char)cp;
    } else if (cp < 0x800) {
        if (i + 2 >= max) return i;
        saida[i++] = (char)(0xC0 | (cp >> 6));
        saida[i++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp <= 0xFFFF) {
        if (i + 3 >= max) return i;
        saida[i++] = (char)(0xE0 | (cp >> 12));
        saida[i++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        saida[i++] = (char)(0x80 | (cp & 0x3F));
    } else {
        if (i + 4 >= max) return i;
        saida[i++] = (char)(0xF0 | (cp >> 18));
        saida[i++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        saida[i++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        saida[i++] = (char)(0x80 | (cp & 0x3F));
    }
    return i;
}

static bool fjparse_ler_escape_u(FjParse *js, char *saida, size_t max, size_t *pos) {
    uint32_t cp = fjparse_hex4(js);
    if (cp == 0xFFFFFFFFu) {
        fjparse_mensagem_erro(js, "Escape \\u inválido");
        return false;
    }

    if (cp >= 0xD800 && cp <= 0xDBFF) {
        if (fjparse_ver_caractere(js) == '\\' &&
            js->posicao + 1 < js->comprimento &&
            js->fonte[js->posicao + 1] == 'u') {
            fjparse_proximo_caractere(js);
            fjparse_proximo_caractere(js);
            uint32_t baixo = fjparse_hex4(js);
            if (baixo >= 0xDC00 && baixo <= 0xDFFF) {
                cp = 0x10000u + (((cp - 0xD800u) << 10) | (baixo - 0xDC00u));
            } else {
                fjparse_mensagem_erro(js, "Surrogate par inválido");
                return false;
            }
        } else {
            fjparse_mensagem_erro(js, "Surrogate alto sem par");
            return false;
        }
    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
        fjparse_mensagem_erro(js, "Surrogate baixo órfão");
        return false;
    }

    size_t antes = *pos;
    *pos = fjparse_utf8_emitir(cp, saida, max, *pos);
    if (*pos == antes && max > 1) {
        fjparse_mensagem_erro(js, "String excede tamanho máximo");
        return false;
    }
    return true;
}

static bool fjparse_ler_string(FjParse *js, char *saida, size_t max_saida) {
    if (max_saida == 0) {
        fjparse_mensagem_erro(js, "Buffer de saída inválido");
        return false;
    }

    fjparse_avancar_espacos(js);

    if (fjparse_ver_caractere(js) != '"') {
        fjparse_mensagem_erro(js, "Esperada aspa inicial");
        return false;
    }
    fjparse_proximo_caractere(js);

    size_t i = 0;
    while (js->posicao < js->comprimento) {
        char c = fjparse_proximo_caractere(js);
        if (c == '"') {
            saida[i] = '\0';
            return true;
        }
        if (c == '\\') {
            if (js->posicao >= js->comprimento) break;
            char esc = fjparse_proximo_caractere(js);
            switch (esc) {
                case '"':  c = '"';  break;
                case '\\': c = '\\'; break;
                case '/':  c = '/';  break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                case 'u':
                    if (!fjparse_ler_escape_u(js, saida, max_saida, &i)) {
                        saida[i] = '\0';
                        return false;
                    }
                    continue;
                default:
                    saida[i] = '\0';
                    fjparse_mensagem_erro(js, "Escape desconhecido");
                    return false;
            }
        }
        if ((unsigned char)c < 0x20) {
            saida[i] = '\0';
            fjparse_mensagem_erro(js, "Byte de controle sem escape na string");
            return false;
        }
        if (i + 1 < max_saida) {
            saida[i++] = c;
        } else {
            saida[max_saida - 1] = '\0';
            fjparse_mensagem_erro(js, "String excede tamanho máximo");
            return false;
        }
    }

    saida[max_saida - 1] = '\0';
    fjparse_mensagem_erro(js, "String não fechada");
    return false;
}

static bool fjparse_pular_estrutura(FjParse *js, char abre, char fecha) {
    int profundidade = 1;
    fjparse_proximo_caractere(js);

    while (js->posicao < js->comprimento) {
        char c = fjparse_proximo_caractere(js);

        if (c == '"') {
            bool escapado = false;
            bool fechou = false;
            while (js->posicao < js->comprimento) {
                char s = fjparse_proximo_caractere(js);
                if (escapado)          { escapado = false; continue; }
                if (s == '\\')         { escapado = true;  continue; }
                if (s == '"')          { fechou = true; break; }
            }
            if (!fechou) {
                fjparse_mensagem_erro(js, "String não fechada em estrutura");
                return false;
            }
            continue;
        }

        if (c == abre)  profundidade++;
        if (c == fecha) profundidade--;

        if (profundidade == 0) {
            return true;
        }
    }
    fjparse_mensagem_erro(js, "Estrutura não fechada");
    return false;
}

static int64_t fjparse_aplicar_sinal_i64(uint64_t mag, bool negativo) {
    if (!negativo) {
        return (mag > (uint64_t)INT64_MAX) ? INT64_MAX : (int64_t)mag;
    }
    if (mag >= (uint64_t)INT64_MAX + 1u) {
        return INT64_MIN;
    }
    return -(int64_t)mag;
}

static bool fjparse_ler_numero(FjParse *js, char *saida, size_t max_saida,
                               int64_t *valor_num) {
    if (max_saida == 0 || valor_num == NULL) {
        fjparse_mensagem_erro(js, "Parâmetro inválido ao ler número");
        return false;
    }

    fjparse_avancar_espacos(js);
    size_t i = 0;
    bool negativo = false;
    bool integral = true;
    uint64_t magnitude = 0;
    int expoente = 0;
    int exp_sinal = 1;
    bool overflow = false;

    char c = fjparse_ver_caractere(js);
    if (c == '-') {
        negativo = true;
        char ch = fjparse_proximo_caractere(js);
        if (i + 1 < max_saida) saida[i++] = ch;
        c = fjparse_ver_caractere(js);
    } else if (c == '+') {
        char ch = fjparse_proximo_caractere(js);
        if (i + 1 < max_saida) saida[i++] = ch;
        c = fjparse_ver_caractere(js);
    }

    if (!fjparse_eh_digito(c)) {
        saida[0] = '\0';
        fjparse_mensagem_erro(js, "Número mal formado");
        return false;
    }

    while (js->posicao < js->comprimento && fjparse_eh_digito(fjparse_ver_caractere(js))) {
        c = fjparse_proximo_caractere(js);
        if (i + 1 < max_saida) saida[i++] = c;
        if (!overflow) {
            if (magnitude > UINT64_MAX / 10u) {
                overflow = true;
            } else {
                uint64_t prox = magnitude * 10u + (uint64_t)(c - '0');
                if (prox < magnitude) overflow = true;
                else magnitude = prox;
            }
        }
    }

    if (fjparse_ver_caractere(js) == '.') {
        integral = false;
        char ch = fjparse_proximo_caractere(js);
        if (i + 1 < max_saida) saida[i++] = ch;

        if (!fjparse_eh_digito(fjparse_ver_caractere(js))) {
            saida[i] = '\0';
            fjparse_mensagem_erro(js, "Fração sem dígitos");
            return false;
        }

        int casa = 0;
        while (js->posicao < js->comprimento &&
               fjparse_eh_digito(fjparse_ver_caractere(js))) {
            c = fjparse_proximo_caractere(js);
            if (i + 1 < max_saida) saida[i++] = c;
            if (casa < 19 && !overflow) {
                casa++;
                if (magnitude > UINT64_MAX / 10u) {
                    overflow = true;
                } else {
                    magnitude = magnitude * 10u + (uint64_t)(c - '0');
                    expoente--;
                }
            }
        }
    }

    c = fjparse_ver_caractere(js);
    if (c == 'e' || c == 'E') {
        char ch = fjparse_proximo_caractere(js);
        if (i + 1 < max_saida) saida[i++] = ch;

        c = fjparse_ver_caractere(js);
        if (c == '-') {
            exp_sinal = -1;
            char sgn = fjparse_proximo_caractere(js);
            if (i + 1 < max_saida) saida[i++] = sgn;
        } else if (c == '+') {
            char sgn = fjparse_proximo_caractere(js);
            if (i + 1 < max_saida) saida[i++] = sgn;
        }

        if (!fjparse_eh_digito(fjparse_ver_caractere(js))) {
            saida[i] = '\0';
            fjparse_mensagem_erro(js, "Expoente sem dígitos");
            return false;
        }

        int exp_mag = 0;
        while (js->posicao < js->comprimento &&
               fjparse_eh_digito(fjparse_ver_caractere(js))) {
            c = fjparse_proximo_caractere(js);
            if (i + 1 < max_saida) saida[i++] = c;
            if (exp_mag < 10000) {
                exp_mag = exp_mag * 10 + (int)(c - '0');
            }
        }
        expoente += exp_mag * exp_sinal;
    }

    saida[i] = '\0';

    if (overflow) {
        *valor_num = negativo ? INT64_MIN : INT64_MAX;
        return true;
    }

    if (!integral) {
        if (expoente == 0) {
            *valor_num = fjparse_aplicar_sinal_i64(magnitude, negativo);
        } else if (expoente > 0) {
            uint64_t v = magnitude;
            bool estouro = false;
            for (int k = 0; k < expoente; k++) {
                if (v > UINT64_MAX / 10u) {
                    estouro = true;
                    break;
                }
                v *= 10u;
            }
            *valor_num = estouro ? (negativo ? INT64_MIN : INT64_MAX)
                                 : fjparse_aplicar_sinal_i64(v, negativo);
        } else {
            *valor_num = 0;
        }
        return true;
    }

    *valor_num = fjparse_aplicar_sinal_i64(magnitude, negativo);
    return true;
}

static bool fjparse_ler_identificador(FjParse *js, char *saida, size_t max_saida) {
    fjparse_avancar_espacos(js);
    size_t i = 0;

    while (js->posicao < js->comprimento) {
        char ch = fjparse_ver_caractere(js);
        if (fjparse_eh_espaco(ch) || ch == ',' || ch == '}' || ch == ']' || ch == ':') {
            break;
        }
        ch = fjparse_proximo_caractere(js);
        if (i + 1 < max_saida) {
            saida[i++] = ch;
        }
    }
    saida[i] = '\0';
    return i > 0;
}

static bool fjparse_ler_valor(FjParse *js, FjParse_Entrada *ent) {
    fjparse_avancar_espacos(js);
    char prox = fjparse_ver_caractere(js);

    if (prox == '"') {
        ent->tipo = FJPARSE_TIPO_STRING;
        return fjparse_ler_string(js, ent->valor, sizeof(ent->valor));
    }
    if (prox == '-' || prox == '+' || fjparse_eh_digito(prox)) {
        ent->tipo = FJPARSE_TIPO_NUMERO;
        return fjparse_ler_numero(js, ent->valor, sizeof(ent->valor), &ent->numero);
    }
    if (prox == 't') {
        char buf[8];
        if (!fjparse_ler_identificador(js, buf, sizeof(buf)) ||
            !(buf[0] == 't' && buf[1] == 'r' && buf[2] == 'u' &&
              buf[3] == 'e' && buf[4] == '\0')) {
            fjparse_mensagem_erro(js, "Literal inválido (esperado 'true')");
            return false;
        }
        ent->tipo = FJPARSE_TIPO_TRUE;
        ent->valor[0] = 't';
        ent->valor[1] = '\0';
        return true;
    }
    if (prox == 'f') {
        char buf[8];
        if (!fjparse_ler_identificador(js, buf, sizeof(buf)) ||
            !(buf[0] == 'f' && buf[1] == 'a' && buf[2] == 'l' &&
              buf[3] == 's' && buf[4] == 'e' && buf[5] == '\0')) {
            fjparse_mensagem_erro(js, "Literal inválido (esperado 'false')");
            return false;
        }
        ent->tipo = FJPARSE_TIPO_FALSE;
        ent->valor[0] = 'f';
        ent->valor[1] = '\0';
        return true;
    }
    if (prox == 'n') {
        char buf[8];
        if (!fjparse_ler_identificador(js, buf, sizeof(buf)) ||
            !(buf[0] == 'n' && buf[1] == 'u' && buf[2] == 'l' &&
              buf[3] == 'l' && buf[4] == '\0')) {
            fjparse_mensagem_erro(js, "Literal inválido (esperado 'null')");
            return false;
        }
        ent->tipo = FJPARSE_TIPO_NULO;
        ent->valor[0] = '\0';
        return true;
    }
    if (prox == '{') {
        ent->tipo = FJPARSE_TIPO_OBJETO;
        return fjparse_pular_estrutura(js, '{', '}');
    }
    if (prox == '[') {
        ent->tipo = FJPARSE_TIPO_ARRAY;
        return fjparse_pular_estrutura(js, '[', ']');
    }

    fjparse_mensagem_erro(js, "Caractere inesperado no valor");
    return false;
}

static bool fjparse_ler_objeto_raiz(FjParse *js) {
    fjparse_avancar_espacos(js);

    if (fjparse_ver_caractere(js) != '{') {
        fjparse_mensagem_erro(js, "Esperado '{' no início do JSON");
        return false;
    }
    fjparse_proximo_caractere(js);

    js->qtd_entradas = 0;

    while (true) {
        fjparse_avancar_espacos(js);
        char c = fjparse_ver_caractere(js);

        if (c == '}') {
            fjparse_proximo_caractere(js);
            return true;
        }

        if (js->qtd_entradas >= FJPARSE_MAX_ENTRADAS) {
            fjparse_mensagem_erro(js, "Número máximo de entradas excedido");
            return false;
        }

        FjParse_Entrada *ent = &js->entradas[js->qtd_entradas];
        if (!fjparse_ler_string(js, ent->chave, sizeof(ent->chave))) {
            return false;
        }

        fjparse_avancar_espacos(js);
        if (fjparse_proximo_caractere(js) != ':') {
            fjparse_mensagem_erro(js, "Esperado ':' após chave");
            return false;
        }

        if (!fjparse_ler_valor(js, ent)) {
            return false;
        }

        js->qtd_entradas++;

        fjparse_avancar_espacos(js);
        c = fjparse_ver_caractere(js);
        if (c == ',') {
            fjparse_proximo_caractere(js);
        } else if (c == '}') {
            fjparse_proximo_caractere(js);
            return true;
        } else {
            fjparse_mensagem_erro(js, "Esperado ',' ou '}'");
            return false;
        }
    }
}

static const FjParse_Entrada* fjparse_buscar_entrada(const FjParse *js,
                                                     const char *chave) {
    if (js == NULL || chave == NULL) return NULL;
    for (size_t i = 0; i < js->qtd_entradas; i++) {
        const FjParse_Entrada *e = &js->entradas[i];
        size_t j = 0;
        while (e->chave[j] != '\0' && chave[j] != '\0' &&
               e->chave[j] == chave[j]) {
            j++;
        }
        if (e->chave[j] == '\0' && chave[j] == '\0') return e;
    }
    return NULL;
}

void fjparse_inicializar(FjParse *js, const char *dados, size_t tam) {
    if (js == NULL) return;
    js->fonte = dados;
    js->comprimento = tam;
    js->posicao = 0;
    js->linha = 1;
    js->coluna = 1;
    js->qtd_entradas = 0;
    js->valido = false;
    js->mensagem_erro[0] = '\0';

    if (dados == NULL) {
        js->comprimento = 0;
        fjparse_mensagem_erro(js, "Fonte nula");
    }
}

bool fjparse_executar(FjParse *js) {
    if (js == NULL || js->fonte == NULL) return false;
    js->valido = fjparse_ler_objeto_raiz(js);

    if (js->valido) {
        fjparse_avancar_espacos(js);
        if (js->posicao < js->comprimento) {
            js->valido = false;
            fjparse_mensagem_erro(js, "Conteúdo após o fim do JSON");
        }
    }
    return js->valido;
}

const char* fjparse_buscar_string(FjParse *js, const char *chave) {
    const FjParse_Entrada *e = fjparse_buscar_entrada(js, chave);
    if (e != NULL && e->tipo == FJPARSE_TIPO_STRING) {
        return e->valor;
    }
    return NULL;
}

int64_t fjparse_buscar_numero(FjParse *js, const char *chave, int64_t padrao) {
    const FjParse_Entrada *e = fjparse_buscar_entrada(js, chave);
    if (e != NULL && e->tipo == FJPARSE_TIPO_NUMERO) {
        return e->numero;
    }
    return padrao;
}

bool fjparse_buscar_bool(FjParse *js, const char *chave, bool padrao) {
    const FjParse_Entrada *e = fjparse_buscar_entrada(js, chave);
    if (e != NULL) {
        if (e->tipo == FJPARSE_TIPO_TRUE)  return true;
        if (e->tipo == FJPARSE_TIPO_FALSE) return false;
    }
    return padrao;
}

const FjParse_Entrada* fjparse_buscar_aninhado(FjParse *js, const char *caminho) {
    if (js == NULL || caminho == NULL) return NULL;

    const char *p = caminho;
    while (*p != '\0' && *p != '.') p++;

    char primeira[FJPARSE_MAX_CHAVE];
    size_t n = (size_t)(p - caminho);
    if (n == 0 || n >= sizeof(primeira)) return NULL;
    for (size_t i = 0; i < n; i++) primeira[i] = caminho[i];
    primeira[n] = '\0';

    return fjparse_buscar_entrada(js, primeira);
}

const char* fjparse_localizar_subobjeto(FjParse *js, const char *chave,
                                        size_t *tam_saida) {
    if (js == NULL || chave == NULL || js->fonte == NULL) return NULL;

    const char *f = js->fonte;
    size_t comp = js->comprimento;

    for (size_t i = 0; i + 1 < comp; i++) {
        if (f[i] != '"') continue;

        size_t j = 0;
        while (chave[j] != '\0' && i + 1 + j < comp && f[i + 1 + j] == chave[j]) j++;
        if (chave[j] != '\0') continue;
        if (i + 1 + j >= comp || f[i + 1 + j] != '"') continue;

        size_t k = i + 2 + j;
        while (k < comp && (f[k] == ' ' || f[k] == '\t' || f[k] == '\n' || f[k] == '\r')) k++;
        if (k >= comp || f[k] != ':') continue;
        k++;
        while (k < comp && (f[k] == ' ' || f[k] == '\t' || f[k] == '\n' || f[k] == '\r')) k++;
        if (k >= comp || f[k] != '{') continue;

        int profundidade = 0;
        bool em_string = false;
        bool escapado = false;
        size_t inicio = k;
        for (; k < comp; k++) {
            char c = f[k];
            if (escapado)      { escapado = false; continue; }
            if (em_string) {
                if (c == '\\') { escapado = true; continue; }
                if (c == '"')  { em_string = false; continue; }
                continue;
            }
            if (c == '"')      { em_string = true; continue; }
            if (c == '{')      { profundidade++; continue; }
            if (c == '}') {
                profundidade--;
                if (profundidade == 0) {
                    if (tam_saida != NULL) *tam_saida = k - inicio + 1;
                    return &f[inicio];
                }
            }
        }
        return NULL;
    }
    return NULL;
}

size_t fjparse_contar(FjParse *js) {
    if (js == NULL) return 0;
    return js->qtd_entradas;
}

const FjParse_Entrada* fjparse_obter_entrada(FjParse *js, size_t indice) {
    if (js == NULL || indice >= js->qtd_entradas) return NULL;
    return &js->entradas[indice];
}

const char* fjparse_erro(FjParse *js) {
    if (js == NULL) return "Parser nulo";
    if (js->valido) return "Sem erros";
    if (js->mensagem_erro[0] == '\0') return "Erro desconhecido";
    return js->mensagem_erro;
}

void fjparse_posicao_erro(FjParse *js, int *linha, int *coluna) {
    if (js == NULL) return;
    if (linha  != NULL) *linha  = js->linha;
    if (coluna != NULL) *coluna = js->coluna;
}
