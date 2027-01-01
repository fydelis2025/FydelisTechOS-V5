/* fydb_server.c — servidor TCP do FYDB (Fase 3 Capacidade), Linux e Windows.
 * Autor: Adiel Santos Fontes · Muse coautor.
 * Uso: fydb_server [arquivo.fydb] [porta] [tam_registro] [max_registros]
 *      fydb_server banco.fydb 48291 --recuperar-admin <login>
 *      padrão: banco.fydb  48291  128  1024   (escuta só em 127.0.0.1)
 * Tabelas do catálogo usam o formato variável FYDBT4 (fyd_capacidade.c):
 * até 1 milhão de registros por tabela no desenho padrão, registro de
 * até 1 MiB, índice hash, journal por operação e blob separado.
 * Usuários do FydelisTechOS ficam em fydb_dados/sistema__usuarios.fydb,
 * senha só como PBKDF2-HMAC-SHA256 com salt (fyd_senha.c).
 * Uma trava global serializa tudo: o núcleo Assembly tem buffers globais. */
#include "fydb.h"
#include "fyd_journal.h"
#include "fyd_capacidade.h"
#include "fyd_senha.h"
#include <stdarg.h>
#ifndef _WIN32
char *getpass(const char *fyd_prompt);
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <direct.h>
typedef SOCKET fyd_socket_t;
static CRITICAL_SECTION fyd_trava;
#define FYD_TRAVAR()   EnterCriticalSection(&fyd_trava)
#define FYD_DESTRAVAR() LeaveCriticalSection(&fyd_trava)
#define fyd_fechar_socket closesocket
#else
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
typedef int fyd_socket_t;
static pthread_mutex_t fyd_trava = PTHREAD_MUTEX_INITIALIZER;
#define FYD_TRAVAR()   pthread_mutex_lock(&fyd_trava)
#define FYD_DESTRAVAR() pthread_mutex_unlock(&fyd_trava)
#define fyd_fechar_socket close
#endif

static int fyd_fd_banco = -1;
static int fyd_fd_auditoria = -1; /* <banco>.auditoria.fydb, append-only */
static int fyd_fd_cve = -1;       /* <banco>.cve.fydb, controle de CVE */
#define FYD_TAM_AUDITORIA 192
#define FYD_MAX_AUDITORIA 8192
#define FYD_TAM_CVE 256
#define FYD_MAX_CVE 2048

/* Trilha de auditoria: quem (uid da sessão do server), operação, índice,
 * resultado e timestamp. Só acrescenta; nenhum comando apaga/edita. */
static void fyd_auditar(const char *fyd_op, long fyd_indice, int fyd_resultado) {
    if (fyd_fd_auditoria < 0) return;
    char fyd_registro[FYD_TAM_AUDITORIA];
    char fyd_quando[32];
    time_t fyd_agora = time(NULL);
    struct tm fyd_tm;
#ifdef _WIN32
    localtime_s(&fyd_tm, &fyd_agora);
#else
    localtime_r(&fyd_agora, &fyd_tm);
#endif
    strftime(fyd_quando, sizeof fyd_quando, "%Y-%m-%dT%H:%M:%S", &fyd_tm);
    memset(fyd_registro, 0, sizeof fyd_registro);
    snprintf(fyd_registro, sizeof fyd_registro,
             "%s|uid=0|op=%s|indice=%ld|resultado=%d",
             fyd_quando, fyd_op, fyd_indice, fyd_resultado);
    fydb_inserir(fyd_fd_auditoria, fyd_registro);
}
static char fyd_caminho_banco[1024] = "banco.fydb";
static int fyd_tam_registro = 128;

static void fyd_enviar(fyd_socket_t fyd_s, const char *fyd_texto) {
    size_t fyd_restante = strlen(fyd_texto);
    const char *fyd_p = fyd_texto;
    while (fyd_restante > 0) {
        int fyd_n = (int)send(fyd_s, fyd_p, (int)fyd_restante, 0);
        if (fyd_n <= 0) return;
        fyd_p += fyd_n;
        fyd_restante -= (size_t)fyd_n;
    }
}


static unsigned long long fyd_tamanho_arquivo(const char *fyd_caminho) {
    FILE *fyd_f = fopen(fyd_caminho, "rb");
    if (!fyd_f) return 0;
#ifdef _WIN32
    _fseeki64(fyd_f, 0, SEEK_END);
    long long fyd_tam = _ftelli64(fyd_f);
#else
    fseeko(fyd_f, 0, SEEK_END);
    long long fyd_tam = (long long)ftello(fyd_f);
#endif
    fclose(fyd_f);
    return fyd_tam > 0 ? (unsigned long long)fyd_tam : 0;
}

static void fyd_enviarf(fyd_socket_t fyd_s, const char *fyd_formato, ...) {
    va_list fyd_ap;
    va_start(fyd_ap, fyd_formato);
    va_list fyd_ap2;
    va_copy(fyd_ap2, fyd_ap);
    int fyd_tam = vsnprintf(NULL, 0, fyd_formato, fyd_ap);
    va_end(fyd_ap);
    if (fyd_tam < 0) { va_end(fyd_ap2); return; }
    char *fyd_buf = (char *)malloc((size_t)fyd_tam + 1);
    if (!fyd_buf) { va_end(fyd_ap2); return; }
    vsnprintf(fyd_buf, (size_t)fyd_tam + 1, fyd_formato, fyd_ap2);
    va_end(fyd_ap2);
    fyd_enviar(fyd_s, fyd_buf);
    free(fyd_buf);
}

/* Divide argumentos separados por espaço (valores vão codificados). */
static int fyd_dividir_args(char *fyd_texto, char ***fyd_args) {
    int fyd_qtd = 0, fyd_cap = 0;
    char **fyd_v = NULL;
    char *fyd_p = fyd_texto;
    while (fyd_p && *fyd_p) {
        while (*fyd_p == ' ' || *fyd_p == '\t') fyd_p++;
        if (!*fyd_p) break;
        char *fyd_inicio = fyd_p;
        while (*fyd_p && *fyd_p != ' ' && *fyd_p != '\t') fyd_p++;
        if (*fyd_p) *fyd_p++ = '\0';
        if (fyd_qtd == fyd_cap) {
            fyd_cap = fyd_cap ? fyd_cap * 2 : 8;
            fyd_v = (char **)realloc(fyd_v, (size_t)fyd_cap * sizeof(char *));
            if (!fyd_v) return -1;
        }
        fyd_v[fyd_qtd++] = fyd_inicio;
    }
    *fyd_args = fyd_v;
    return fyd_qtd;
}

/* ── Fase 2/3: catálogo de bancos/tabelas/views sobre o FYDB ─────────────
 * O núcleo continua sendo slots/registros. O catálogo é outro arquivo
 * .fydb (registros de 512 bytes) e cada tabela é um arquivo .fydb próprio
 * em fydb_dados/. Não é SQL relacional completo: é esquema real, tipos,
 * chave primária, filtro e view salva, sem fingir o que ainda não existe. */
#define FYD_TAM_CATALOGO 512
#define FYD_MAX_CATALOGO 4096
#define FYD_MAX_COLUNAS 16
#define FYD_MAX_TABELAS_ABERTAS 64
static int fyd_fd_catalogo = -1;
static char fyd_caminho_catalogo[1100] = "";
static char fyd_dir_dados[1100] = "fydb_dados";

typedef struct {
    char fyd_banco_atual[64];
    char fyd_login[64];      /* usuário do FydelisTechOS logado nesta sessão */
    char fyd_papel[16];      /* admin ou usuario */
    long fyd_uid;
} FydSessao;
typedef struct {
    char fyd_caminho[1200];
    char fyd_banco[64];
    char fyd_tabela[64];
    FydTabelaCap *fyd_cap;
} FydTabelaAberta;
static FydTabelaAberta fyd_tabelas_abertas[FYD_MAX_TABELAS_ABERTAS];
static int fyd_qtd_tabelas_abertas = 0;

static int fyd_nome_valido(const char *fyd_nome) {
    if (!fyd_nome || !*fyd_nome || strlen(fyd_nome) > 48) return 0;
    for (const char *fyd_p = fyd_nome; *fyd_p; fyd_p++) {
        unsigned char fyd_c = (unsigned char)*fyd_p;
        if (!((fyd_c >= 'a' && fyd_c <= 'z') || (fyd_c >= '0' && fyd_c <= '9') ||
              fyd_c == '_' || fyd_c == '-')) return 0;
    }
    return 1;
}

static void fyd_codificar(const char *fyd_origem, char *fyd_destino, size_t fyd_tam) {
    static const char *fyd_hex = "0123456789ABCDEF";
    size_t fyd_o = 0;
    for (size_t fyd_i = 0; fyd_origem[fyd_i] && fyd_o + 3 < fyd_tam; fyd_i++) {
        unsigned char fyd_c = (unsigned char)fyd_origem[fyd_i];
        if ((fyd_c >= 'a' && fyd_c <= 'z') || (fyd_c >= 'A' && fyd_c <= 'Z') ||
            (fyd_c >= '0' && fyd_c <= '9') || fyd_c == '-' || fyd_c == '_' || fyd_c == '.') {
            fyd_destino[fyd_o++] = (char)fyd_c;
        } else {
            fyd_destino[fyd_o++] = '%';
            fyd_destino[fyd_o++] = fyd_hex[fyd_c >> 4];
            fyd_destino[fyd_o++] = fyd_hex[fyd_c & 15];
        }
    }
    fyd_destino[fyd_o] = '\0';
}

static int fyd_hex_valor(char fyd_c) {
    if (fyd_c >= '0' && fyd_c <= '9') return fyd_c - '0';
    if (fyd_c >= 'A' && fyd_c <= 'F') return fyd_c - 'A' + 10;
    if (fyd_c >= 'a' && fyd_c <= 'f') return fyd_c - 'a' + 10;
    return -1;
}

static void fyd_decodificar(const char *fyd_origem, char *fyd_destino, size_t fyd_tam) {
    size_t fyd_o = 0;
    for (size_t fyd_i = 0; fyd_origem[fyd_i] && fyd_o + 1 < fyd_tam; fyd_i++) {
        if (fyd_origem[fyd_i] == '%' && fyd_hex_valor(fyd_origem[fyd_i + 1]) >= 0 &&
            fyd_hex_valor(fyd_origem[fyd_i + 2]) >= 0) {
            fyd_destino[fyd_o++] = (char)(fyd_hex_valor(fyd_origem[fyd_i + 1]) * 16 +
                                          fyd_hex_valor(fyd_origem[fyd_i + 2]));
            fyd_i += 2;
        } else {
            fyd_destino[fyd_o++] = fyd_origem[fyd_i];
        }
    }
    fyd_destino[fyd_o] = '\0';
}

static int fyd_catalogo_registros(char fyd_registros[][513], int *fyd_indices, int fyd_max) {
    int fyd_qtd = 0;
    int fyd_cap = fydb_capacidade(fyd_fd_catalogo);
    for (int fyd_i = 0; fyd_i < fyd_cap && fyd_qtd < fyd_max; fyd_i++) {
        char fyd_registro[513];
        memset(fyd_registro, 0, sizeof fyd_registro);
        if (fydb_ler(fyd_fd_catalogo, fyd_i, fyd_registro) == FYDB_OK) {
            fyd_registro[FYD_TAM_CATALOGO] = '\0';
            snprintf(fyd_registros[fyd_qtd], 513, "%s", fyd_registro);
            if (fyd_indices) fyd_indices[fyd_qtd] = fyd_i;
            fyd_qtd++;
        }
    }
    return fyd_qtd;
}

static int fyd_catalogo_procurar(const char *fyd_prefixo, char *fyd_saida, size_t fyd_tam) {
    static char fyd_registros[256][513];
    int fyd_qtd = fyd_catalogo_registros(fyd_registros, NULL, 256);
    size_t fyd_len = strlen(fyd_prefixo);
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        if (strncmp(fyd_registros[fyd_i], fyd_prefixo, fyd_len) == 0) {
            if (fyd_saida) snprintf(fyd_saida, fyd_tam, "%.512s", fyd_registros[fyd_i]);
            return 1;
        }
    }
    return 0;
}

static int fyd_catalogo_inserir(const char *fyd_registro_texto) {
    char fyd_registro[FYD_TAM_CATALOGO];
    memset(fyd_registro, 0, sizeof fyd_registro);
    snprintf(fyd_registro, sizeof fyd_registro, "%s", fyd_registro_texto);
    if (fyd_journal_iniciar(fyd_caminho_catalogo) != 0) return -1;
    int fyd_idx = fydb_inserir(fyd_fd_catalogo, fyd_registro);
    if (fyd_idx >= 0) fyd_journal_concluir(fyd_caminho_catalogo);
    else fyd_journal_recuperar(fyd_caminho_catalogo);
    return fyd_idx;
}

static int fyd_catalogo_procurar_ultimo(const char *fyd_prefixo, char *fyd_saida, size_t fyd_tam) {
    static char fyd_registros[512][513];
    int fyd_qtd = fyd_catalogo_registros(fyd_registros, NULL, 512);
    size_t fyd_len = strlen(fyd_prefixo);
    int fyd_achou = 0;
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        if (strncmp(fyd_registros[fyd_i], fyd_prefixo, fyd_len) == 0) {
            if (fyd_saida) snprintf(fyd_saida, fyd_tam, "%.512s", fyd_registros[fyd_i]);
            fyd_achou = 1;
        }
    }
    return fyd_achou;
}

static unsigned long long fyd_capacidade_tabela(const char *fyd_banco, const char *fyd_tabela) {
    char fyd_prefixo[160], fyd_registro[513];
    snprintf(fyd_prefixo, sizeof fyd_prefixo, "CAPACIDADE|%s|%s|", fyd_banco, fyd_tabela);
    if (fyd_catalogo_procurar_ultimo(fyd_prefixo, fyd_registro, sizeof fyd_registro)) {
        unsigned long long fyd_cap = strtoull(fyd_registro + strlen(fyd_prefixo), NULL, 10);
        if (fyd_cap > 0) return fyd_cap;
    }
    return FYD_CAP_CAPACIDADE_PADRAO;
}

static int fyd_banco_existe(const char *fyd_banco) {
    if (strcmp(fyd_banco, "principal") == 0) return 1;
    char fyd_prefixo[96];
    snprintf(fyd_prefixo, sizeof fyd_prefixo, "BANCO|%s|", fyd_banco);
    return fyd_catalogo_procurar(fyd_prefixo, NULL, 0);
}

static int fyd_obter_tabela(const char *fyd_banco, const char *fyd_tabela,
                            char *fyd_spec, size_t fyd_tam) {
    if (strcmp(fyd_banco, "principal") == 0 && strcmp(fyd_tabela, "registros") == 0) {
        snprintf(fyd_spec, fyd_tam, "registro:texto");
        return 1;
    }
    char fyd_prefixo[160], fyd_registro[513];
    snprintf(fyd_prefixo, sizeof fyd_prefixo, "TABELA|%s|%s|", fyd_banco, fyd_tabela);
    if (!fyd_catalogo_procurar(fyd_prefixo, fyd_registro, sizeof fyd_registro)) return 0;
    snprintf(fyd_spec, fyd_tam, "%s", fyd_registro + strlen(fyd_prefixo));
    return 1;
}

static int fyd_obter_view(const char *fyd_banco, const char *fyd_view,
                          char *fyd_tabela, size_t fyd_tam_tabela,
                          char *fyd_filtro, size_t fyd_tam_filtro) {
    char fyd_prefixo[160], fyd_registro[513];
    snprintf(fyd_prefixo, sizeof fyd_prefixo, "VIEW|%s|%s|", fyd_banco, fyd_view);
    if (!fyd_catalogo_procurar(fyd_prefixo, fyd_registro, sizeof fyd_registro)) return 0;
    char *fyd_resto = fyd_registro + strlen(fyd_prefixo);
    char *fyd_sep = strchr(fyd_resto, '|');
    if (!fyd_sep) return 0;
    *fyd_sep = '\0';
    snprintf(fyd_tabela, fyd_tam_tabela, "%s", fyd_resto);
    snprintf(fyd_filtro, fyd_tam_filtro, "%s", fyd_sep + 1);
    return 1;
}

typedef struct {
    char fyd_nome[64];
    char fyd_tipo[16];
    int fyd_pk;
} FydColuna;

static int fyd_parse_colunas(const char *fyd_spec, FydColuna *fyd_colunas) {
    char fyd_copia[512];
    snprintf(fyd_copia, sizeof fyd_copia, "%s", fyd_spec);
    int fyd_qtd = 0;
    char *fyd_save = NULL;
#ifdef _WIN32
    char *fyd_parte = strtok_s(fyd_copia, ",", &fyd_save);
#else
    char *fyd_parte = strtok_r(fyd_copia, ",", &fyd_save);
#endif
    while (fyd_parte && fyd_qtd < FYD_MAX_COLUNAS) {
        char fyd_nome[64] = "", fyd_tipo[16] = "", fyd_extra[16] = "";
        if (sscanf(fyd_parte, "%63[^:]:%15[^:]:%15s", fyd_nome, fyd_tipo, fyd_extra) < 2)
            return -1;
        if (!fyd_nome_valido(fyd_nome)) return -1;
        if (strcmp(fyd_tipo, "inteiro") && strcmp(fyd_tipo, "decimal") &&
            strcmp(fyd_tipo, "texto") && strcmp(fyd_tipo, "data") &&
            strcmp(fyd_tipo, "logico")) return -1;
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++)
            if (strcmp(fyd_colunas[fyd_i].fyd_nome, fyd_nome) == 0) return -1;
        snprintf(fyd_colunas[fyd_qtd].fyd_nome, 64, "%s", fyd_nome);
        snprintf(fyd_colunas[fyd_qtd].fyd_tipo, 16, "%s", fyd_tipo);
        fyd_colunas[fyd_qtd].fyd_pk = strcmp(fyd_extra, "pk") == 0;
        fyd_qtd++;
#ifdef _WIN32
        fyd_parte = strtok_s(NULL, ",", &fyd_save);
#else
        fyd_parte = strtok_r(NULL, ",", &fyd_save);
#endif
    }
    return fyd_qtd > 0 ? fyd_qtd : -1;
}

