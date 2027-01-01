/* JSON padrao do FydelisTechOS (fyd_) — parser/validador leve.
   Descida recursiva com profundidade maxima, numeros estritos,
   escapes e \u com par substituto, UTF-8 conferido. Nao aloca,
   nao executa nada: JSON e dado. Autor: Adiel Santos Fontes. */
#include "core/fyd_json.h"
#include <stdint.h>

#define FYD_JSON_PROF_MAX 32

typedef struct {
    const char *s;
    size_t tam, pos;
    FydJsonErro *erro;
} FydJson;

static int fyd_falha(FydJson *j, const char *msg) {
    if (j->erro) {
        int linha = 1, coluna = 1;
        for (size_t i = 0; i < j->pos && i < j->tam; i++) {
            if (j->s[i] == '\n') { linha++; coluna = 1; }
            else coluna++;
        }
        j->erro->pos = (int)j->pos;
        j->erro->linha = linha;
        j->erro->coluna = coluna;
        size_t i = 0;
        while (msg[i] && i < sizeof(j->erro->msg) - 1) {
            j->erro->msg[i] = msg[i]; i++;
        }
        j->erro->msg[i] = 0;
    }
    return -1;
}
static void fyd_espacos(FydJson *j) {
    while (j->pos < j->tam) {
        char c = j->s[j->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') j->pos++;
        else break;
    }
}
static int fyd_hex4(FydJson *j, uint32_t *out) {
    if (j->pos + 4 > j->tam) return fyd_falha(j, "escape \\u incompleto");
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        char c = j->s[j->pos++];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
        else return fyd_falha(j, "escape \\u com digito invalido");
    }
    *out = v;
    return 0;
}
/* Texto JSON. Se saida != NULL, copia decodificado (UTF-8) com limite. */
static int fyd_texto(FydJson *j, char *saida, size_t tam_saida) {
    if (j->pos >= j->tam || j->s[j->pos] != '"')
        return fyd_falha(j, "esperado texto entre aspas");
    j->pos++;
    size_t n = 0;
    while (1) {
        if (j->pos >= j->tam) return fyd_falha(j, "texto sem fechar aspas");
        uint8_t c = (uint8_t)j->s[j->pos++];
        if (c == '"') break;
        uint32_t cp;
        if (c == '\\') {
            if (j->pos >= j->tam) return fyd_falha(j, "escape incompleto");
            char e = j->s[j->pos++];
            switch (e) {
                case '"': cp = '"'; break;
                case '\\': cp = '\\'; break;
                case '/': cp = '/'; break;
                case 'b': cp = '\b'; break;
                case 'f': cp = '\f'; break;
                case 'n': cp = '\n'; break;
                case 'r': cp = '\r'; break;
                case 't': cp = '\t'; break;
                case 'u': {
                    uint32_t u;
                    if (fyd_hex4(j, &u)) return -1;
                    if (u >= 0xD800 && u <= 0xDBFF) {
                        if (j->pos + 2 > j->tam || j->s[j->pos] != '\\' ||
                            j->s[j->pos + 1] != 'u')
                            return fyd_falha(j, "par substituto \\u incompleto");
                        j->pos += 2;
                        uint32_t u2;
                        if (fyd_hex4(j, &u2)) return -1;
                        if (u2 < 0xDC00 || u2 > 0xDFFF)
                            return fyd_falha(j, "par substituto \\u invalido");
                        cp = 0x10000 + ((u - 0xD800) << 10) + (u2 - 0xDC00);
                    } else if (u >= 0xDC00 && u <= 0xDFFF) {
                        return fyd_falha(j, "substituto \\u solto");
                    } else cp = u;
                    break;
                }
                default: return fyd_falha(j, "escape invalido");
            }
        } else if (c < 0x20) {
            return fyd_falha(j, "controle sem escape no texto");
        } else if (c < 0x80) {
            cp = c;
        } else { /* UTF-8: confere continuacoes e faixa */
            int extra; uint32_t minv;
            if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; minv = 0x80; }
            else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; minv = 0x800; }
            else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; minv = 0x10000; }
            else return fyd_falha(j, "UTF-8 invalido");
            for (int i = 0; i < extra; i++) {
                if (j->pos >= j->tam) return fyd_falha(j, "UTF-8 cortado");
                uint8_t cc = (uint8_t)j->s[j->pos++];
                if ((cc & 0xC0) != 0x80) return fyd_falha(j, "UTF-8 invalido");
                cp = (cp << 6) | (cc & 0x3F);
            }
            if (cp < minv || cp > 0x10FFFF ||
                (cp >= 0xD800 && cp <= 0xDFFF))
                return fyd_falha(j, "UTF-8 fora da faixa");
        }
        if (saida) {
            char buf[4]; int bn;
            if (cp < 0x80) { buf[0] = (char)cp; bn = 1; }
            else if (cp < 0x800) {
                buf[0] = (char)(0xC0 | (cp >> 6));
                buf[1] = (char)(0x80 | (cp & 0x3F)); bn = 2;
            } else if (cp < 0x10000) {
                buf[0] = (char)(0xE0 | (cp >> 12));
                buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
                buf[2] = (char)(0x80 | (cp & 0x3F)); bn = 3;
            } else {
                buf[0] = (char)(0xF0 | (cp >> 18));
                buf[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
                buf[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
                buf[3] = (char)(0x80 | (cp & 0x3F)); bn = 4;
            }
            for (int i = 0; i < bn; i++) {
                if (n + 1 >= tam_saida) return fyd_falha(j, "texto maior que o destino");
                saida[n++] = buf[i];
            }
        }
    }
    if (saida) saida[n] = 0;
    return 0;
}
static int fyd_numero(FydJson *j, long *saida) {
    size_t ini = j->pos;
    if (j->pos < j->tam && j->s[j->pos] == '-') j->pos++;
    if (j->pos >= j->tam) return fyd_falha(j, "numero incompleto");
    if (j->s[j->pos] == '0') j->pos++;
    else if (j->s[j->pos] >= '1' && j->s[j->pos] <= '9') {
        while (j->pos < j->tam && j->s[j->pos] >= '0' && j->s[j->pos] <= '9')
            j->pos++;
    } else return fyd_falha(j, "numero invalido");
    int inteiro = 1;
    if (j->pos < j->tam && j->s[j->pos] == '.') {
        inteiro = 0; j->pos++;
        if (j->pos >= j->tam || j->s[j->pos] < '0' || j->s[j->pos] > '9')
            return fyd_falha(j, "fracao sem digitos");
        while (j->pos < j->tam && j->s[j->pos] >= '0' && j->s[j->pos] <= '9')
            j->pos++;
    }
    if (j->pos < j->tam && (j->s[j->pos] == 'e' || j->s[j->pos] == 'E')) {
        inteiro = 0; j->pos++;
        if (j->pos < j->tam && (j->s[j->pos] == '+' || j->s[j->pos] == '-'))
            j->pos++;
        if (j->pos >= j->tam || j->s[j->pos] < '0' || j->s[j->pos] > '9')
            return fyd_falha(j, "expoente sem digitos");
        while (j->pos < j->tam && j->s[j->pos] >= '0' && j->s[j->pos] <= '9')
            j->pos++;
    }
    if (saida) {
        if (!inteiro) return fyd_falha(j, "campo nao e numero inteiro");
        long v = 0; int neg = 0; size_t i = ini;
        if (j->s[i] == '-') { neg = 1; i++; }
        for (; i < j->pos; i++) v = v * 10 + (j->s[i] - '0');
        *saida = neg ? -v : v;
    }
    return 0;
}
static int fyd_literal(FydJson *j, const char *lit) {
    for (int i = 0; lit[i]; i++) {
        if (j->pos >= j->tam || j->s[j->pos] != lit[i])
            return fyd_falha(j, "literal invalido (true/false/null)");
        j->pos++;
    }
    return 0;
}
static int fyd_valor(FydJson *j, int prof);
static int fyd_objeto(FydJson *j, int prof) {
    j->pos++; /* { */
    fyd_espacos(j);
    if (j->pos < j->tam && j->s[j->pos] == '}') { j->pos++; return 0; }
    while (1) {
        fyd_espacos(j);
        if (fyd_texto(j, 0, 0)) return -1;
        fyd_espacos(j);
        if (j->pos >= j->tam || j->s[j->pos] != ':')
            return fyd_falha(j, "esperado ':' apos a chave");
        j->pos++;
        if (fyd_valor(j, prof + 1)) return -1;
        fyd_espacos(j);
        if (j->pos >= j->tam) return fyd_falha(j, "objeto sem fechar");
        if (j->s[j->pos] == ',') { j->pos++; continue; }
        if (j->s[j->pos] == '}') { j->pos++; return 0; }
        return fyd_falha(j, "esperado ',' ou '}' no objeto");
    }
}
static int fyd_lista(FydJson *j, int prof) {
    j->pos++; /* [ */
    fyd_espacos(j);
    if (j->pos < j->tam && j->s[j->pos] == ']') { j->pos++; return 0; }
    while (1) {
        if (fyd_valor(j, prof + 1)) return -1;
        fyd_espacos(j);
        if (j->pos >= j->tam) return fyd_falha(j, "lista sem fechar");
        if (j->s[j->pos] == ',') { j->pos++; continue; }
        if (j->s[j->pos] == ']') { j->pos++; return 0; }
        return fyd_falha(j, "esperado ',' ou ']' na lista");
    }
}
static int fyd_valor(FydJson *j, int prof) {
    if (prof > FYD_JSON_PROF_MAX)
        return fyd_falha(j, "JSON fundo demais (limite 32 niveis)");
    fyd_espacos(j);
    if (j->pos >= j->tam) return fyd_falha(j, "valor faltando");
    char c = j->s[j->pos];
    if (c == '{') return fyd_objeto(j, prof);
    if (c == '[') return fyd_lista(j, prof);
    if (c == '"') return fyd_texto(j, 0, 0);
    if (c == 't') return fyd_literal(j, "true");
    if (c == 'f') return fyd_literal(j, "false");
    if (c == 'n') return fyd_literal(j, "null");
    if (c == '-' || (c >= '0' && c <= '9')) return fyd_numero(j, 0);
    return fyd_falha(j, "valor JSON nao reconhecido");
}
int fyd_json_validar(const char *dados, size_t tam, FydJsonErro *erro) {
    if (!dados || !tam) {
        FydJson j = { dados ? dados : "", 0, 0, erro };
        return fyd_falha(&j, "JSON vazio");
    }
    FydJson j = { dados, tam, 0, erro };
    if (fyd_valor(&j, 0)) return -1;
    fyd_espacos(&j);
    if (j.pos != j.tam) return fyd_falha(&j, "lixo depois do JSON");
    return 0;
}
/* Procura chave no objeto raiz; deixa j->pos no inicio do valor. */
static int fyd_procurar(FydJson *j, const char *chave) {
    fyd_espacos(j);
    if (j->pos >= j->tam || j->s[j->pos] != '{')
        return fyd_falha(j, "raiz nao e objeto");
    j->pos++;
    fyd_espacos(j);
    if (j->pos < j->tam && j->s[j->pos] == '}') return -2;
    while (1) {
        char nome[96];
        fyd_espacos(j);
        if (fyd_texto(j, nome, sizeof(nome))) return -1;
        fyd_espacos(j);
        if (j->pos >= j->tam || j->s[j->pos] != ':')
            return fyd_falha(j, "esperado ':' apos a chave");
        j->pos++;
        fyd_espacos(j);
        int igual = 1;
        for (int i = 0; ; i++) {
            if (nome[i] != chave[i]) { igual = 0; break; }
            if (!nome[i]) break;
        }
        if (igual) return 0;
        if (fyd_valor(j, 1)) return -1;
        fyd_espacos(j);
        if (j->pos < j->tam && j->s[j->pos] == ',') { j->pos++; continue; }
        return -2;
    }
}
int fyd_json_obter_texto(const char *dados, size_t tam, const char *chave,
                         char *saida, size_t tam_saida, FydJsonErro *erro) {
    if (fyd_json_validar(dados, tam, erro)) return -1;
    FydJson j = { dados, tam, 0, erro };
    int rc = fyd_procurar(&j, chave);
    if (rc) return rc;
    if (j.pos >= j.tam || j.s[j.pos] != '"') {
        fyd_falha(&j, "campo nao e texto");
        return -3;
    }
    return fyd_texto(&j, saida, tam_saida) ? -1 : 0;
}
int fyd_json_obter_numero(const char *dados, size_t tam, const char *chave,
                          long *saida, FydJsonErro *erro) {
    if (fyd_json_validar(dados, tam, erro)) return -1;
    FydJson j = { dados, tam, 0, erro };
    int rc = fyd_procurar(&j, chave);
    if (rc) return rc;
    if (fyd_numero(&j, saida)) return -3;
    return 0;
}
int fyd_json_escapar(const char *texto, char *saida, size_t tam_saida) {
    if (!texto || !saida || !tam_saida) return -1;
    size_t n = 0;
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; texto[i]; i++) {
        uint8_t c = (uint8_t)texto[i];
        char buf[8]; int bn;
        switch (c) {
            case '"': buf[0] = '\\'; buf[1] = '"'; bn = 2; break;
            case '\\': buf[0] = '\\'; buf[1] = '\\'; bn = 2; break;
            case '\n': buf[0] = '\\'; buf[1] = 'n'; bn = 2; break;
            case '\r': buf[0] = '\\'; buf[1] = 'r'; bn = 2; break;
            case '\t': buf[0] = '\\'; buf[1] = 't'; bn = 2; break;
            default:
                if (c < 0x20) {
                    buf[0] = '\\'; buf[1] = 'u'; buf[2] = '0'; buf[3] = '0';
                    buf[4] = hex[c >> 4]; buf[5] = hex[c & 15]; bn = 6;
                } else { buf[0] = (char)c; bn = 1; }
        }
        if (n + (size_t)bn >= tam_saida) return -1;
        for (int k = 0; k < bn; k++) saida[n++] = buf[k];
    }
    saida[n] = 0;
    return (int)n;
}