static void fyd_caminho_tabela(const char *fyd_banco, const char *fyd_tabela,
                               char *fyd_saida, size_t fyd_tam) {
    snprintf(fyd_saida, fyd_tam, "%s/%s__%s.fydb", fyd_dir_dados, fyd_banco, fyd_tabela);
}

static int fyd_dividir_valores(const char *fyd_linha, char ***fyd_valores);
static void fyd_liberar_valores(char **fyd_v, int fyd_qtd);
static char *fyd_juntar_valores(char **fyd_valores, int fyd_qtd);

/* Usuário antigo encontrado na migração (login/senha) vira usuário do
 * sistema com troca de senha marcada. Definido na seção de usuários. */
static int fyd_importar_usuario_migrado(const char *fyd_login, const char *fyd_hash,
                                        long fyd_uid, const char *fyd_papel);

typedef struct {
    FydColuna fyd_colunas[FYD_MAX_COLUNAS];
    int fyd_qtd_colunas;
    int fyd_col_login;
    int fyd_col_senha;
    int fyd_col_uid;
    int fyd_col_papel;
} FydCtxMigracao;

/* Na migração, senha antiga em texto puro vira hash PBKDF2 na hora e o
 * login é importado para a tabela de usuários do FydelisTechOS. A senha
 * antiga nunca é impressa, auditada ou devolvida. */
static char *fyd_transformar_migracao(const char *fyd_payload, void *fyd_ctx_bruto) {
    FydCtxMigracao *fyd_ctx = (FydCtxMigracao *)fyd_ctx_bruto;
    if (!fyd_ctx || fyd_ctx->fyd_col_senha < 0) return NULL;
    char **fyd_valores = NULL;
    int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_valores);
    if (fyd_qtd != fyd_ctx->fyd_qtd_colunas) {
        fyd_liberar_valores(fyd_valores, fyd_qtd > 0 ? fyd_qtd : 0);
        return NULL;
    }
    char *fyd_saida = NULL;
    const char *fyd_senha = fyd_valores[fyd_ctx->fyd_col_senha];
    if (*fyd_senha && !fyd_senha_formato_hash(fyd_senha)) {
        char fyd_hash[FYD_SENHA_TAM_GUARDADA];
        if (fyd_senha_gerar(fyd_senha, fyd_hash, sizeof fyd_hash) == 0) {
            free(fyd_valores[fyd_ctx->fyd_col_senha]);
            fyd_valores[fyd_ctx->fyd_col_senha] = (char *)malloc(strlen(fyd_hash) + 1);
            if (fyd_valores[fyd_ctx->fyd_col_senha]) {
                strcpy(fyd_valores[fyd_ctx->fyd_col_senha], fyd_hash);
                fyd_saida = fyd_juntar_valores(fyd_valores, fyd_qtd);
            }
        }
    }
    if (fyd_ctx->fyd_col_login >= 0 && *fyd_valores[fyd_ctx->fyd_col_login] &&
        fyd_senha_formato_hash(fyd_valores[fyd_ctx->fyd_col_senha])) {
        long fyd_uid = fyd_ctx->fyd_col_uid >= 0 ? atol(fyd_valores[fyd_ctx->fyd_col_uid]) : 0;
        const char *fyd_papel = fyd_ctx->fyd_col_papel >= 0
            ? fyd_valores[fyd_ctx->fyd_col_papel] : "usuario";
        fyd_importar_usuario_migrado(fyd_valores[fyd_ctx->fyd_col_login],
                                     fyd_valores[fyd_ctx->fyd_col_senha],
                                     fyd_uid, fyd_papel);
    }
    fyd_liberar_valores(fyd_valores, fyd_qtd);
    return fyd_saida;
}

static FydTabelaCap *fyd_cap_tabela(const char *fyd_banco, const char *fyd_tabela,
                                    const char *fyd_spec) {
    char fyd_caminho[1200];
    fyd_caminho_tabela(fyd_banco, fyd_tabela, fyd_caminho, sizeof fyd_caminho);
    for (int fyd_i = 0; fyd_i < fyd_qtd_tabelas_abertas; fyd_i++)
        if (strcmp(fyd_tabelas_abertas[fyd_i].fyd_caminho, fyd_caminho) == 0)
            return fyd_tabelas_abertas[fyd_i].fyd_cap;
    if (fyd_qtd_tabelas_abertas >= FYD_MAX_TABELAS_ABERTAS) return NULL;
    FydCtxMigracao fyd_ctx;
    memset(&fyd_ctx, 0, sizeof fyd_ctx);
    fyd_ctx.fyd_col_login = fyd_ctx.fyd_col_senha = -1;
    fyd_ctx.fyd_col_uid = fyd_ctx.fyd_col_papel = -1;
    if (fyd_spec) {
        fyd_ctx.fyd_qtd_colunas = fyd_parse_colunas(fyd_spec, fyd_ctx.fyd_colunas);
        for (int fyd_i = 0; fyd_i < fyd_ctx.fyd_qtd_colunas; fyd_i++) {
            const char *fyd_nome = fyd_ctx.fyd_colunas[fyd_i].fyd_nome;
            if (strcmp(fyd_nome, "login") == 0 || strcmp(fyd_nome, "usuario") == 0)
                fyd_ctx.fyd_col_login = fyd_i;
            else if (strcmp(fyd_nome, "senha") == 0 || strcmp(fyd_nome, "password") == 0)
                fyd_ctx.fyd_col_senha = fyd_i;
            else if (strcmp(fyd_nome, "uid") == 0)
                fyd_ctx.fyd_col_uid = fyd_i;
            else if (strcmp(fyd_nome, "papel") == 0 || strcmp(fyd_nome, "perfil") == 0)
                fyd_ctx.fyd_col_papel = fyd_i;
        }
    }
    FydTabelaCap *fyd_cap = NULL;
    char fyd_erro[256] = "";
    if (fyd_cap_abrir(fyd_caminho, fyd_capacidade_tabela(fyd_banco, fyd_tabela),
                      fyd_ctx.fyd_col_senha >= 0 ? fyd_transformar_migracao : NULL,
                      &fyd_ctx, &fyd_cap, fyd_erro, sizeof fyd_erro) != FYD_CAP_OK) {
        fprintf(stderr, "[fydb] tabela %s.%s: %s\n", fyd_banco, fyd_tabela, fyd_erro);
        return NULL;
    }
    FydCapInfo fyd_info;
    fyd_cap_info(fyd_cap, &fyd_info);
    if (fyd_info.fyd_migrada)
        fyd_auditar("MIGRACAO_TABELA_FASE3", (long)fyd_info.fyd_registros, 0);
    snprintf(fyd_tabelas_abertas[fyd_qtd_tabelas_abertas].fyd_caminho, 1200, "%s", fyd_caminho);
    snprintf(fyd_tabelas_abertas[fyd_qtd_tabelas_abertas].fyd_banco, 64, "%s", fyd_banco);
    snprintf(fyd_tabelas_abertas[fyd_qtd_tabelas_abertas].fyd_tabela, 64, "%s", fyd_tabela);
    fyd_tabelas_abertas[fyd_qtd_tabelas_abertas].fyd_cap = fyd_cap;
    fyd_qtd_tabelas_abertas++;
    return fyd_cap;
}

/* Valores dinâmicos: texto longo/JSON além dos 256 bytes antigos. */
static int fyd_dividir_valores(const char *fyd_linha, char ***fyd_valores) {
    int fyd_qtd = 1;
    for (const char *fyd_p = fyd_linha; *fyd_p; fyd_p++) if (*fyd_p == '|') fyd_qtd++;
    char **fyd_v = (char **)calloc((size_t)fyd_qtd, sizeof(char *));
    if (!fyd_v) return -1;
    const char *fyd_inicio = fyd_linha;
    int fyd_idx = 0;
    for (const char *fyd_p = fyd_linha; ; fyd_p++) {
        if (*fyd_p == '|' || *fyd_p == '\0') {
            size_t fyd_len = (size_t)(fyd_p - fyd_inicio);
            char *fyd_bruto = (char *)malloc(fyd_len + 1);
            if (!fyd_bruto) {
                for (int fyd_i = 0; fyd_i < fyd_idx; fyd_i++) free(fyd_v[fyd_i]);
                free(fyd_v);
                return -1;
            }
            memcpy(fyd_bruto, fyd_inicio, fyd_len);
            fyd_bruto[fyd_len] = '\0';
            char *fyd_dec = (char *)malloc(fyd_len + 1);
            if (!fyd_dec) { free(fyd_bruto); return -1; }
            fyd_decodificar(fyd_bruto, fyd_dec, fyd_len + 1);
            free(fyd_bruto);
            fyd_v[fyd_idx++] = fyd_dec;
            if (*fyd_p == '\0') break;
            fyd_inicio = fyd_p + 1;
        }
    }
    *fyd_valores = fyd_v;
    return fyd_qtd;
}

static void fyd_liberar_valores(char **fyd_v, int fyd_qtd) {
    if (!fyd_v) return;
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) free(fyd_v[fyd_i]);
    free(fyd_v);
}

static char *fyd_juntar_valores(char **fyd_valores, int fyd_qtd) {
    size_t fyd_total = 1;
    char **fyd_cod = (char **)calloc((size_t)fyd_qtd, sizeof(char *));
    if (!fyd_cod) return NULL;
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        fyd_cod[fyd_i] = (char *)malloc(strlen(fyd_valores[fyd_i]) * 3 + 1);
        if (!fyd_cod[fyd_i]) {
            for (int fyd_j = 0; fyd_j < fyd_i; fyd_j++) free(fyd_cod[fyd_j]);
            free(fyd_cod);
            return NULL;
        }
        fyd_codificar(fyd_valores[fyd_i], fyd_cod[fyd_i], strlen(fyd_valores[fyd_i]) * 3 + 1);
        fyd_total += strlen(fyd_cod[fyd_i]) + 1;
    }
    char *fyd_saida = (char *)malloc(fyd_total);
    if (!fyd_saida) {
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) free(fyd_cod[fyd_i]);
        free(fyd_cod);
        return NULL;
    }
    fyd_saida[0] = '\0';
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        if (fyd_i) strcat(fyd_saida, "|");
        strcat(fyd_saida, fyd_cod[fyd_i]);
        free(fyd_cod[fyd_i]);
    }
    free(fyd_cod);
    return fyd_saida;
}

static int fyd_valor_tipo_ok(const char *fyd_tipo, const char *fyd_valor) {
    if (!*fyd_valor) return 1; /* vazio = nulo simples nesta fase */
    if (strcmp(fyd_tipo, "texto") == 0) return 1;
    if (strcmp(fyd_tipo, "logico") == 0)
        return strcmp(fyd_valor, "sim") == 0 || strcmp(fyd_valor, "nao") == 0 ||
               strcmp(fyd_valor, "true") == 0 || strcmp(fyd_valor, "false") == 0;
    if (strcmp(fyd_tipo, "data") == 0) {
        int fyd_a, fyd_m, fyd_d;
        return sscanf(fyd_valor, "%4d-%2d-%2d", &fyd_a, &fyd_m, &fyd_d) == 3 &&
               fyd_m >= 1 && fyd_m <= 12 && fyd_d >= 1 && fyd_d <= 31;
    }
    char *fyd_fim = NULL;
    if (strcmp(fyd_tipo, "inteiro") == 0) {
        (void)strtol(fyd_valor, &fyd_fim, 10);
        return fyd_fim && *fyd_fim == '\0';
    }
    if (strcmp(fyd_tipo, "decimal") == 0) {
        (void)strtod(fyd_valor, &fyd_fim);
        return fyd_fim && *fyd_fim == '\0';
    }
    return 0;
}

static int fyd_filtro_campo(const char *fyd_filtro, FydColuna *fyd_colunas,
                            int fyd_qtd_colunas, int *fyd_coluna,
                            char *fyd_valor, size_t fyd_tam, char *fyd_op) {
    if (!fyd_filtro || !*fyd_filtro || strcmp(fyd_filtro, "TODOS") == 0) return 0;
    const char *fyd_sep = strchr(fyd_filtro, '=');
    *fyd_op = '=';
    if (!fyd_sep) { fyd_sep = strchr(fyd_filtro, '~'); *fyd_op = '~'; }
    if (!fyd_sep) return -1;
    char fyd_campo[64] = "";
    size_t fyd_len = (size_t)(fyd_sep - fyd_filtro);
    if (fyd_len >= sizeof fyd_campo) return -1;
    memcpy(fyd_campo, fyd_filtro, fyd_len);
    char *fyd_cod = (char *)malloc(strlen(fyd_sep + 1) + 1);
    if (!fyd_cod) return -1;
    strcpy(fyd_cod, fyd_sep + 1);
    fyd_decodificar(fyd_cod, fyd_valor, fyd_tam);
    free(fyd_cod);
    for (int fyd_i = 0; fyd_i < fyd_qtd_colunas; fyd_i++) {
        if (strcmp(fyd_colunas[fyd_i].fyd_nome, fyd_campo) == 0) {
            *fyd_coluna = fyd_i;
            return 1;
        }
    }
    return -1;
}

static int fyd_corresponde_filtro(FydColuna *fyd_colunas, int fyd_qtd_colunas,
                                  char **fyd_valores, const char *fyd_filtro) {
    int fyd_coluna = -1;
    char fyd_op = '=';
    char *fyd_valor = (char *)malloc(strlen(fyd_filtro ? fyd_filtro : "") + 1);
    if (!fyd_valor) return 0;
    int fyd_tem = fyd_filtro_campo(fyd_filtro, fyd_colunas, fyd_qtd_colunas,
                                   &fyd_coluna, fyd_valor,
                                   strlen(fyd_filtro ? fyd_filtro : "") + 1, &fyd_op);
    if (fyd_tem == 0) { free(fyd_valor); return 1; }
    if (fyd_tem < 0) { free(fyd_valor); return 0; }
    int fyd_ok = fyd_op == '=' ? strcmp(fyd_valores[fyd_coluna], fyd_valor) == 0
                                : strstr(fyd_valores[fyd_coluna], fyd_valor) != NULL;
    free(fyd_valor);
    return fyd_ok;
}

typedef struct {
    fyd_socket_t fyd_s;
    FydColuna *fyd_colunas;
    int fyd_qtd_colunas;
    const char *fyd_filtro;
    long fyd_deslocamento;
    long fyd_limite;
    long fyd_vistos;
    long fyd_total;
} FydCtxEnviar;

static int fyd_visitar_enviar(unsigned long long fyd_id, const char *fyd_payload,
                              size_t fyd_tam, void *fyd_ctx_bruto) {
    (void)fyd_tam;
    FydCtxEnviar *fyd_ctx = (FydCtxEnviar *)fyd_ctx_bruto;
    if (fyd_ctx->fyd_filtro && strcmp(fyd_ctx->fyd_filtro, "TODOS") != 0) {
        char **fyd_valores = NULL;
        int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_valores);
        int fyd_ok = fyd_qtd == fyd_ctx->fyd_qtd_colunas &&
                     fyd_corresponde_filtro(fyd_ctx->fyd_colunas, fyd_ctx->fyd_qtd_colunas,
                                            fyd_valores, fyd_ctx->fyd_filtro);
        fyd_liberar_valores(fyd_valores, fyd_qtd > 0 ? fyd_qtd : 0);
        if (!fyd_ok) return 0;
    }
    fyd_ctx->fyd_total++;
    if (fyd_ctx->fyd_vistos++ < fyd_ctx->fyd_deslocamento) return 0;
    if (fyd_ctx->fyd_limite > 0 && fyd_ctx->fyd_total - fyd_ctx->fyd_deslocamento > fyd_ctx->fyd_limite)
        return 0;
    fyd_enviarf(fyd_ctx->fyd_s, "REG %llu %s\n", fyd_id, fyd_payload);
    return 0;
}

static void fyd_enviar_linhas_tabela_paginado(fyd_socket_t fyd_s, const char *fyd_banco,
                                              const char *fyd_tabela, const char *fyd_filtro,
                                              long fyd_deslocamento, long fyd_limite) {
    char fyd_spec[512];
    if (!fyd_obter_tabela(fyd_banco, fyd_tabela, fyd_spec, sizeof fyd_spec)) {
        fyd_enviar(fyd_s, "ERRO tabela nao encontrada\n");
        return;
    }
    FydColuna fyd_colunas[FYD_MAX_COLUNAS];
    int fyd_qtd_colunas = fyd_parse_colunas(fyd_spec, fyd_colunas);
    if (fyd_qtd_colunas < 0) { fyd_enviar(fyd_s, "ERRO esquema invalido no catalogo\n"); return; }
    fyd_enviarf(fyd_s, "COLUNAS %s\n", fyd_spec);
    long fyd_total = 0;
    if (strcmp(fyd_banco, "principal") == 0 && strcmp(fyd_tabela, "registros") == 0) {
        int fyd_cap = fydb_capacidade(fyd_fd_banco);
        long fyd_vistos = 0;
        for (int fyd_i = 0; fyd_i < fyd_cap; fyd_i++) {
            char fyd_registro[513];
            memset(fyd_registro, 0, sizeof fyd_registro);
            if (fydb_ler(fyd_fd_banco, fyd_i, fyd_registro) != FYDB_OK) continue;
            fyd_registro[fyd_tam_registro] = '\0';
            char *fyd_valores[1] = {fyd_registro};
            if (!fyd_corresponde_filtro(fyd_colunas, 1, fyd_valores, fyd_filtro)) continue;
            fyd_total++;
            if (fyd_vistos++ < fyd_deslocamento) continue;
            if (fyd_limite > 0 && fyd_total - fyd_deslocamento > fyd_limite) continue;
            char fyd_cod[1024];
            fyd_codificar(fyd_registro, fyd_cod, sizeof fyd_cod);
            fyd_enviarf(fyd_s, "REG %d %s\n", fyd_i, fyd_cod);
        }
        fyd_enviarf(fyd_s, "OK %ld\n", fyd_total);
        return;
    }
    FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_banco, fyd_tabela, fyd_spec);
    if (!fyd_cap) { fyd_enviar(fyd_s, "ERRO nao abriu arquivo da tabela\n"); return; }
    FydCtxEnviar fyd_ctx;
    memset(&fyd_ctx, 0, sizeof fyd_ctx);
    fyd_ctx.fyd_s = fyd_s;
    fyd_ctx.fyd_colunas = fyd_colunas;
    fyd_ctx.fyd_qtd_colunas = fyd_qtd_colunas;
    fyd_ctx.fyd_deslocamento = fyd_deslocamento;
    fyd_ctx.fyd_limite = fyd_limite;
    int fyd_coluna = -1;
    char fyd_op = '=';
    char *fyd_valor = (char *)malloc(strlen(fyd_filtro ? fyd_filtro : "") + 1);
    int fyd_tem = fyd_valor ? fyd_filtro_campo(fyd_filtro, fyd_colunas, fyd_qtd_colunas,
                                               &fyd_coluna, fyd_valor,
                                               strlen(fyd_filtro ? fyd_filtro : "") + 1,
                                               &fyd_op) : -1;
    if (fyd_tem == 1 && fyd_op == '=') {
        /* igualdade usa índice: não varre a tabela inteira */
        fyd_cap_buscar_campo(fyd_cap, fyd_coluna, fyd_valor,
                             (FydCapVisitar)fyd_visitar_enviar, &fyd_ctx);
    } else {
        fyd_ctx.fyd_filtro = fyd_filtro;
        fyd_cap_iterar(fyd_cap, (FydCapVisitar)fyd_visitar_enviar, &fyd_ctx);
    }
    free(fyd_valor);
    FydCapInfo fyd_info;
    fyd_cap_info(fyd_cap, &fyd_info);
    fyd_enviarf(fyd_s, "CAPACIDADE registros=%llu capacidade=%llu arquivo_bytes=%llu blob_bytes=%llu examinados=%llu\n",
                (unsigned long long)fyd_info.fyd_registros,
                (unsigned long long)fyd_info.fyd_capacidade,
                (unsigned long long)fyd_info.fyd_arquivo_bytes,
                (unsigned long long)fyd_info.fyd_blob_bytes,
                (unsigned long long)fyd_info.fyd_examinados);
    fyd_enviarf(fyd_s, "OK %ld\n", fyd_ctx.fyd_total);
}

static void fyd_enviar_linhas_tabela(fyd_socket_t fyd_s, const char *fyd_banco,
                                     const char *fyd_tabela, const char *fyd_filtro) {
    fyd_enviar_linhas_tabela_paginado(fyd_s, fyd_banco, fyd_tabela, fyd_filtro, 0, 1000);
}

static int fyd_criar_banco(const char *fyd_banco, char *fyd_erro, size_t fyd_tam) {
    if (!fyd_nome_valido(fyd_banco)) { snprintf(fyd_erro, fyd_tam, "nome de banco invalido: use letras minusculas, numeros, _ ou -"); return 0; }
    if (fyd_banco_existe(fyd_banco)) { snprintf(fyd_erro, fyd_tam, "banco ja existe"); return 0; }
    char fyd_registro[256];
    snprintf(fyd_registro, sizeof fyd_registro, "BANCO|%s|fase2", fyd_banco);
    int fyd_idx = fyd_catalogo_inserir(fyd_registro);
    char fyd_op[96];
    snprintf(fyd_op, sizeof fyd_op, "BANCO_CRIAR:%s", fyd_banco);
    fyd_auditar(fyd_op, fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
    if (fyd_idx < 0) { snprintf(fyd_erro, fyd_tam, "nao gravou no catalogo"); return 0; }
    return 1;
}

static int fyd_criar_tabela_cap(const char *fyd_banco, const char *fyd_tabela,
                                const char *fyd_spec, unsigned long long fyd_capacidade,
                                char *fyd_erro, size_t fyd_tam) {
    if (!fyd_banco_existe(fyd_banco)) { snprintf(fyd_erro, fyd_tam, "banco nao encontrado"); return 0; }
    if (!fyd_nome_valido(fyd_tabela)) { snprintf(fyd_erro, fyd_tam, "nome de tabela invalido"); return 0; }
    char fyd_existente[512];
    if (fyd_obter_tabela(fyd_banco, fyd_tabela, fyd_existente, sizeof fyd_existente)) {
        snprintf(fyd_erro, fyd_tam, "tabela ja existe"); return 0;
    }
    FydColuna fyd_colunas[FYD_MAX_COLUNAS];
    if (fyd_parse_colunas(fyd_spec, fyd_colunas) < 0) {
        snprintf(fyd_erro, fyd_tam, "colunas invalidas: use nome:tipo ou nome:tipo:pk, tipos inteiro decimal texto data logico");
        return 0;
    }
    if (fyd_capacidade == 0) fyd_capacidade = FYD_CAP_CAPACIDADE_PADRAO;
    if (fyd_capacidade > FYD_CAP_CAPACIDADE_MAXIMA) {
        snprintf(fyd_erro, fyd_tam, "capacidade acima do teto desta fase (%llu registros)",
                 (unsigned long long)FYD_CAP_CAPACIDADE_MAXIMA);
        return 0;
    }
    char fyd_registro_cap[256];
    snprintf(fyd_registro_cap, sizeof fyd_registro_cap, "CAPACIDADE|%s|%s|%llu",
             fyd_banco, fyd_tabela, fyd_capacidade);
    if (fyd_catalogo_inserir(fyd_registro_cap) < 0) {
        snprintf(fyd_erro, fyd_tam, "nao gravou capacidade no catalogo"); return 0;
    }
    if (!fyd_cap_tabela(fyd_banco, fyd_tabela, fyd_spec)) {
        snprintf(fyd_erro, fyd_tam, "nao criou arquivo da tabela"); return 0;
    }
    char fyd_registro[1024];
    snprintf(fyd_registro, sizeof fyd_registro, "TABELA|%s|%s|%s", fyd_banco, fyd_tabela, fyd_spec);
    int fyd_idx = fyd_catalogo_inserir(fyd_registro);
    char fyd_op[128];
    snprintf(fyd_op, sizeof fyd_op, "TABELA_CRIAR:%s.%s", fyd_banco, fyd_tabela);
    fyd_auditar(fyd_op, fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
    if (fyd_idx < 0) { snprintf(fyd_erro, fyd_tam, "nao gravou no catalogo"); return 0; }
    return 1;
}

static int fyd_criar_tabela(const char *fyd_banco, const char *fyd_tabela,
                            const char *fyd_spec, char *fyd_erro, size_t fyd_tam) {
    return fyd_criar_tabela_cap(fyd_banco, fyd_tabela, fyd_spec, 0, fyd_erro, fyd_tam);
}

static int fyd_criar_view(const char *fyd_banco, const char *fyd_view,
                          const char *fyd_tabela, const char *fyd_filtro,
                          char *fyd_erro, size_t fyd_tam) {
    if (!fyd_nome_valido(fyd_view)) { snprintf(fyd_erro, fyd_tam, "nome de view invalido"); return 0; }
    char fyd_spec[512];
    if (!fyd_obter_tabela(fyd_banco, fyd_tabela, fyd_spec, sizeof fyd_spec)) {
        snprintf(fyd_erro, fyd_tam, "tabela de origem nao encontrada"); return 0;
    }
    char fyd_tabela_existente[64], fyd_filtro_existente[512];
    if (fyd_obter_view(fyd_banco, fyd_view, fyd_tabela_existente, sizeof fyd_tabela_existente,
                       fyd_filtro_existente, sizeof fyd_filtro_existente)) {
        snprintf(fyd_erro, fyd_tam, "view ja existe"); return 0;
    }
    if (strcmp(fyd_filtro, "TODOS") != 0) {
        FydColuna fyd_colunas[FYD_MAX_COLUNAS];
        int fyd_qtd = fyd_parse_colunas(fyd_spec, fyd_colunas);
        /* valida campo do filtro sem depender de linha existente */
        char fyd_campo[64] = "";
        const char *fyd_sep = strchr(fyd_filtro, '=');
        if (!fyd_sep) fyd_sep = strchr(fyd_filtro, '~');
        if (!fyd_sep || (size_t)(fyd_sep - fyd_filtro) >= sizeof fyd_campo) {
            snprintf(fyd_erro, fyd_tam, "filtro invalido: use campo=valor, campo~trecho ou TODOS"); return 0;
        }
        memcpy(fyd_campo, fyd_filtro, (size_t)(fyd_sep - fyd_filtro));
        int fyd_achou = 0;
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++)
            if (strcmp(fyd_colunas[fyd_i].fyd_nome, fyd_campo) == 0) fyd_achou = 1;
        if (!fyd_achou) { snprintf(fyd_erro, fyd_tam, "campo do filtro nao existe na tabela"); return 0; }
    }
    char fyd_registro[1024];
    snprintf(fyd_registro, sizeof fyd_registro, "VIEW|%s|%s|%s|%s",
             fyd_banco, fyd_view, fyd_tabela, fyd_filtro);
    int fyd_idx = fyd_catalogo_inserir(fyd_registro);
    char fyd_op[128];
    snprintf(fyd_op, sizeof fyd_op, "VIEW_CRIAR:%s.%s", fyd_banco, fyd_view);
    fyd_auditar(fyd_op, fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
    if (fyd_idx < 0) { snprintf(fyd_erro, fyd_tam, "nao gravou no catalogo"); return 0; }
    return 1;
}

typedef struct { long fyd_total; } FydCtxContar;
static int fyd_visitar_contar(unsigned long long fyd_id, const char *fyd_payload,
                              size_t fyd_tam, void *fyd_ctx_bruto) {
    (void)fyd_id; (void)fyd_payload; (void)fyd_tam;
    ((FydCtxContar *)fyd_ctx_bruto)->fyd_total++;
    return 0;
}

static long long fyd_inserir_registro_tabela(const char *fyd_banco, const char *fyd_tabela,
                                             const char *fyd_linha_codificada,
                                             char *fyd_erro, size_t fyd_tam) {
    char fyd_spec[512];
    if (!fyd_obter_tabela(fyd_banco, fyd_tabela, fyd_spec, sizeof fyd_spec)) {
        snprintf(fyd_erro, fyd_tam, "tabela nao encontrada"); return -1;
    }
    FydColuna fyd_colunas[FYD_MAX_COLUNAS];
    int fyd_qtd_colunas = fyd_parse_colunas(fyd_spec, fyd_colunas);
    char **fyd_valores = NULL;
    int fyd_qtd = fyd_dividir_valores(fyd_linha_codificada, &fyd_valores);
    if (fyd_qtd != fyd_qtd_colunas) {
        snprintf(fyd_erro, fyd_tam, "quantidade de valores diferente das colunas");
        fyd_liberar_valores(fyd_valores, fyd_qtd > 0 ? fyd_qtd : 0);
        return -1;
    }
    for (int fyd_i = 0; fyd_i < fyd_qtd_colunas; fyd_i++) {
        if (!fyd_valor_tipo_ok(fyd_colunas[fyd_i].fyd_tipo, fyd_valores[fyd_i])) {
            snprintf(fyd_erro, fyd_tam, "valor invalido para %s (%s)",
                     fyd_colunas[fyd_i].fyd_nome, fyd_colunas[fyd_i].fyd_tipo);
            fyd_liberar_valores(fyd_valores, fyd_qtd);
            return -1;
        }
        if (fyd_colunas[fyd_i].fyd_pk && !*fyd_valores[fyd_i]) {
            snprintf(fyd_erro, fyd_tam, "chave primaria %s nao pode ficar vazia", fyd_colunas[fyd_i].fyd_nome);
            fyd_liberar_valores(fyd_valores, fyd_qtd);
            return -1;
        }
        /* senha em tabela de usuários nunca entra em texto puro */
        if ((strcmp(fyd_colunas[fyd_i].fyd_nome, "senha") == 0 ||
             strcmp(fyd_colunas[fyd_i].fyd_nome, "password") == 0) &&
            *fyd_valores[fyd_i] && !fyd_senha_formato_hash(fyd_valores[fyd_i])) {
            char fyd_hash[FYD_SENHA_TAM_GUARDADA];
            if (fyd_senha_gerar(fyd_valores[fyd_i], fyd_hash, sizeof fyd_hash) != 0) {
                snprintf(fyd_erro, fyd_tam, "nao gerou hash da senha");
                fyd_liberar_valores(fyd_valores, fyd_qtd);
                return -1;
            }
            free(fyd_valores[fyd_i]);
            fyd_valores[fyd_i] = (char *)malloc(strlen(fyd_hash) + 1);
            if (!fyd_valores[fyd_i]) { fyd_liberar_valores(fyd_valores, fyd_qtd); return -1; }
            strcpy(fyd_valores[fyd_i], fyd_hash);
        }
    }
    if (strcmp(fyd_banco, "principal") == 0 && strcmp(fyd_tabela, "registros") == 0) {
        char fyd_registro[512];
        memset(fyd_registro, 0, sizeof fyd_registro);
        snprintf(fyd_registro, (size_t)fyd_tam_registro, "%s", fyd_valores[0]);
        fyd_liberar_valores(fyd_valores, fyd_qtd);
        if (fyd_journal_iniciar(fyd_caminho_banco) != 0) { snprintf(fyd_erro, fyd_tam, "journal"); return -1; }
        int fyd_idx = fydb_inserir(fyd_fd_banco, fyd_registro);
        if (fyd_idx >= 0) fyd_journal_concluir(fyd_caminho_banco);
        else fyd_journal_recuperar(fyd_caminho_banco);
        fyd_auditar("REGISTRO_INSERIR:principal.registros", fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
        return fyd_idx;
    }
    FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_banco, fyd_tabela, fyd_spec);
    if (!fyd_cap) {
        snprintf(fyd_erro, fyd_tam, "nao abriu tabela");
        fyd_liberar_valores(fyd_valores, fyd_qtd);
        return -1;
    }
    /* chave primária única pelo índice, sem varrer a tabela */
    for (int fyd_c = 0; fyd_c < fyd_qtd_colunas; fyd_c++) if (fyd_colunas[fyd_c].fyd_pk) {
        FydCtxContar fyd_ctx = {0};
        fyd_cap_buscar_campo(fyd_cap, fyd_c, fyd_valores[fyd_c],
                             (FydCapVisitar)fyd_visitar_contar, &fyd_ctx);
        if (fyd_ctx.fyd_total > 0) {
            snprintf(fyd_erro, fyd_tam, "chave primaria duplicada em %s", fyd_colunas[fyd_c].fyd_nome);
            fyd_liberar_valores(fyd_valores, fyd_qtd);
            return -1;
        }
    }
    char *fyd_payload = fyd_juntar_valores(fyd_valores, fyd_qtd);
    fyd_liberar_valores(fyd_valores, fyd_qtd);
    if (!fyd_payload) { snprintf(fyd_erro, fyd_tam, "sem memoria"); return -1; }
    if (strlen(fyd_payload) > FYD_CAP_MAX_REGISTRO_BYTES) {
        snprintf(fyd_erro, fyd_tam,
                 "registro maior que o limite de 1 MiB codificado; use blob para arquivo grande");
        free(fyd_payload);
        return -1;
    }
    uint64_t fyd_id = 0;
    int fyd_r = fyd_cap_inserir(fyd_cap, fyd_payload, &fyd_id);
    free(fyd_payload);
    char fyd_op[128];
    snprintf(fyd_op, sizeof fyd_op, "REGISTRO_INSERIR:%s.%s", fyd_banco, fyd_tabela);
    fyd_auditar(fyd_op, (long)fyd_id, fyd_r);
    if (fyd_r == FYD_CAP_CHEIO)
        snprintf(fyd_erro, fyd_tam, "tabela cheia na capacidade escolhida; aumente a capacidade");
    else if (fyd_r != FYD_CAP_OK)
        snprintf(fyd_erro, fyd_tam, "erro %d ao inserir", fyd_r);
    return fyd_r == FYD_CAP_OK ? (long long)fyd_id : -1;
}

/* ── Usuários do FydelisTechOS (login e senha no FYDB) ─────────────────
 * Tabela interna fydb_dados/sistema__usuarios.fydb, formato de capacidade.
 * Colunas internas: login|uid|gid|papel|hash|tentativas|bloqueado_ate|
 * trocar_senha|criado_em. Senha só como PBKDF2-HMAC-SHA256 com salt.
 * Hash nunca aparece em listagem, log ou auditoria. Papel admin tem
 * uid 0 (ligado ao fydperm); usuário comum recebe uid a partir de 1000. */
static FydTabelaCap *fyd_usuarios = NULL;
#define FYD_MAX_TENTATIVAS_LOGIN 5
#define FYD_BLOQUEIO_SEGUNDOS 300

static FydTabelaCap *fyd_abrir_usuarios(void) {
    if (fyd_usuarios) return fyd_usuarios;
    char fyd_caminho[1300];
    snprintf(fyd_caminho, sizeof fyd_caminho, "%s/sistema__usuarios.fydb", fyd_dir_dados);
    char fyd_erro[256] = "";
    if (fyd_cap_abrir(fyd_caminho, 100000, NULL, NULL, &fyd_usuarios,
                      fyd_erro, sizeof fyd_erro) != FYD_CAP_OK) {
        fprintf(stderr, "[fydb] usuarios: %s\n", fyd_erro);
        return NULL;
    }
    return fyd_usuarios;
}

typedef struct {
    unsigned long long fyd_id;
    char fyd_login[64];
    long fyd_uid;
    long fyd_gid;
    char fyd_papel[16];
    char fyd_hash[FYD_SENHA_TAM_GUARDADA];
    long fyd_tentativas;
    long long fyd_bloqueado_ate;
    int fyd_trocar_senha;
    long long fyd_criado_em;
    int fyd_existe;
} FydUsuario;

typedef struct { FydUsuario *fyd_usuario; } FydCtxUsuario;
static int fyd_visitar_usuario(unsigned long long fyd_id, const char *fyd_payload,
                               size_t fyd_tam, void *fyd_ctx_bruto) {
    (void)fyd_tam;
    FydCtxUsuario *fyd_ctx = (FydCtxUsuario *)fyd_ctx_bruto;
    char **fyd_v = NULL;
    int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_v);
    if (fyd_qtd >= 9) {
        FydUsuario *fyd_u = fyd_ctx->fyd_usuario;
        memset(fyd_u, 0, sizeof *fyd_u);
        fyd_u->fyd_id = fyd_id;
        snprintf(fyd_u->fyd_login, sizeof fyd_u->fyd_login, "%s", fyd_v[0]);
        fyd_u->fyd_uid = atol(fyd_v[1]);
        fyd_u->fyd_gid = atol(fyd_v[2]);
        snprintf(fyd_u->fyd_papel, sizeof fyd_u->fyd_papel, "%s", fyd_v[3]);
        snprintf(fyd_u->fyd_hash, sizeof fyd_u->fyd_hash, "%s", fyd_v[4]);
        fyd_u->fyd_tentativas = atol(fyd_v[5]);
        fyd_u->fyd_bloqueado_ate = atoll(fyd_v[6]);
        fyd_u->fyd_trocar_senha = atoi(fyd_v[7]);
        fyd_u->fyd_criado_em = atoll(fyd_v[8]);
        fyd_u->fyd_existe = 1;
    }
    fyd_liberar_valores(fyd_v, fyd_qtd > 0 ? fyd_qtd : 0);
    return 1;
}

static int fyd_buscar_usuario(const char *fyd_login, FydUsuario *fyd_usuario) {
    FydTabelaCap *fyd_cap = fyd_abrir_usuarios();
    if (!fyd_cap) return 0;
    memset(fyd_usuario, 0, sizeof *fyd_usuario);
    FydCtxUsuario fyd_ctx = {fyd_usuario};
    fyd_cap_buscar_campo(fyd_cap, 0, fyd_login, (FydCapVisitar)fyd_visitar_usuario, &fyd_ctx);
    return fyd_usuario->fyd_existe;
}

static long fyd_contar_usuarios(void) {
    FydTabelaCap *fyd_cap = fyd_abrir_usuarios();
    if (!fyd_cap) return 0;
    FydCapInfo fyd_info;
    fyd_cap_info(fyd_cap, &fyd_info);
    return (long)fyd_info.fyd_registros;
}

typedef struct { long fyd_maior_uid; } FydCtxUid;
static int fyd_visitar_uid(unsigned long long fyd_id, const char *fyd_payload,
                           size_t fyd_tam, void *fyd_ctx_bruto) {
    (void)fyd_id; (void)fyd_tam;
    char **fyd_v = NULL;
    int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_v);
    if (fyd_qtd >= 2) {
        long fyd_uid = atol(fyd_v[1]);
        FydCtxUid *fyd_ctx = (FydCtxUid *)fyd_ctx_bruto;
        if (fyd_uid > fyd_ctx->fyd_maior_uid) fyd_ctx->fyd_maior_uid = fyd_uid;
    }
    fyd_liberar_valores(fyd_v, fyd_qtd > 0 ? fyd_qtd : 0);
    return 0;
}

static int fyd_salvar_usuario(FydUsuario *fyd_u, int fyd_novo) {
    FydTabelaCap *fyd_cap = fyd_abrir_usuarios();
    if (!fyd_cap) return -1;
    char fyd_uid[32], fyd_gid[32], fyd_tent[32], fyd_bloq[32], fyd_trocar[8], fyd_criado[32];
    snprintf(fyd_uid, sizeof fyd_uid, "%ld", fyd_u->fyd_uid);
    snprintf(fyd_gid, sizeof fyd_gid, "%ld", fyd_u->fyd_gid);
    snprintf(fyd_tent, sizeof fyd_tent, "%ld", fyd_u->fyd_tentativas);
    snprintf(fyd_bloq, sizeof fyd_bloq, "%lld", fyd_u->fyd_bloqueado_ate);
    snprintf(fyd_trocar, sizeof fyd_trocar, "%d", fyd_u->fyd_trocar_senha);
    snprintf(fyd_criado, sizeof fyd_criado, "%lld", fyd_u->fyd_criado_em);
    char *fyd_valores[9] = {fyd_u->fyd_login, fyd_uid, fyd_gid, fyd_u->fyd_papel,
                            fyd_u->fyd_hash, fyd_tent, fyd_bloq, fyd_trocar, fyd_criado};
    char *fyd_payload = fyd_juntar_valores(fyd_valores, 9);
    if (!fyd_payload) return -1;
    int fyd_r;
    if (fyd_novo) {
        uint64_t fyd_id = 0;
        fyd_r = fyd_cap_inserir(fyd_cap, fyd_payload, &fyd_id);
        fyd_u->fyd_id = fyd_id;
    } else {
        fyd_r = fyd_cap_atualizar(fyd_cap, fyd_u->fyd_id, fyd_payload);
    }
    free(fyd_payload);
    return fyd_r == FYD_CAP_OK ? 0 : -1;
}

static int fyd_criar_usuario_hash(const char *fyd_login, const char *fyd_hash,
                                  const char *fyd_papel, long fyd_uid_forcado,
                                  int fyd_trocar_senha, char *fyd_erro, size_t fyd_tam) {
    if (!fyd_nome_valido(fyd_login)) {
        snprintf(fyd_erro, fyd_tam, "login invalido: use letras minusculas, numeros, _ ou -");
        return 0;
    }
    if (strcmp(fyd_papel, "admin") != 0 && strcmp(fyd_papel, "usuario") != 0) {
        snprintf(fyd_erro, fyd_tam, "papel invalido: use admin ou usuario");
        return 0;
    }
    FydUsuario fyd_existente;
    if (fyd_buscar_usuario(fyd_login, &fyd_existente)) {
        snprintf(fyd_erro, fyd_tam, "usuario ja existe");
        return 0;
    }
    FydUsuario fyd_u;
    memset(&fyd_u, 0, sizeof fyd_u);
    snprintf(fyd_u.fyd_login, sizeof fyd_u.fyd_login, "%s", fyd_login);
    snprintf(fyd_u.fyd_papel, sizeof fyd_u.fyd_papel, "%s", fyd_papel);
    snprintf(fyd_u.fyd_hash, sizeof fyd_u.fyd_hash, "%s", fyd_hash);
    if (fyd_uid_forcado > 0) {
        fyd_u.fyd_uid = fyd_uid_forcado;
    } else if (strcmp(fyd_papel, "admin") == 0) {
        fyd_u.fyd_uid = 0;
    } else {
        FydCtxUid fyd_ctx = {999};
        FydTabelaCap *fyd_cap = fyd_abrir_usuarios();
        if (fyd_cap) fyd_cap_iterar(fyd_cap, (FydCapVisitar)fyd_visitar_uid, &fyd_ctx);
        fyd_u.fyd_uid = fyd_ctx.fyd_maior_uid + 1;
        if (fyd_u.fyd_uid < 1000) fyd_u.fyd_uid = 1000;
    }
    fyd_u.fyd_gid = fyd_u.fyd_uid;
    fyd_u.fyd_trocar_senha = fyd_trocar_senha;
    fyd_u.fyd_criado_em = (long long)time(NULL);
    if (fyd_salvar_usuario(&fyd_u, 1) != 0) {
        snprintf(fyd_erro, fyd_tam, "nao gravou usuario");
        return 0;
    }
    char fyd_op[128];
    snprintf(fyd_op, sizeof fyd_op, "USUARIO_CRIAR:%s:%s", fyd_login, fyd_papel);
    fyd_auditar(fyd_op, fyd_u.fyd_uid, 0);
    return 1;
}

static int fyd_importar_usuario_migrado(const char *fyd_login, const char *fyd_hash,
                                        long fyd_uid, const char *fyd_papel) {
    FydUsuario fyd_existente;
    if (fyd_buscar_usuario(fyd_login, &fyd_existente)) return 1;
    const char *fyd_papel_ok = (fyd_papel && strcmp(fyd_papel, "admin") == 0) ? "admin" : "usuario";
    char fyd_erro[128] = "";
    int fyd_ok = fyd_criar_usuario_hash(fyd_login, fyd_hash, fyd_papel_ok,
                                        fyd_uid, 1, fyd_erro, sizeof fyd_erro);
    if (fyd_ok) {
        char fyd_op[128];
        snprintf(fyd_op, sizeof fyd_op, "USUARIO_MIGRADO:%s", fyd_login);
        fyd_auditar(fyd_op, fyd_uid, 0);
    }
    return fyd_ok;
}

static int fyd_sessao_admin(FydSessao *fyd_sessao) {
    return fyd_sessao && strcmp(fyd_sessao->fyd_papel, "admin") == 0 && fyd_sessao->fyd_login[0];
}

static int fyd_comeca_com_ci(const char *fyd_texto, const char *fyd_prefixo) {
    while (*fyd_prefixo) {
        if (tolower((unsigned char)*fyd_texto) != tolower((unsigned char)*fyd_prefixo)) return 0;
        fyd_texto++; fyd_prefixo++;
    }
    return 1;
}

static char *fyd_pular_espacos(char *fyd_p) { while (*fyd_p == ' ' || *fyd_p == '\t') fyd_p++; return fyd_p; }

static void fyd_consulta(fyd_socket_t fyd_s, FydSessao *fyd_sessao, char *fyd_texto) {
    char fyd_resposta[4096], fyd_erro[256] = "";
    char *fyd_p = fyd_pular_espacos(fyd_texto);
    size_t fyd_len = strlen(fyd_p);
    while (fyd_len && (fyd_p[fyd_len - 1] == ';' || fyd_p[fyd_len - 1] == ' ')) fyd_p[--fyd_len] = '\0';
    if (fyd_comeca_com_ci(fyd_p, "CREATE DATABASE ")) {
        char fyd_banco[64] = "";
        sscanf(fyd_p + 16, "%63s", fyd_banco);
        if (fyd_criar_banco(fyd_banco, fyd_erro, sizeof fyd_erro)) {
            snprintf(fyd_sessao->fyd_banco_atual, 64, "%s", fyd_banco);
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK banco %s criado e aberto\n", fyd_banco);
        } else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %s\n", fyd_erro);
        fyd_enviar(fyd_s, fyd_resposta);
        return;
    }
    if (fyd_comeca_com_ci(fyd_p, "USE ")) {
        char fyd_banco[64] = "";
        sscanf(fyd_p + 4, "%63s", fyd_banco);
        if (fyd_banco_existe(fyd_banco)) {
            snprintf(fyd_sessao->fyd_banco_atual, 64, "%s", fyd_banco);
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK banco atual %s\n", fyd_banco);
        } else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO banco nao encontrado\n");
        fyd_enviar(fyd_s, fyd_resposta);
        return;
    }
    if (!fyd_sessao->fyd_banco_atual[0]) {
        fyd_enviar(fyd_s, "ERRO abra um banco primeiro: USE nome_do_banco\n");
        return;
    }
    if (fyd_comeca_com_ci(fyd_p, "CREATE TABLE ")) {
        char fyd_tabela[64] = "";
        char *fyd_abre = strchr(fyd_p, '(');
        char *fyd_fecha = strrchr(fyd_p, ')');
        sscanf(fyd_p + 13, "%63s", fyd_tabela);
        if (!fyd_abre || !fyd_fecha || fyd_fecha <= fyd_abre) {
            fyd_enviar(fyd_s, "ERRO use CREATE TABLE nome (id inteiro pk, nome texto)\n");
            return;
        }
        *fyd_fecha = '\0';
        char fyd_spec[512] = "";
        char *fyd_save = NULL;
#ifdef _WIN32
        char *fyd_parte = strtok_s(fyd_abre + 1, ",", &fyd_save);
#else
        char *fyd_parte = strtok_r(fyd_abre + 1, ",", &fyd_save);
#endif
        while (fyd_parte) {
            char fyd_col[64] = "", fyd_tipo[16] = "", fyd_extra[16] = "";
            sscanf(fyd_parte, "%63s %15s %15s", fyd_col, fyd_tipo, fyd_extra);
            if (*fyd_spec) strncat(fyd_spec, ",", sizeof fyd_spec - strlen(fyd_spec) - 1);
            strncat(fyd_spec, fyd_col, sizeof fyd_spec - strlen(fyd_spec) - 1);
            strncat(fyd_spec, ":", sizeof fyd_spec - strlen(fyd_spec) - 1);
            strncat(fyd_spec, fyd_tipo, sizeof fyd_spec - strlen(fyd_spec) - 1);
            if (strcmp(fyd_extra, "pk") == 0)
                strncat(fyd_spec, ":pk", sizeof fyd_spec - strlen(fyd_spec) - 1);
#ifdef _WIN32
            fyd_parte = strtok_s(NULL, ",", &fyd_save);
#else
            fyd_parte = strtok_r(NULL, ",", &fyd_save);
#endif
        }
        if (fyd_criar_tabela(fyd_sessao->fyd_banco_atual, fyd_tabela, fyd_spec, fyd_erro, sizeof fyd_erro))
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK tabela %s criada\n", fyd_tabela);
        else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %s\n", fyd_erro);
        fyd_enviar(fyd_s, fyd_resposta);
        return;
    }
    /* SELECT * FROM tabela [WHERE campo = valor] e CREATE VIEW v AS SELECT... */
    char fyd_view[64] = "";
    char *fyd_select = fyd_p;
    if (fyd_comeca_com_ci(fyd_p, "CREATE VIEW ")) {
        char fyd_as[8] = "";
        if (sscanf(fyd_p + 12, "%63s %7s", fyd_view, fyd_as) < 2 || !fyd_comeca_com_ci(fyd_as, "AS")) {
            fyd_enviar(fyd_s, "ERRO use CREATE VIEW nome AS SELECT * FROM tabela WHERE campo = valor\n");
            return;
        }
        fyd_select = strstr(fyd_p, "SELECT");
        if (!fyd_select) fyd_select = strstr(fyd_p, "select");
        if (!fyd_select) { fyd_enviar(fyd_s, "ERRO CREATE VIEW precisa de SELECT\n"); return; }
    }
    if (fyd_comeca_com_ci(fyd_select, "SELECT * FROM ")) {
        char fyd_tabela[64] = "", fyd_campo[64] = "", fyd_op[8] = "", fyd_valor[256] = "";
        char *fyd_resto = fyd_select + 14;
        sscanf(fyd_resto, "%63s", fyd_tabela);
        char fyd_filtro[768] = "TODOS";
        char *fyd_where = strstr(fyd_resto, "WHERE");
        if (!fyd_where) fyd_where = strstr(fyd_resto, "where");
        if (fyd_where) {
            if (sscanf(fyd_where + 5, "%63s %7s %255[^\n]", fyd_campo, fyd_op, fyd_valor) == 3) {
                size_t fyd_vlen = strlen(fyd_valor);
                if (fyd_vlen >= 2 && fyd_valor[0] == '\'' && fyd_valor[fyd_vlen - 1] == '\'') {
                    memmove(fyd_valor, fyd_valor + 1, fyd_vlen - 2);
                    fyd_valor[fyd_vlen - 2] = '\0';
                }
                char fyd_cod[512];
                fyd_codificar(fyd_valor, fyd_cod, sizeof fyd_cod);
                snprintf(fyd_filtro, sizeof fyd_filtro, "%s%s%s", fyd_campo,
                         strcmp(fyd_op, "~") == 0 ? "~" : "=", fyd_cod);
            }
        }
        if (fyd_view[0]) {
            if (fyd_criar_view(fyd_sessao->fyd_banco_atual, fyd_view, fyd_tabela, fyd_filtro,
                               fyd_erro, sizeof fyd_erro))
                snprintf(fyd_resposta, sizeof fyd_resposta, "OK view %s criada\n", fyd_view);
            else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %s\n", fyd_erro);
            fyd_enviar(fyd_s, fyd_resposta);
        } else {
            fyd_enviar_linhas_tabela(fyd_s, fyd_sessao->fyd_banco_atual, fyd_tabela, fyd_filtro);
        }
        return;
    }
    fyd_enviar(fyd_s, "ERRO consulta nao reconhecida. Exemplos: USE banco; CREATE DATABASE banco; CREATE TABLE t (id inteiro pk, nome texto); SELECT * FROM t WHERE nome = 'Adiel'; CREATE VIEW v AS SELECT * FROM t\n");
}


/* ── Base64 para blob pelo protocolo ─────────────────────────────────── */
static char *fyd_base64_codificar(const unsigned char *fyd_dados, size_t fyd_tam) {
    static const char *fyd_alfabeto =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t fyd_saida_tam = ((fyd_tam + 2) / 3) * 4 + 1;
    char *fyd_saida = (char *)malloc(fyd_saida_tam);
    if (!fyd_saida) return NULL;
    size_t fyd_o = 0;
    for (size_t fyd_i = 0; fyd_i < fyd_tam; fyd_i += 3) {
        unsigned int fyd_a = fyd_dados[fyd_i];
        unsigned int fyd_b = fyd_i + 1 < fyd_tam ? fyd_dados[fyd_i + 1] : 0;
        unsigned int fyd_c = fyd_i + 2 < fyd_tam ? fyd_dados[fyd_i + 2] : 0;
        fyd_saida[fyd_o++] = fyd_alfabeto[fyd_a >> 2];
        fyd_saida[fyd_o++] = fyd_alfabeto[((fyd_a & 3) << 4) | (fyd_b >> 4)];
        fyd_saida[fyd_o++] = fyd_i + 1 < fyd_tam ? fyd_alfabeto[((fyd_b & 15) << 2) | (fyd_c >> 6)] : '=';
        fyd_saida[fyd_o++] = fyd_i + 2 < fyd_tam ? fyd_alfabeto[fyd_c & 63] : '=';
    }
    fyd_saida[fyd_o] = '\0';
    return fyd_saida;
}

static int fyd_base64_valor(char fyd_c) {
    if (fyd_c >= 'A' && fyd_c <= 'Z') return fyd_c - 'A';
    if (fyd_c >= 'a' && fyd_c <= 'z') return fyd_c - 'a' + 26;
    if (fyd_c >= '0' && fyd_c <= '9') return fyd_c - '0' + 52;
    if (fyd_c == '+') return 62;
    if (fyd_c == '/') return 63;
    return -1;
}

static unsigned char *fyd_base64_decodificar(const char *fyd_texto, size_t *fyd_tam) {
    size_t fyd_len = strlen(fyd_texto);
    if (fyd_len % 4 != 0) return NULL;
    size_t fyd_saida_tam = (fyd_len / 4) * 3;
    unsigned char *fyd_saida = (unsigned char *)malloc(fyd_saida_tam ? fyd_saida_tam : 1);
    if (!fyd_saida) return NULL;
    size_t fyd_o = 0;
    for (size_t fyd_i = 0; fyd_i < fyd_len; fyd_i += 4) {
        int fyd_v[4];
        for (int fyd_j = 0; fyd_j < 4; fyd_j++) {
            if (fyd_texto[fyd_i + fyd_j] == '=') fyd_v[fyd_j] = -2;
            else {
                fyd_v[fyd_j] = fyd_base64_valor(fyd_texto[fyd_i + fyd_j]);
                if (fyd_v[fyd_j] < 0) { free(fyd_saida); return NULL; }
            }
        }
        if (fyd_v[0] < 0 || fyd_v[1] < 0) { free(fyd_saida); return NULL; }
        fyd_saida[fyd_o++] = (unsigned char)((fyd_v[0] << 2) | (fyd_v[1] >> 4));
        if (fyd_v[2] >= 0) fyd_saida[fyd_o++] = (unsigned char)(((fyd_v[1] & 15) << 4) | (fyd_v[2] >> 2));
        if (fyd_v[3] >= 0) fyd_saida[fyd_o++] = (unsigned char)(((fyd_v[2] & 3) << 6) | fyd_v[3]);
    }
    *fyd_tam = fyd_o;
    return fyd_saida;
}

static void fyd_caminho_backup(const char *fyd_banco, const char *fyd_tabela,
                               const char *fyd_nome, char *fyd_saida, size_t fyd_tam) {
    char fyd_dir[1300];
    snprintf(fyd_dir, sizeof fyd_dir, "%s/backups", fyd_dir_dados);
#ifdef _WIN32
    _mkdir(fyd_dir);
#else
    mkdir(fyd_dir, 0700);
#endif
    snprintf(fyd_saida, fyd_tam, "%s/%s__%s__%s", fyd_dir, fyd_banco, fyd_tabela, fyd_nome);
}

typedef struct { fyd_socket_t fyd_s; long fyd_total; } FydCtxListarUsuarios;
static int fyd_visitar_listar_usuario(unsigned long long fyd_id, const char *fyd_payload,
                                      size_t fyd_tam, void *fyd_ctx_bruto) {
    (void)fyd_id; (void)fyd_tam;
    FydCtxListarUsuarios *fyd_ctx = (FydCtxListarUsuarios *)fyd_ctx_bruto;
    char **fyd_v = NULL;
    int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_v);
    if (fyd_qtd >= 9) {
        long long fyd_agora = (long long)time(NULL);
        long long fyd_bloq = atoll(fyd_v[6]);
        /* hash nunca sai: só a máscara */
        fyd_enviarf(fyd_ctx->fyd_s, "USUARIO %s uid=%s papel=%s senha=******** trocar_senha=%s bloqueado=%d tentativas=%s\n",
                    fyd_v[0], fyd_v[1], fyd_v[3], fyd_v[7],
                    fyd_bloq > fyd_agora ? 1 : 0, fyd_v[5]);
        fyd_ctx->fyd_total++;
    }
    fyd_liberar_valores(fyd_v, fyd_qtd > 0 ? fyd_qtd : 0);
    return 0;
}

typedef struct { fyd_socket_t fyd_s; const char *fyd_termo; long fyd_total; } FydCtxBuscaTrecho;
static int fyd_visitar_busca_trecho(unsigned long long fyd_id, const char *fyd_payload,
                                    size_t fyd_tam, void *fyd_ctx_bruto) {
    (void)fyd_tam;
    FydCtxBuscaTrecho *fyd_ctx = (FydCtxBuscaTrecho *)fyd_ctx_bruto;
    char **fyd_valores = NULL;
    int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_valores);
    int fyd_achou = 0;
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++)
        if (strstr(fyd_valores[fyd_i], fyd_ctx->fyd_termo)) fyd_achou = 1;
    fyd_liberar_valores(fyd_valores, fyd_qtd > 0 ? fyd_qtd : 0);
    if (fyd_achou && fyd_ctx->fyd_total < 1000) {
        fyd_enviarf(fyd_ctx->fyd_s, "REG %llu %s\n", fyd_id, fyd_payload);
        fyd_ctx->fyd_total++;
    }
    return 0;
}

/* Executa um comando (já sem \r\n). Retorna 0 para encerrar a sessão. */
static int fyd_executar(fyd_socket_t fyd_s, FydSessao *fyd_sessao, char *fyd_linha) {
    char fyd_resposta[4096];
    char *fyd_arg = strchr(fyd_linha, ' ');
    if (fyd_arg) { *fyd_arg = '\0'; fyd_arg++; while (*fyd_arg == ' ') fyd_arg++; }
    for (char *fyd_p = fyd_linha; *fyd_p; fyd_p++) *fyd_p = (char)toupper((unsigned char)*fyd_p);

    FYD_TRAVAR();
    fydb_definir_credenciais(0, 0);
    if (strcmp(fyd_linha, "PING") == 0) {
        fyd_enviar(fyd_s, "OK PONG FYDB 4 fase=3 workbench=3.0\n");
    } else if (strcmp(fyd_linha, "INFO") == 0) {
        snprintf(fyd_resposta, sizeof fyd_resposta,
                 "OK FYDB v4 fase=3 workbench=3.0 tam_registro=%d registros=%d capacidade=%d arquivo=%s banco_atual=%s\n",
                 fyd_tam_registro, fydb_contar(fyd_fd_banco),
                 fydb_capacidade(fyd_fd_banco), fyd_caminho_banco, fyd_sessao->fyd_banco_atual[0] ? fyd_sessao->fyd_banco_atual : "-");
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "CONTAR") == 0) {
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fydb_contar(fyd_fd_banco));
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "INSERIR") == 0 && fyd_arg && *fyd_arg) {
        char fyd_registro[512];
        memset(fyd_registro, 0, sizeof fyd_registro);
        snprintf(fyd_registro, (size_t)fyd_tam_registro, "%s", fyd_arg);
        if (fyd_journal_iniciar(fyd_caminho_banco) != 0) {
            fyd_enviar(fyd_s, "ERRO journal\n");
        } else {
            int fyd_idx = fydb_inserir(fyd_fd_banco, fyd_registro);
            fyd_auditar("INSERIR", fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
            if (fyd_idx >= 0) {
                fyd_journal_concluir(fyd_caminho_banco);
                snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fyd_idx);
            } else {
                fyd_journal_recuperar(fyd_caminho_banco);
                snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %d\n", fyd_idx);
            }
            fyd_enviar(fyd_s, fyd_resposta);
        }
    } else if (strcmp(fyd_linha, "LER") == 0 && fyd_arg) {
        char fyd_registro[513];
        memset(fyd_registro, 0, sizeof fyd_registro);
        int fyd_r = fydb_ler(fyd_fd_banco, atol(fyd_arg), fyd_registro);
        if (fyd_r == FYDB_OK) {
            fyd_registro[fyd_tam_registro] = '\0';
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK %s\n", fyd_registro);
        } else {
            snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %d\n", fyd_r);
        }
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "BUSCAR") == 0 && fyd_arg && *fyd_arg) {
        int fyd_idx = fydb_buscar(fyd_fd_banco, fyd_arg, 0, strlen(fyd_arg));
        fyd_auditar("BUSCAR", fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
        snprintf(fyd_resposta, sizeof fyd_resposta,
                 fyd_idx >= 0 ? "OK %d\n" : "ERRO %d\n", fyd_idx);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "REMOVER") == 0 && fyd_arg) {
        if (fyd_journal_iniciar(fyd_caminho_banco) != 0) {
            fyd_enviar(fyd_s, "ERRO journal\n");
        } else {
            int fyd_r = fydb_remover(fyd_fd_banco, atol(fyd_arg));
            fyd_auditar("REMOVER", atol(fyd_arg), fyd_r);
            if (fyd_r == FYDB_OK) fyd_journal_concluir(fyd_caminho_banco);
            else fyd_journal_recuperar(fyd_caminho_banco);
            snprintf(fyd_resposta, sizeof fyd_resposta,
                     fyd_r == FYDB_OK ? "OK removido\n" : "ERRO %d\n", fyd_r);
            fyd_enviar(fyd_s, fyd_resposta);
        }
    } else if (strcmp(fyd_linha, "LISTAR") == 0) {
        int fyd_cap = fydb_capacidade(fyd_fd_banco);
        int fyd_qtd = 0;
        for (int fyd_i = 0; fyd_i < fyd_cap; fyd_i++) {
            char fyd_registro[513];
            memset(fyd_registro, 0, sizeof fyd_registro);
            if (fydb_ler(fyd_fd_banco, fyd_i, fyd_registro) == FYDB_OK) {
                fyd_registro[fyd_tam_registro] = '\0';
                snprintf(fyd_resposta, sizeof fyd_resposta, "REG %d %s\n", fyd_i, fyd_registro);
                fyd_enviar(fyd_s, fyd_resposta);
                fyd_qtd++;
            }
        }
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fyd_qtd);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "AUDITORIA") == 0) {
        int fyd_quer = fyd_arg ? atoi(fyd_arg) : 50;
        if (fyd_quer < 1) fyd_quer = 50;
        int fyd_cap = fydb_capacidade(fyd_fd_auditoria);
        int fyd_total = fydb_contar(fyd_fd_auditoria);
        int fyd_mostrados = 0;
        /* últimos N: varre de trás para frente coletando índices ocupados */
        int fyd_indices[512];
        int fyd_coletados = 0;
        for (int fyd_i = fyd_cap - 1; fyd_i >= 0 && fyd_coletados < fyd_quer && fyd_coletados < 512; fyd_i--) {
            char fyd_registro[FYD_TAM_AUDITORIA + 1];
            memset(fyd_registro, 0, sizeof fyd_registro);
            if (fydb_ler(fyd_fd_auditoria, fyd_i, fyd_registro) == FYDB_OK)
                fyd_indices[fyd_coletados++] = fyd_i;
        }
        for (int fyd_k = fyd_coletados - 1; fyd_k >= 0; fyd_k--) {
            char fyd_registro[FYD_TAM_AUDITORIA + 1];
            memset(fyd_registro, 0, sizeof fyd_registro);
            if (fydb_ler(fyd_fd_auditoria, fyd_indices[fyd_k], fyd_registro) == FYDB_OK) {
                snprintf(fyd_resposta, sizeof fyd_resposta, "REG %d %s\n",
                         fyd_indices[fyd_k], fyd_registro);
                fyd_enviar(fyd_s, fyd_resposta);
                fyd_mostrados++;
            }
        }
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d de %d\n", fyd_mostrados, fyd_total);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "CVE_INSERIR") == 0 && fyd_arg && *fyd_arg) {
        /* formato: CVE-AAAA-NNNN|severidade|cvss|produto|status|data */
        char fyd_registro[FYD_TAM_CVE];
        memset(fyd_registro, 0, sizeof fyd_registro);
        snprintf(fyd_registro, sizeof fyd_registro, "%s", fyd_arg);
        int fyd_idx = fydb_inserir(fyd_fd_cve, fyd_registro);
        fyd_auditar("CVE_INSERIR", fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
        snprintf(fyd_resposta, sizeof fyd_resposta,
                 fyd_idx >= 0 ? "OK %d\n" : "ERRO %d\n", fyd_idx);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "CVE_BUSCAR") == 0 && fyd_arg && *fyd_arg) {
        int fyd_idx = fydb_buscar(fyd_fd_cve, fyd_arg, 0, strlen(fyd_arg));
        fyd_auditar("CVE_BUSCAR", fyd_idx, fyd_idx >= 0 ? 0 : fyd_idx);
        if (fyd_idx >= 0) {
            char fyd_registro[FYD_TAM_CVE + 1];
            memset(fyd_registro, 0, sizeof fyd_registro);
            fydb_ler(fyd_fd_cve, fyd_idx, fyd_registro);
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d %s\n", fyd_idx, fyd_registro);
        } else {
            snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %d\n", fyd_idx);
        }
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "CVE_LISTAR") == 0) {
        int fyd_cap = fydb_capacidade(fyd_fd_cve);
        int fyd_qtd = 0;
        for (int fyd_i = 0; fyd_i < fyd_cap; fyd_i++) {
            char fyd_registro[FYD_TAM_CVE + 1];
            memset(fyd_registro, 0, sizeof fyd_registro);
            if (fydb_ler(fyd_fd_cve, fyd_i, fyd_registro) == FYDB_OK) {
                snprintf(fyd_resposta, sizeof fyd_resposta, "REG %d %s\n", fyd_i, fyd_registro);
                fyd_enviar(fyd_s, fyd_resposta);
                fyd_qtd++;
            }
        }
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fyd_qtd);
        fyd_enviar(fyd_s, fyd_resposta);

    } else if (strcmp(fyd_linha, "CONECTAR") == 0) {
        char fyd_op[128];
        snprintf(fyd_op, sizeof fyd_op, "CONEXAO:%s", fyd_arg && *fyd_arg ? fyd_arg : "workbench");
        fyd_auditar(fyd_op, -1, 0);
        fyd_enviar(fyd_s, "OK conectado FYDB 4 fase=3 workbench=3.0\n");
    } else if (strcmp(fyd_linha, "DESCONECTAR") == 0) {
        fyd_auditar("DESCONEXAO", -1, 0);
        fyd_enviar(fyd_s, "OK desconectado\n");
        FYD_DESTRAVAR();
        return 0;
    } else if (strcmp(fyd_linha, "BANCOS_LISTAR") == 0 || strcmp(fyd_linha, "CATALOGO") == 0) {
        static char fyd_registros[256][513];
        int fyd_qtd = fyd_catalogo_registros(fyd_registros, NULL, 256);
        int fyd_total = 0;
        fyd_enviar(fyd_s, "BANCO principal legado=1\n"); fyd_total++;
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
            if (strncmp(fyd_registros[fyd_i], "BANCO|", 6) == 0) {
                char fyd_nome[64] = "";
                sscanf(fyd_registros[fyd_i] + 6, "%63[^|]", fyd_nome);
                snprintf(fyd_resposta, sizeof fyd_resposta, "BANCO %s\n", fyd_nome);
                fyd_enviar(fyd_s, fyd_resposta); fyd_total++;
            }
        }
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fyd_total);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "BANCO_CRIAR") == 0 && fyd_arg) {
        char fyd_erro[256] = "";
        if (fyd_criar_banco(fyd_arg, fyd_erro, sizeof fyd_erro)) {
            snprintf(fyd_sessao->fyd_banco_atual, 64, "%s", fyd_arg);
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK banco %s criado e aberto\n", fyd_arg);
        } else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %s\n", fyd_erro);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "BANCO_ABRIR") == 0 && fyd_arg) {
        if (fyd_banco_existe(fyd_arg)) {
            snprintf(fyd_sessao->fyd_banco_atual, 64, "%s", fyd_arg);
            char fyd_op[96]; snprintf(fyd_op, sizeof fyd_op, "BANCO_ABRIR:%s", fyd_arg);
            fyd_auditar(fyd_op, -1, 0);
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK banco atual %s\n", fyd_arg);
        } else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO banco nao encontrado\n");
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "TABELAS_LISTAR") == 0 && fyd_arg) {
        static char fyd_registros[256][513];
        int fyd_qtd = fyd_catalogo_registros(fyd_registros, NULL, 256);
        int fyd_total = 0;
        if (strcmp(fyd_arg, "principal") == 0) {
            fyd_enviar(fyd_s, "TABELA registros registro:texto\n"); fyd_total++;
        }
        char fyd_prefixo[96];
        snprintf(fyd_prefixo, sizeof fyd_prefixo, "TABELA|%s|", fyd_arg);
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
            if (strncmp(fyd_registros[fyd_i], fyd_prefixo, strlen(fyd_prefixo)) == 0) {
                char *fyd_resto = fyd_registros[fyd_i] + strlen(fyd_prefixo);
                char *fyd_sep = strchr(fyd_resto, '|');
                if (fyd_sep) {
                    *fyd_sep = '\0';
                    FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_arg, fyd_resto, fyd_sep + 1);
                    FydCapInfo fyd_info;
                    memset(&fyd_info, 0, sizeof fyd_info);
                    if (fyd_cap) fyd_cap_info(fyd_cap, &fyd_info);
                    fyd_enviarf(fyd_s, "TABELA %s %s registros=%llu capacidade=%llu arquivo_bytes=%llu blob_bytes=%llu\n",
                                fyd_resto, fyd_sep + 1,
                                (unsigned long long)fyd_info.fyd_registros,
                                (unsigned long long)fyd_info.fyd_capacidade,
                                (unsigned long long)fyd_info.fyd_arquivo_bytes,
                                (unsigned long long)fyd_info.fyd_blob_bytes);
                    fyd_total++;
                }
            }
        }
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fyd_total);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "TABELA_CRIAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_erro[256] = "";
        unsigned long long fyd_capacidade = fyd_qtd_args >= 4 ? strtoull(fyd_args[3], NULL, 10) : 0;
        if (fyd_qtd_args >= 3 &&
            fyd_criar_tabela_cap(fyd_args[0], fyd_args[1], fyd_args[2], fyd_capacidade,
                                 fyd_erro, sizeof fyd_erro))
            fyd_enviarf(fyd_s, "OK tabela %s.%s criada capacidade=%llu\n", fyd_args[0], fyd_args[1],
                        fyd_capacidade ? fyd_capacidade : (unsigned long long)FYD_CAP_CAPACIDADE_PADRAO);
        else
            fyd_enviarf(fyd_s, "ERRO %s\n", fyd_erro[0] ? fyd_erro :
                        "use TABELA_CRIAR banco tabela id:inteiro:pk,nome:texto [capacidade]");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "TABELA_DESCREVER") == 0 && fyd_arg) {
        char fyd_banco[64] = "", fyd_tabela[64] = "", fyd_spec[512] = "";
        if (sscanf(fyd_arg, "%63s %63s", fyd_banco, fyd_tabela) == 2 &&
            fyd_obter_tabela(fyd_banco, fyd_tabela, fyd_spec, sizeof fyd_spec))
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK %s\n", fyd_spec);
        else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO tabela nao encontrada\n");
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "REGISTRO_INSERIR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_erro[256] = "";
        long long fyd_idx = -1;
        if (fyd_qtd_args >= 3)
            fyd_idx = fyd_inserir_registro_tabela(fyd_args[0], fyd_args[1], fyd_args[2],
                                                  fyd_erro, sizeof fyd_erro);
        if (fyd_idx >= 0) fyd_enviarf(fyd_s, "OK %lld\n", fyd_idx);
        else fyd_enviarf(fyd_s, "ERRO %s\n", fyd_erro[0] ? fyd_erro :
                         "use REGISTRO_INSERIR banco tabela valor1|valor2");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "REGISTRO_LISTAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args >= 2) {
            const char *fyd_filtro = fyd_qtd_args >= 3 ? fyd_args[2] : "TODOS";
            long fyd_desloc = fyd_qtd_args >= 4 ? atol(fyd_args[3]) : 0;
            long fyd_limite = fyd_qtd_args >= 5 ? atol(fyd_args[4]) : 1000;
            fyd_enviar_linhas_tabela_paginado(fyd_s, fyd_args[0], fyd_args[1],
                                              fyd_filtro, fyd_desloc, fyd_limite);
        } else fyd_enviar(fyd_s, "ERRO use REGISTRO_LISTAR banco tabela [filtro] [deslocamento] [limite]\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "REGISTRO_BUSCAR_CAMPO") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args >= 4) {
            char *fyd_filtro = (char *)malloc(strlen(fyd_args[2]) + strlen(fyd_args[3]) + 2);
            if (fyd_filtro) {
                sprintf(fyd_filtro, "%s=%s", fyd_args[2], fyd_args[3]);
                fyd_enviar_linhas_tabela(fyd_s, fyd_args[0], fyd_args[1], fyd_filtro);
                free(fyd_filtro);
            } else fyd_enviar(fyd_s, "ERRO sem memoria\n");
        } else fyd_enviar(fyd_s, "ERRO use REGISTRO_BUSCAR_CAMPO banco tabela campo valor\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "REGISTRO_BUSCAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args < 3) {
            fyd_enviar(fyd_s, "ERRO use REGISTRO_BUSCAR banco tabela termo\n");
        } else {
            char *fyd_termo = (char *)malloc(strlen(fyd_args[2]) + 1);
            fyd_decodificar(fyd_args[2], fyd_termo, strlen(fyd_args[2]) + 1);
            char fyd_spec[512];
            if (!fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
                fyd_enviar(fyd_s, "ERRO tabela nao encontrada\n");
            } else if (strcmp(fyd_args[0], "principal") == 0 && strcmp(fyd_args[1], "registros") == 0) {
                fyd_enviarf(fyd_s, "COLUNAS %s\n", fyd_spec);
                int fyd_total = 0;
                int fyd_cap_legado = fydb_capacidade(fyd_fd_banco);
                for (int fyd_i = 0; fyd_i < fyd_cap_legado; fyd_i++) {
                    char fyd_registro[513];
                    memset(fyd_registro, 0, sizeof fyd_registro);
                    if (fydb_ler(fyd_fd_banco, fyd_i, fyd_registro) != FYDB_OK) continue;
                    fyd_registro[fyd_tam_registro] = '\0';
                    if (!strstr(fyd_registro, fyd_termo)) continue;
                    char fyd_cod[1024];
                    fyd_codificar(fyd_registro, fyd_cod, sizeof fyd_cod);
                    fyd_enviarf(fyd_s, "REG %d %s\n", fyd_i, fyd_cod);
                    fyd_total++;
                }
                fyd_enviarf(fyd_s, "OK %d\n", fyd_total);
            } else {
                /* termo livre: varredura por trecho em qualquer coluna */
                FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
                FydColuna fyd_colunas[FYD_MAX_COLUNAS];
                int fyd_qtd_colunas = fyd_parse_colunas(fyd_spec, fyd_colunas);
                fyd_enviarf(fyd_s, "COLUNAS %s\n", fyd_spec);
                long fyd_total = 0;
                if (fyd_cap) {
                    FydCtxBuscaTrecho fyd_ctx_busca = {fyd_s, fyd_termo, 0};
                    (void)fyd_qtd_colunas;
                    fyd_cap_iterar(fyd_cap, (FydCapVisitar)fyd_visitar_busca_trecho, &fyd_ctx_busca);
                    fyd_total = fyd_ctx_busca.fyd_total;
                }
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "REGISTRO_BUSCAR:%s.%s", fyd_args[0], fyd_args[1]);
                fyd_auditar(fyd_op, fyd_total, 0);
                fyd_enviarf(fyd_s, "OK %ld\n", fyd_total);
            }
            free(fyd_termo);
        }
        free(fyd_args);
    } else if (strcmp(fyd_linha, "REGISTRO_REMOVER") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        int fyd_r = -4;
        long long fyd_indice = -1;
        if (fyd_qtd_args >= 3) {
            fyd_indice = atoll(fyd_args[2]);
            if (strcmp(fyd_args[0], "principal") == 0 && strcmp(fyd_args[1], "registros") == 0) {
                if (fyd_journal_iniciar(fyd_caminho_banco) == 0) {
                    fyd_r = fydb_remover(fyd_fd_banco, (long)fyd_indice);
                    if (fyd_r == FYDB_OK) fyd_journal_concluir(fyd_caminho_banco);
                    else fyd_journal_recuperar(fyd_caminho_banco);
                }
            } else {
                char fyd_spec[512];
                if (fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
                    FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
                    if (fyd_cap) fyd_r = fyd_cap_remover(fyd_cap, (unsigned long long)fyd_indice);
                }
            }
            char fyd_op[128];
            snprintf(fyd_op, sizeof fyd_op, "REGISTRO_REMOVER:%s.%s", fyd_args[0], fyd_args[1]);
            fyd_auditar(fyd_op, (long)fyd_indice, fyd_r);
        }
        if (fyd_r == FYD_CAP_OK) fyd_enviar(fyd_s, "OK removido\n");
        else fyd_enviarf(fyd_s, "ERRO %d\n", fyd_r);
        free(fyd_args);
    } else if (strcmp(fyd_linha, "VIEWS_LISTAR") == 0 && fyd_arg) {
        static char fyd_registros[256][513];
        int fyd_qtd = fyd_catalogo_registros(fyd_registros, NULL, 256);
        int fyd_total = 0;
        char fyd_prefixo[96];
        snprintf(fyd_prefixo, sizeof fyd_prefixo, "VIEW|%s|", fyd_arg);
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
            if (strncmp(fyd_registros[fyd_i], fyd_prefixo, strlen(fyd_prefixo)) == 0) {
                char *fyd_resto = fyd_registros[fyd_i] + strlen(fyd_prefixo);
                char *fyd_sep = strchr(fyd_resto, '|');
                if (fyd_sep) {
                    *fyd_sep = '\0';
                    char *fyd_sep2 = strchr(fyd_sep + 1, '|');
                    if (fyd_sep2) *fyd_sep2 = '\0';
                    snprintf(fyd_resposta, sizeof fyd_resposta, "VIEW %s %s %s\n",
                             fyd_resto, fyd_sep + 1, fyd_sep2 ? fyd_sep2 + 1 : "TODOS");
                    fyd_enviar(fyd_s, fyd_resposta); fyd_total++;
                }
            }
        }
        snprintf(fyd_resposta, sizeof fyd_resposta, "OK %d\n", fyd_total);
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "VIEW_CRIAR") == 0 && fyd_arg) {
        char fyd_banco[64] = "", fyd_view[64] = "", fyd_tabela[64] = "", fyd_filtro[768] = "TODOS", fyd_erro[256] = "";
        if (sscanf(fyd_arg, "%63s %63s %63s %767s", fyd_banco, fyd_view, fyd_tabela, fyd_filtro) >= 3 &&
            fyd_criar_view(fyd_banco, fyd_view, fyd_tabela, fyd_filtro, fyd_erro, sizeof fyd_erro))
            snprintf(fyd_resposta, sizeof fyd_resposta, "OK view %s.%s criada\n", fyd_banco, fyd_view);
        else snprintf(fyd_resposta, sizeof fyd_resposta, "ERRO %s\n", fyd_erro[0] ? fyd_erro : "use VIEW_CRIAR banco view tabela campo=valor");
        fyd_enviar(fyd_s, fyd_resposta);
    } else if (strcmp(fyd_linha, "VIEW_ABRIR") == 0 && fyd_arg) {
        char fyd_banco[64] = "", fyd_view[64] = "", fyd_tabela[64] = "", fyd_filtro[768] = "";
        sscanf(fyd_arg, "%63s %63s", fyd_banco, fyd_view);
        if (fyd_obter_view(fyd_banco, fyd_view, fyd_tabela, sizeof fyd_tabela, fyd_filtro, sizeof fyd_filtro)) {
            char fyd_op[128]; snprintf(fyd_op, sizeof fyd_op, "VIEW_ABRIR:%s.%s", fyd_banco, fyd_view);
            fyd_auditar(fyd_op, -1, 0);
            fyd_enviar_linhas_tabela(fyd_s, fyd_banco, fyd_tabela, fyd_filtro);
        } else fyd_enviar(fyd_s, "ERRO view nao encontrada\n");
    } else if (strcmp(fyd_linha, "CAPACIDADE") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args >= 2) {
            char fyd_spec[512];
            if (strcmp(fyd_args[0], "principal") == 0 && strcmp(fyd_args[1], "registros") == 0) {
                fyd_enviarf(fyd_s, "OK registros=%d capacidade=%d arquivo_bytes=%llu blob_bytes=0 legado=1\n",
                            fydb_contar(fyd_fd_banco), fydb_capacidade(fyd_fd_banco),
                            (unsigned long long)fyd_tamanho_arquivo(fyd_caminho_banco));
            } else if (fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
                FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
                if (fyd_cap) {
                    FydCapInfo fyd_info;
                    fyd_cap_info(fyd_cap, &fyd_info);
                    unsigned long long fyd_livre = fyd_info.fyd_capacidade > fyd_info.fyd_registros
                        ? fyd_info.fyd_capacidade - fyd_info.fyd_registros : 0;
                    double fyd_pct = fyd_info.fyd_capacidade
                        ? 100.0 * (double)fyd_info.fyd_registros / (double)fyd_info.fyd_capacidade : 0;
                    fyd_enviarf(fyd_s, "OK registros=%llu capacidade=%llu livre=%llu percentual=%.2f arquivo_bytes=%llu blob_bytes=%llu\n",
                                (unsigned long long)fyd_info.fyd_registros,
                                (unsigned long long)fyd_info.fyd_capacidade,
                                fyd_livre, fyd_pct,
                                (unsigned long long)fyd_info.fyd_arquivo_bytes,
                                (unsigned long long)fyd_info.fyd_blob_bytes);
                } else fyd_enviar(fyd_s, "ERRO nao abriu tabela\n");
            } else fyd_enviar(fyd_s, "ERRO tabela nao encontrada\n");
        } else if (fyd_qtd_args == 1) {
            /* capacidade do banco inteiro: soma das tabelas */
            static char fyd_registros[512][513];
            int fyd_qtd = fyd_catalogo_registros(fyd_registros, NULL, 512);
            char fyd_prefixo[96];
            snprintf(fyd_prefixo, sizeof fyd_prefixo, "TABELA|%s|", fyd_args[0]);
            unsigned long long fyd_regs = 0, fyd_caps = 0, fyd_bytes = 0, fyd_blobs = 0;
            int fyd_tabelas = 0;
            for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
                if (strncmp(fyd_registros[fyd_i], fyd_prefixo, strlen(fyd_prefixo)) != 0) continue;
                char *fyd_resto = fyd_registros[fyd_i] + strlen(fyd_prefixo);
                char *fyd_sep = strchr(fyd_resto, '|');
                if (!fyd_sep) continue;
                *fyd_sep = '\0';
                FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_resto, fyd_sep + 1);
                if (!fyd_cap) continue;
                FydCapInfo fyd_info;
                fyd_cap_info(fyd_cap, &fyd_info);
                fyd_regs += fyd_info.fyd_registros;
                fyd_caps += fyd_info.fyd_capacidade;
                fyd_bytes += fyd_info.fyd_arquivo_bytes;
                fyd_blobs += fyd_info.fyd_blob_bytes;
                fyd_tabelas++;
            }
            fyd_enviarf(fyd_s, "OK tabelas=%d registros=%llu capacidade=%llu arquivo_bytes=%llu blob_bytes=%llu\n",
                        fyd_tabelas, fyd_regs, fyd_caps, fyd_bytes, fyd_blobs);
        } else fyd_enviar(fyd_s, "ERRO use CAPACIDADE banco [tabela]\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "TABELA_CAPACIDADE") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512];
        if (fyd_qtd_args >= 3 && fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            unsigned long long fyd_nova = strtoull(fyd_args[2], NULL, 10);
            if (fyd_cap && fyd_cap_definir_capacidade(fyd_cap, fyd_nova) == FYD_CAP_OK) {
                char fyd_registro[256];
                snprintf(fyd_registro, sizeof fyd_registro, "CAPACIDADE|%s|%s|%llu",
                         fyd_args[0], fyd_args[1], fyd_nova);
                fyd_catalogo_inserir(fyd_registro);
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "TABELA_CAPACIDADE:%s.%s", fyd_args[0], fyd_args[1]);
                fyd_auditar(fyd_op, (long)fyd_nova, 0);
                fyd_enviarf(fyd_s, "OK capacidade=%llu\n", fyd_nova);
            } else fyd_enviar(fyd_s, "ERRO capacidade invalida ou menor que os registros atuais\n");
        } else fyd_enviar(fyd_s, "ERRO use TABELA_CAPACIDADE banco tabela nova_capacidade\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "TABELA_BACKUP") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512], fyd_erro[256] = "";
        if (fyd_qtd_args >= 3 && fyd_nome_valido(fyd_args[2]) &&
            fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            char fyd_prefixo[1400];
            fyd_caminho_backup(fyd_args[0], fyd_args[1], fyd_args[2], fyd_prefixo, sizeof fyd_prefixo);
            if (fyd_cap && fyd_cap_backup(fyd_cap, fyd_prefixo, fyd_erro, sizeof fyd_erro) == FYD_CAP_OK) {
                char fyd_op[160];
                snprintf(fyd_op, sizeof fyd_op, "TABELA_BACKUP:%s.%s:%s", fyd_args[0], fyd_args[1], fyd_args[2]);
                fyd_auditar(fyd_op, -1, 0);
                fyd_enviarf(fyd_s, "OK backup %s criado e verificado\n", fyd_args[2]);
            } else fyd_enviarf(fyd_s, "ERRO %s\n", fyd_erro[0] ? fyd_erro : "backup falhou");
        } else fyd_enviar(fyd_s, "ERRO use TABELA_BACKUP banco tabela nome_do_backup\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "TABELA_RESTAURAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512], fyd_erro[256] = "";
        if (fyd_qtd_args >= 3 && fyd_nome_valido(fyd_args[2]) &&
            fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            char fyd_prefixo[1400];
            fyd_caminho_backup(fyd_args[0], fyd_args[1], fyd_args[2], fyd_prefixo, sizeof fyd_prefixo);
            if (fyd_cap && fyd_cap_restaurar(fyd_cap, fyd_prefixo, fyd_erro, sizeof fyd_erro) == FYD_CAP_OK) {
                char fyd_op[160];
                snprintf(fyd_op, sizeof fyd_op, "TABELA_RESTAURAR:%s.%s:%s", fyd_args[0], fyd_args[1], fyd_args[2]);
                fyd_auditar(fyd_op, -1, 0);
                FydCapInfo fyd_info;
                fyd_cap_info(fyd_cap, &fyd_info);
                fyd_enviarf(fyd_s, "OK restaurado registros=%llu\n",
                            (unsigned long long)fyd_info.fyd_registros);
            } else fyd_enviarf(fyd_s, "ERRO %s\n", fyd_erro[0] ? fyd_erro : "restauracao falhou");
        } else fyd_enviar(fyd_s, "ERRO use TABELA_RESTAURAR banco tabela nome_do_backup\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "TABELA_COMPACTAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512], fyd_erro[256] = "";
        if (fyd_qtd_args >= 2 && fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            if (fyd_cap && fyd_cap_compactar(fyd_cap, fyd_erro, sizeof fyd_erro) == FYD_CAP_OK) {
                FydCapInfo fyd_info;
                fyd_cap_info(fyd_cap, &fyd_info);
                fyd_enviarf(fyd_s, "OK compactado registros=%llu arquivo_bytes=%llu\n",
                            (unsigned long long)fyd_info.fyd_registros,
                            (unsigned long long)fyd_info.fyd_arquivo_bytes);
            } else fyd_enviarf(fyd_s, "ERRO %s\n", fyd_erro[0] ? fyd_erro : "compactacao falhou");
        } else fyd_enviar(fyd_s, "ERRO use TABELA_COMPACTAR banco tabela\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "INDICE_RECONSTRUIR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512];
        if (fyd_qtd_args >= 2 && fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            if (fyd_cap && fyd_cap_reconstruir_indice(fyd_cap) == FYD_CAP_OK)
                fyd_enviar(fyd_s, "OK indice reconstruido a partir dos dados\n");
            else fyd_enviar(fyd_s, "ERRO nao reconstruiu indice\n");
        } else fyd_enviar(fyd_s, "ERRO use INDICE_RECONSTRUIR banco tabela\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "BLOB_GRAVAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512];
        if (fyd_qtd_args >= 5 && fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydColuna fyd_colunas[FYD_MAX_COLUNAS];
            int fyd_qtd_colunas = fyd_parse_colunas(fyd_spec, fyd_colunas);
            int fyd_coluna = -1;
            for (int fyd_i = 0; fyd_i < fyd_qtd_colunas; fyd_i++)
                if (strcmp(fyd_colunas[fyd_i].fyd_nome, fyd_args[3]) == 0) fyd_coluna = fyd_i;
            size_t fyd_tam_blob = 0;
            unsigned char *fyd_dados = fyd_coluna >= 0
                ? fyd_base64_decodificar(fyd_args[4], &fyd_tam_blob) : NULL;
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            char fyd_token[128] = "";
            int fyd_r = (fyd_cap && fyd_dados)
                ? fyd_cap_blob_gravar(fyd_cap, strtoull(fyd_args[2], NULL, 10), fyd_coluna,
                                      fyd_dados, fyd_tam_blob, fyd_token, sizeof fyd_token)
                : FYD_CAP_ERRO_PARAM;
            free(fyd_dados);
            if (fyd_r == FYD_CAP_OK) {
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "BLOB_GRAVAR:%s.%s", fyd_args[0], fyd_args[1]);
                fyd_auditar(fyd_op, atol(fyd_args[2]), 0);
                fyd_enviarf(fyd_s, "OK %s bytes=%llu\n", fyd_token,
                            (unsigned long long)fyd_tam_blob);
            } else if (fyd_r == FYD_CAP_MUITO_GRANDE)
                fyd_enviar(fyd_s, "ERRO blob maior que o limite de 32 MiB\n");
            else fyd_enviar(fyd_s, "ERRO nao gravou blob: confira registro, coluna e base64\n");
        } else fyd_enviar(fyd_s, "ERRO use BLOB_GRAVAR banco tabela id coluna base64\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "BLOB_LER") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        char fyd_spec[512];
        int fyd_ok = 0;
        if (fyd_qtd_args >= 4 && fyd_obter_tabela(fyd_args[0], fyd_args[1], fyd_spec, sizeof fyd_spec)) {
            FydColuna fyd_colunas[FYD_MAX_COLUNAS];
            int fyd_qtd_colunas = fyd_parse_colunas(fyd_spec, fyd_colunas);
            int fyd_coluna = -1;
            for (int fyd_i = 0; fyd_i < fyd_qtd_colunas; fyd_i++)
                if (strcmp(fyd_colunas[fyd_i].fyd_nome, fyd_args[3]) == 0) fyd_coluna = fyd_i;
            FydTabelaCap *fyd_cap = fyd_cap_tabela(fyd_args[0], fyd_args[1], fyd_spec);
            char *fyd_payload = NULL;
            if (fyd_cap && fyd_coluna >= 0 &&
                fyd_cap_ler(fyd_cap, strtoull(fyd_args[2], NULL, 10), &fyd_payload) == FYD_CAP_OK) {
                char **fyd_valores = NULL;
                int fyd_qtd = fyd_dividir_valores(fyd_payload, &fyd_valores);
                if (fyd_qtd > fyd_coluna) {
                    unsigned char *fyd_dados = NULL;
                    size_t fyd_tam_blob = 0;
                    unsigned int fyd_crc = 0;
                    if (fyd_cap_blob_ler(fyd_cap, fyd_valores[fyd_coluna],
                                         &fyd_dados, &fyd_tam_blob, &fyd_crc) == FYD_CAP_OK) {
                        char *fyd_b64 = fyd_base64_codificar(fyd_dados, fyd_tam_blob);
                        if (fyd_b64) {
                            fyd_enviarf(fyd_s, "BLOB %s %s\n", fyd_valores[fyd_coluna], fyd_b64);
                            fyd_enviarf(fyd_s, "OK bytes=%llu crc=%08x\n",
                                        (unsigned long long)fyd_tam_blob, fyd_crc);
                            fyd_ok = 1;
                            free(fyd_b64);
                        }
                        free(fyd_dados);
                    }
                }
                fyd_liberar_valores(fyd_valores, fyd_qtd > 0 ? fyd_qtd : 0);
            }
            free(fyd_payload);
        }
        if (!fyd_ok) fyd_enviar(fyd_s, "ERRO blob nao encontrado ou CRC nao confere\n");
        free(fyd_args);
    } else if (strcmp(fyd_linha, "USUARIO_CRIAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args < 3) {
            fyd_enviar(fyd_s, "ERRO use USUARIO_CRIAR login senha papel\n");
        } else if (fyd_contar_usuarios() > 0 && !fyd_sessao_admin(fyd_sessao)) {
            fyd_enviar(fyd_s, "ERRO so administrador logado cria usuario; primeiro login e livre na instalacao\n");
        } else {
            char *fyd_senha = (char *)malloc(strlen(fyd_args[1]) + 1);
            fyd_decodificar(fyd_args[1], fyd_senha, strlen(fyd_args[1]) + 1);
            if (strlen(fyd_senha) < 6) {
                fyd_enviar(fyd_s, "ERRO senha curta: use pelo menos 6 caracteres\n");
            } else {
                char fyd_hash[FYD_SENHA_TAM_GUARDADA];
                char fyd_erro[256] = "";
                if (fyd_senha_gerar(fyd_senha, fyd_hash, sizeof fyd_hash) == 0 &&
                    fyd_criar_usuario_hash(fyd_args[0], fyd_hash, fyd_args[2], 0, 0,
                                           fyd_erro, sizeof fyd_erro)) {
                    FydUsuario fyd_u;
                    fyd_buscar_usuario(fyd_args[0], &fyd_u);
                    fyd_enviarf(fyd_s, "OK usuario %s criado uid=%ld papel=%s senha=********\n",
                                fyd_args[0], fyd_u.fyd_uid, fyd_args[2]);
                } else fyd_enviarf(fyd_s, "ERRO %s\n", fyd_erro[0] ? fyd_erro : "nao criou usuario");
            }
            memset(fyd_senha, 0, strlen(fyd_senha));
            free(fyd_senha);
        }
        free(fyd_args);
    } else if (strcmp(fyd_linha, "USUARIO_LOGIN") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args < 2) {
            fyd_enviar(fyd_s, "ERRO use USUARIO_LOGIN login senha\n");
        } else {
            char *fyd_senha = (char *)malloc(strlen(fyd_args[1]) + 1);
            fyd_decodificar(fyd_args[1], fyd_senha, strlen(fyd_args[1]) + 1);
            FydUsuario fyd_u;
            long long fyd_agora = (long long)time(NULL);
            if (!fyd_buscar_usuario(fyd_args[0], &fyd_u)) {
                /* mesmo tempo de resposta de senha errada, sem revelar se existe */
                char fyd_hash_falso[FYD_SENHA_TAM_GUARDADA];
                fyd_senha_gerar("tempo-constante", fyd_hash_falso, sizeof fyd_hash_falso);
                fyd_senha_conferir(fyd_senha, fyd_hash_falso);
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "USUARIO_LOGIN_FALHOU:%s", fyd_args[0]);
                fyd_auditar(fyd_op, -1, -1);
                fyd_enviar(fyd_s, "ERRO login ou senha invalidos\n");
            } else if (fyd_u.fyd_bloqueado_ate > fyd_agora) {
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "USUARIO_LOGIN_BLOQUEADO:%s", fyd_args[0]);
                fyd_auditar(fyd_op, fyd_u.fyd_uid, -1);
                fyd_enviarf(fyd_s, "ERRO usuario bloqueado por tentativas; tente em %lld segundos ou peca ao administrador\n",
                            fyd_u.fyd_bloqueado_ate - fyd_agora);
            } else if (fyd_senha_conferir(fyd_senha, fyd_u.fyd_hash) == 1) {
                fyd_u.fyd_tentativas = 0;
                fyd_u.fyd_bloqueado_ate = 0;
                fyd_salvar_usuario(&fyd_u, 0);
                snprintf(fyd_sessao->fyd_login, sizeof fyd_sessao->fyd_login, "%s", fyd_u.fyd_login);
                snprintf(fyd_sessao->fyd_papel, sizeof fyd_sessao->fyd_papel, "%s", fyd_u.fyd_papel);
                fyd_sessao->fyd_uid = fyd_u.fyd_uid;
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "USUARIO_LOGIN:%s", fyd_args[0]);
                fyd_auditar(fyd_op, fyd_u.fyd_uid, 0);
                fyd_enviarf(fyd_s, "OK login %s uid=%ld papel=%s trocar_senha=%d\n",
                            fyd_u.fyd_login, fyd_u.fyd_uid, fyd_u.fyd_papel, fyd_u.fyd_trocar_senha);
            } else {
                fyd_u.fyd_tentativas++;
                int fyd_bloqueou = 0;
                if (fyd_u.fyd_tentativas >= FYD_MAX_TENTATIVAS_LOGIN) {
                    fyd_u.fyd_bloqueado_ate = fyd_agora + FYD_BLOQUEIO_SEGUNDOS;
                    fyd_u.fyd_tentativas = 0;
                    fyd_bloqueou = 1;
                }
                fyd_salvar_usuario(&fyd_u, 0);
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "%s:%s",
                         fyd_bloqueou ? "USUARIO_BLOQUEADO" : "USUARIO_LOGIN_FALHOU", fyd_args[0]);
                fyd_auditar(fyd_op, fyd_u.fyd_uid, -1);
                if (fyd_bloqueou)
                    fyd_enviarf(fyd_s, "ERRO login ou senha invalidos; usuario bloqueado por %d segundos\n",
                                FYD_BLOQUEIO_SEGUNDOS);
                else
                    fyd_enviar(fyd_s, "ERRO login ou senha invalidos\n");
            }
            memset(fyd_senha, 0, strlen(fyd_senha));
            free(fyd_senha);
        }
        free(fyd_args);
    } else if (strcmp(fyd_linha, "USUARIO_LISTAR") == 0) {
        if (fyd_contar_usuarios() > 0 && !fyd_sessao_admin(fyd_sessao)) {
            fyd_enviar(fyd_s, "ERRO so administrador logado lista usuarios\n");
        } else {
            FydTabelaCap *fyd_cap = fyd_abrir_usuarios();
            FydCtxListarUsuarios fyd_ctx = {fyd_s, 0};
            if (fyd_cap) fyd_cap_iterar(fyd_cap, (FydCapVisitar)fyd_visitar_listar_usuario, &fyd_ctx);
            fyd_enviarf(fyd_s, "OK %ld\n", fyd_ctx.fyd_total);
        }
    } else if (strcmp(fyd_linha, "USUARIO_SENHA_TROCAR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (fyd_qtd_args < 3) {
            fyd_enviar(fyd_s, "ERRO use USUARIO_SENHA_TROCAR login senha_atual senha_nova\n");
        } else {
            char *fyd_atual = (char *)malloc(strlen(fyd_args[1]) + 1);
            char *fyd_nova = (char *)malloc(strlen(fyd_args[2]) + 1);
            fyd_decodificar(fyd_args[1], fyd_atual, strlen(fyd_args[1]) + 1);
            fyd_decodificar(fyd_args[2], fyd_nova, strlen(fyd_args[2]) + 1);
            FydUsuario fyd_u;
            if (!fyd_buscar_usuario(fyd_args[0], &fyd_u)) {
                fyd_enviar(fyd_s, "ERRO login ou senha invalidos\n");
            } else if (strlen(fyd_nova) < 6) {
                fyd_enviar(fyd_s, "ERRO senha nova curta: use pelo menos 6 caracteres\n");
            } else if (fyd_senha_conferir(fyd_atual, fyd_u.fyd_hash) != 1) {
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "USUARIO_SENHA_TROCA_FALHOU:%s", fyd_args[0]);
                fyd_auditar(fyd_op, fyd_u.fyd_uid, -1);
                fyd_enviar(fyd_s, "ERRO login ou senha invalidos\n");
            } else {
                char fyd_hash[FYD_SENHA_TAM_GUARDADA];
                if (fyd_senha_gerar(fyd_nova, fyd_hash, sizeof fyd_hash) == 0) {
                    snprintf(fyd_u.fyd_hash, sizeof fyd_u.fyd_hash, "%s", fyd_hash);
                    fyd_u.fyd_trocar_senha = 0;
                    fyd_u.fyd_tentativas = 0;
                    fyd_u.fyd_bloqueado_ate = 0;
                    fyd_salvar_usuario(&fyd_u, 0);
                    char fyd_op[128];
                    snprintf(fyd_op, sizeof fyd_op, "USUARIO_SENHA_TROCADA:%s", fyd_args[0]);
                    fyd_auditar(fyd_op, fyd_u.fyd_uid, 0);
                    fyd_enviarf(fyd_s, "OK senha de %s trocada\n", fyd_args[0]);
                } else fyd_enviar(fyd_s, "ERRO nao gerou hash da senha nova\n");
            }
            memset(fyd_atual, 0, strlen(fyd_atual));
            memset(fyd_nova, 0, strlen(fyd_nova));
            free(fyd_atual);
            free(fyd_nova);
        }
        free(fyd_args);
    } else if (strcmp(fyd_linha, "USUARIO_REDEFINIR") == 0 && fyd_arg) {
        char **fyd_args = NULL;
        int fyd_qtd_args = fyd_dividir_args(fyd_arg, &fyd_args);
        if (!fyd_sessao_admin(fyd_sessao)) {
            fyd_enviar(fyd_s, "ERRO so administrador logado redefine senha\n");
        } else if (fyd_qtd_args < 2) {
            fyd_enviar(fyd_s, "ERRO use USUARIO_REDEFINIR login senha_nova\n");
        } else {
            char *fyd_nova = (char *)malloc(strlen(fyd_args[1]) + 1);
            fyd_decodificar(fyd_args[1], fyd_nova, strlen(fyd_args[1]) + 1);
            FydUsuario fyd_u;
            if (!fyd_buscar_usuario(fyd_args[0], &fyd_u)) {
                fyd_enviar(fyd_s, "ERRO usuario nao encontrado\n");
            } else if (strlen(fyd_nova) < 6) {
                fyd_enviar(fyd_s, "ERRO senha nova curta: use pelo menos 6 caracteres\n");
            } else {
                char fyd_hash[FYD_SENHA_TAM_GUARDADA];
                if (fyd_senha_gerar(fyd_nova, fyd_hash, sizeof fyd_hash) == 0) {
                    snprintf(fyd_u.fyd_hash, sizeof fyd_u.fyd_hash, "%s", fyd_hash);
                    fyd_u.fyd_trocar_senha = 1;
                    fyd_u.fyd_tentativas = 0;
                    fyd_u.fyd_bloqueado_ate = 0;
                    fyd_salvar_usuario(&fyd_u, 0);
                    char fyd_op[128];
                    snprintf(fyd_op, sizeof fyd_op, "USUARIO_SENHA_REDEFINIDA:%s", fyd_args[0]);
                    fyd_auditar(fyd_op, fyd_u.fyd_uid, 0);
                    fyd_enviarf(fyd_s, "OK senha de %s redefinida; troca marcada no proximo login\n", fyd_args[0]);
                } else fyd_enviar(fyd_s, "ERRO nao gerou hash da senha nova\n");
            }
            memset(fyd_nova, 0, strlen(fyd_nova));
            free(fyd_nova);
        }
        free(fyd_args);
    } else if (strcmp(fyd_linha, "USUARIO_DESBLOQUEAR") == 0 && fyd_arg) {
        if (!fyd_sessao_admin(fyd_sessao)) {
            fyd_enviar(fyd_s, "ERRO so administrador logado desbloqueia usuario\n");
        } else {
            FydUsuario fyd_u;
            if (!fyd_buscar_usuario(fyd_arg, &fyd_u)) {
                fyd_enviar(fyd_s, "ERRO usuario nao encontrado\n");
            } else {
                fyd_u.fyd_tentativas = 0;
                fyd_u.fyd_bloqueado_ate = 0;
                fyd_salvar_usuario(&fyd_u, 0);
                char fyd_op[128];
                snprintf(fyd_op, sizeof fyd_op, "USUARIO_DESBLOQUEADO:%s", fyd_arg);
                fyd_auditar(fyd_op, fyd_u.fyd_uid, 0);
                fyd_enviarf(fyd_s, "OK usuario %s desbloqueado\n", fyd_arg);
            }
        }
    } else if (strcmp(fyd_linha, "USUARIO_QUEM") == 0) {
        if (fyd_sessao->fyd_login[0])
            fyd_enviarf(fyd_s, "OK login=%s uid=%ld papel=%s\n",
                        fyd_sessao->fyd_login, fyd_sessao->fyd_uid, fyd_sessao->fyd_papel);
        else
            fyd_enviarf(fyd_s, "OK sem login usuarios=%ld\n", fyd_contar_usuarios());
    } else if (strcmp(fyd_linha, "CONSULTA") == 0 && fyd_arg) {
        fyd_consulta(fyd_s, fyd_sessao, fyd_arg);
    } else if (strcmp(fyd_linha, "SAIR") == 0) {
        fyd_enviar(fyd_s, "OK tchau\n");
        FYD_DESTRAVAR();
        return 0;
    } else {
        fyd_enviar(fyd_s, "ERRO comando desconhecido; veja o README da Fase 3\n");
    }
    FYD_DESTRAVAR();
    return 1;
}

#ifdef _WIN32
static DWORD WINAPI fyd_atender_cliente(LPVOID fyd_param) {
    fyd_socket_t fyd_s = (fyd_socket_t)(uintptr_t)fyd_param;
#else
static void *fyd_atender_cliente(void *fyd_param) {
    fyd_socket_t fyd_s = (fyd_socket_t)(uintptr_t)fyd_param;
#endif
    /* linha dinâmica: registro de 1 MiB e blob base64 de até 32 MiB */
    size_t fyd_cap_buffer = 65536;
    size_t fyd_usado = 0;
    char *fyd_buffer = (char *)malloc(fyd_cap_buffer);
    if (!fyd_buffer) {
        fyd_fechar_socket(fyd_s);
#ifdef _WIN32
        return 0;
#else
        return NULL;
#endif
    }
    FydSessao fyd_sessao;
    memset(&fyd_sessao, 0, sizeof fyd_sessao);
    for (;;) {
        if (fyd_usado + 8192 >= fyd_cap_buffer) {
            if (fyd_cap_buffer >= 48u * 1024u * 1024u) break; /* linha longa demais */
            size_t fyd_nova = fyd_cap_buffer * 2;
            char *fyd_novo = (char *)realloc(fyd_buffer, fyd_nova);
            if (!fyd_novo) break;
            fyd_buffer = fyd_novo;
            fyd_cap_buffer = fyd_nova;
        }
        int fyd_n = (int)recv(fyd_s, fyd_buffer + fyd_usado,
                              (int)(fyd_cap_buffer - 1 - fyd_usado), 0);
        if (fyd_n <= 0) break;
        fyd_usado += (size_t)fyd_n;
        fyd_buffer[fyd_usado] = '\0';
        char *fyd_quebra;
        int fyd_continuar = 1;
        while (fyd_continuar && (fyd_quebra = strchr(fyd_buffer, '\n')) != NULL) {
            *fyd_quebra = '\0';
            size_t fyd_len = strlen(fyd_buffer);
            if (fyd_len && fyd_buffer[fyd_len - 1] == '\r') fyd_buffer[fyd_len - 1] = '\0';
            if (fyd_buffer[0]) fyd_continuar = fyd_executar(fyd_s, &fyd_sessao, fyd_buffer);
            size_t fyd_resto = fyd_usado - (size_t)(fyd_quebra - fyd_buffer) - 1;
            memmove(fyd_buffer, fyd_quebra + 1, fyd_resto);
            fyd_usado = fyd_resto;
            fyd_buffer[fyd_usado] = '\0';
        }
        if (!fyd_continuar) break;
    }
    free(fyd_buffer);
    fyd_fechar_socket(fyd_s);
#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

int main(int fyd_argc, char **fyd_argv) {
    int fyd_porta = 48291;
    int fyd_max = 1024;
    const char *fyd_recuperar_admin = NULL;
    for (int fyd_i = 1; fyd_i + 1 < fyd_argc; fyd_i++)
        if (strcmp(fyd_argv[fyd_i], "--recuperar-admin") == 0)
            fyd_recuperar_admin = fyd_argv[fyd_i + 1];
    {
        const char *fyd_pos[4] = {NULL, NULL, NULL, NULL};
        int fyd_qtd_pos = 0;
        for (int fyd_i = 1; fyd_i < fyd_argc && fyd_qtd_pos < 4; fyd_i++) {
            if (strcmp(fyd_argv[fyd_i], "--recuperar-admin") == 0) { fyd_i++; continue; }
            fyd_pos[fyd_qtd_pos++] = fyd_argv[fyd_i];
        }
        if (fyd_pos[0]) snprintf(fyd_caminho_banco, sizeof fyd_caminho_banco, "%s", fyd_pos[0]);
        if (fyd_pos[1]) fyd_porta = atoi(fyd_pos[1]);
        if (fyd_pos[2]) fyd_tam_registro = atoi(fyd_pos[2]);
        if (fyd_pos[3]) fyd_max = atoi(fyd_pos[3]);
    }
    if (fyd_tam_registro < 8 || fyd_tam_registro > 512 || fyd_max < 1) {
        fprintf(stderr, "parametros invalidos\n");
        return 1;
    }

    int fyd_rec = fyd_journal_recuperar(fyd_caminho_banco);
    if (fyd_rec == 1) printf("[fydb] journal encontrado: operacao nao confirmada desfeita\n");
    if (fyd_rec < 0) { fprintf(stderr, "[fydb] erro ao recuperar journal\n"); return 1; }

#ifdef _WIN32
    WSADATA fyd_wsa;
    if (WSAStartup(MAKEWORD(2, 2), &fyd_wsa) != 0) return 1;
    InitializeCriticalSection(&fyd_trava);
    fyd_fd_banco = _open(fyd_caminho_banco, _O_RDWR | _O_CREAT | _O_BINARY, 0600);
#else
    fyd_fd_banco = open(fyd_caminho_banco, O_RDWR | O_CREAT, 0600);
#endif
    if (fyd_fd_banco < 0) { perror("[fydb] abrir banco"); return 1; }
    fydb_definir_credenciais(0, 0);
    int fyd_r = fydb_init(fyd_fd_banco, (uint64_t)fyd_tam_registro, (uint64_t)fyd_max);
    if (fyd_r != FYDB_OK) {
        fprintf(stderr, "[fydb] fydb_init falhou: %d (arquivo existe com outro tamanho/capacidade?)\n", fyd_r);
        return 1;
    }

    /* Bancos de auditoria e CVE ao lado do principal. O núcleo tem buffers
     * globais, mas garantir_cabecalho recarrega ao trocar de fd e a trava
     * serializa tudo: alternar fds é seguro neste desenho. */
    {
        char fyd_caminho_aux[1100];
        snprintf(fyd_caminho_aux, sizeof fyd_caminho_aux, "%s.auditoria.fydb", fyd_caminho_banco);
#ifdef _WIN32
        fyd_fd_auditoria = _open(fyd_caminho_aux, _O_RDWR | _O_CREAT | _O_BINARY, 0600);
#else
        fyd_fd_auditoria = open(fyd_caminho_aux, O_RDWR | O_CREAT, 0600);
#endif
        if (fyd_fd_auditoria < 0 ||
            fydb_init(fyd_fd_auditoria, FYD_TAM_AUDITORIA, FYD_MAX_AUDITORIA) != FYDB_OK) {
            fprintf(stderr, "[fydb] nao abriu banco de auditoria\n");
            return 1;
        }
        snprintf(fyd_caminho_aux, sizeof fyd_caminho_aux, "%s.cve.fydb", fyd_caminho_banco);
#ifdef _WIN32
        fyd_fd_cve = _open(fyd_caminho_aux, _O_RDWR | _O_CREAT | _O_BINARY, 0600);
#else
        fyd_fd_cve = open(fyd_caminho_aux, O_RDWR | O_CREAT, 0600);
#endif
        if (fyd_fd_cve < 0 ||
            fydb_init(fyd_fd_cve, FYD_TAM_CVE, FYD_MAX_CVE) != FYDB_OK) {
            fprintf(stderr, "[fydb] nao abriu banco de CVE\n");
            return 1;
        }
        /* Fase 2: catálogo + pasta de tabelas ao lado do banco principal. */
        snprintf(fyd_caminho_catalogo, sizeof fyd_caminho_catalogo, "%s.catalogo.fydb", fyd_caminho_banco);
        {
            const char *fyd_barra = strrchr(fyd_caminho_banco, '/');
#ifdef _WIN32
            const char *fyd_barra_win = strrchr(fyd_caminho_banco, '\\');
            if (!fyd_barra || (fyd_barra_win && fyd_barra_win > fyd_barra)) fyd_barra = fyd_barra_win;
#endif
            if (fyd_barra) snprintf(fyd_dir_dados, sizeof fyd_dir_dados, "%.*s/fydb_dados",
                                    (int)(fyd_barra - fyd_caminho_banco), fyd_caminho_banco);
            else snprintf(fyd_dir_dados, sizeof fyd_dir_dados, "fydb_dados");
        }
#ifdef _WIN32
        _mkdir(fyd_dir_dados);
        fyd_fd_catalogo = _open(fyd_caminho_catalogo, _O_RDWR | _O_CREAT | _O_BINARY, 0600);
#else
        mkdir(fyd_dir_dados, 0700);
        fyd_fd_catalogo = open(fyd_caminho_catalogo, O_RDWR | O_CREAT, 0600);
#endif
        if (fyd_fd_catalogo < 0 ||
            fydb_init(fyd_fd_catalogo, FYD_TAM_CATALOGO, FYD_MAX_CATALOGO) != FYDB_OK) {
            fprintf(stderr, "[fydb] nao abriu catalogo Fase 2\n");
            return 1;
        }
        fyd_abrir_usuarios();
        fyd_auditar("SERVER_INICIOU", -1, 0);
        if (!fyd_banco_existe("fydelistech")) {
            char fyd_erro[256] = "";
            (void)fyd_criar_banco("fydelistech", fyd_erro, sizeof fyd_erro);
        }
    }

    if (fyd_recuperar_admin) {
        /* Recuperação local: quem tem acesso aos arquivos redefine o admin
         * sem apagar banco. Senha lida do terminal, nunca por argumento. */
        char fyd_senha[256] = "";
#ifdef _WIN32
        printf("Nova senha para %s: ", fyd_recuperar_admin);
        fflush(stdout);
        if (!fgets(fyd_senha, sizeof fyd_senha, stdin)) return 1;
#else
        if (isatty(STDIN_FILENO)) {
            char *fyd_lida = getpass("Nova senha do administrador: ");
            if (!fyd_lida) return 1;
            snprintf(fyd_senha, sizeof fyd_senha, "%s", fyd_lida);
        } else if (!fgets(fyd_senha, sizeof fyd_senha, stdin)) {
            return 1;
        }
#endif
        fyd_senha[strcspn(fyd_senha, "\r\n")] = '\0';
        if (strlen(fyd_senha) < 6) {
            fprintf(stderr, "senha curta: use pelo menos 6 caracteres\n");
            return 1;
        }
        char fyd_hash[FYD_SENHA_TAM_GUARDADA];
        if (fyd_senha_gerar(fyd_senha, fyd_hash, sizeof fyd_hash) != 0) return 1;
        memset(fyd_senha, 0, sizeof fyd_senha);
        FydUsuario fyd_u;
        if (fyd_buscar_usuario(fyd_recuperar_admin, &fyd_u)) {
            snprintf(fyd_u.fyd_hash, sizeof fyd_u.fyd_hash, "%s", fyd_hash);
            snprintf(fyd_u.fyd_papel, sizeof fyd_u.fyd_papel, "admin");
            fyd_u.fyd_uid = 0;
            fyd_u.fyd_gid = 0;
            fyd_u.fyd_tentativas = 0;
            fyd_u.fyd_bloqueado_ate = 0;
            fyd_u.fyd_trocar_senha = 1;
            if (fyd_salvar_usuario(&fyd_u, 0) != 0) return 1;
            fyd_auditar("USUARIO_ADMIN_RECUPERADO", 0, 0);
            printf("Administrador %s recuperado. Banco preservado.\n", fyd_recuperar_admin);
        } else {
            char fyd_erro[256] = "";
            if (!fyd_criar_usuario_hash(fyd_recuperar_admin, fyd_hash, "admin", 0, 1,
                                        fyd_erro, sizeof fyd_erro)) {
                fprintf(stderr, "%s\n", fyd_erro);
                return 1;
            }
            fyd_auditar("USUARIO_ADMIN_RECUPERADO", 0, 0);
            printf("Administrador %s criado. Banco preservado.\n", fyd_recuperar_admin);
        }
        return 0;
    }

    fyd_socket_t fyd_escuta = socket(AF_INET, SOCK_STREAM, 0);
    int fyd_reuso = 1;
    setsockopt(fyd_escuta, SOL_SOCKET, SO_REUSEADDR, (const char *)&fyd_reuso, sizeof fyd_reuso);
    struct sockaddr_in fyd_end;
    memset(&fyd_end, 0, sizeof fyd_end);
    fyd_end.sin_family = AF_INET;
    fyd_end.sin_port = htons((unsigned short)fyd_porta);
    fyd_end.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* só localhost: sem autenticação ainda */
    if (bind(fyd_escuta, (struct sockaddr *)&fyd_end, sizeof fyd_end) != 0 ||
        listen(fyd_escuta, 16) != 0) {
        perror("[fydb] bind/listen");
        return 1;
    }
    printf("[fydb] FYDB v4 Fase 3 Capacidade ouvindo em 127.0.0.1:%d arquivo=%s registros=%d/%d\n",
           fyd_porta, fyd_caminho_banco, fydb_contar(fyd_fd_banco), fydb_capacidade(fyd_fd_banco));
    fflush(stdout);

    for (;;) {
        fyd_socket_t fyd_cliente = accept(fyd_escuta, NULL, NULL);
#ifdef _WIN32
        if (fyd_cliente == INVALID_SOCKET) continue;
        HANDLE fyd_th = CreateThread(NULL, 0, fyd_atender_cliente,
                                     (LPVOID)(uintptr_t)fyd_cliente, 0, NULL);
        if (fyd_th) CloseHandle(fyd_th);
        else fyd_fechar_socket(fyd_cliente);
#else
        if (fyd_cliente < 0) continue;
        pthread_t fyd_th;
        if (pthread_create(&fyd_th, NULL, fyd_atender_cliente,
                           (void *)(uintptr_t)fyd_cliente) == 0)
            pthread_detach(fyd_th);
        else
            fyd_fechar_socket(fyd_cliente);
#endif
    }
}
