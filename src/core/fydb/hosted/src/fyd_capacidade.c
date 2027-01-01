/* fyd_capacidade.c — tabelas variáveis grandes do FYDB (Fase 3).
 * Autor: Adiel Santos Fontes · Muse coautor.
 * Ver fyd_capacidade.h para o desenho. Assinatura fyd_ preservada. */
#include "fyd_capacidade.h"
#include "fydb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#define fyd_fsync_arq(f) fflush(f)
#define fyd_truncar_arq(f, tam) _chsize_s(_fileno(f), (long long)(tam))
#define fyd_fseek64(f, off) _fseeki64(f, (long long)(off), SEEK_SET)
#define fyd_ftell64(f) _ftelli64(f)
#define close _close
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#define fyd_fsync_arq(f) do { fflush(f); fsync(fileno(f)); } while (0)
#define fyd_truncar_arq(f, tam) ftruncate(fileno(f), (off_t)(tam))
#define fyd_fseek64(f, off) fseeko(f, (off_t)(off), SEEK_SET)
#define fyd_ftell64(f) ftello(f)
#endif

#define FYD_CAB_TAM 128
#define FYD_REC_TAM 40
static const char fyd_magic_tabela[8] = {'F','Y','D','B','T','4',0,0};
static const char fyd_magic_blob[8]   = {'F','Y','D','B','B','4',0,0};
static const char fyd_magic_indice[8] = {'F','Y','D','B','I','4',0,0};

static void fyd_por_u32(unsigned char *fyd_p, uint32_t fyd_v) {
    fyd_p[0] = (unsigned char)fyd_v; fyd_p[1] = (unsigned char)(fyd_v >> 8);
    fyd_p[2] = (unsigned char)(fyd_v >> 16); fyd_p[3] = (unsigned char)(fyd_v >> 24);
}
static void fyd_por_u64(unsigned char *fyd_p, uint64_t fyd_v) {
    fyd_por_u32(fyd_p, (uint32_t)fyd_v); fyd_por_u32(fyd_p + 4, (uint32_t)(fyd_v >> 32));
}
static uint32_t fyd_ler_u32(const unsigned char *fyd_p) {
    return (uint32_t)fyd_p[0] | ((uint32_t)fyd_p[1] << 8) |
           ((uint32_t)fyd_p[2] << 16) | ((uint32_t)fyd_p[3] << 24);
}
static uint64_t fyd_ler_u64(const unsigned char *fyd_p) {
    return (uint64_t)fyd_ler_u32(fyd_p) | ((uint64_t)fyd_ler_u32(fyd_p + 4) << 32);
}

uint32_t fyd_cap_crc32(const void *fyd_dados, size_t fyd_tam) {
    static uint32_t fyd_tabela[256];
    static int fyd_pronta = 0;
    if (!fyd_pronta) {
        for (uint32_t fyd_i = 0; fyd_i < 256; fyd_i++) {
            uint32_t fyd_c = fyd_i;
            for (int fyd_k = 0; fyd_k < 8; fyd_k++)
                fyd_c = (fyd_c & 1) ? (0xEDB88320u ^ (fyd_c >> 1)) : (fyd_c >> 1);
            fyd_tabela[fyd_i] = fyd_c;
        }
        fyd_pronta = 1;
    }
    const unsigned char *fyd_p = (const unsigned char *)fyd_dados;
    uint32_t fyd_crc = 0xFFFFFFFFu;
    for (size_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++)
        fyd_crc = fyd_tabela[(fyd_crc ^ fyd_p[fyd_i]) & 0xFF] ^ (fyd_crc >> 8);
    return fyd_crc ^ 0xFFFFFFFFu;
}

static uint32_t fyd_crc_registro(uint64_t fyd_id, unsigned char fyd_status,
                                 const char *fyd_payload, size_t fyd_tam) {
    unsigned char fyd_cab[16];
    fyd_por_u64(fyd_cab, fyd_id);
    fyd_cab[8] = fyd_status;
    fyd_por_u32(fyd_cab + 9, (uint32_t)fyd_tam);
    fyd_cab[13] = fyd_cab[14] = fyd_cab[15] = 0;
    uint32_t fyd_crc = fyd_cap_crc32(fyd_cab, sizeof fyd_cab);
    /* encadeia sem montar buffer gigante: crc do payload misturado */
    uint32_t fyd_crc2 = fyd_cap_crc32(fyd_payload, fyd_tam);
    return fyd_crc ^ (fyd_crc2 * 2654435761u);
}

uint32_t fyd_cap_crc32_arquivo(const char *fyd_caminho, uint64_t *fyd_tamanho) {
    FILE *fyd_f = fopen(fyd_caminho, "rb");
    if (!fyd_f) { if (fyd_tamanho) *fyd_tamanho = 0; return 0; }
    unsigned char fyd_buf[65536];
    size_t fyd_n;
    uint64_t fyd_total = 0;
    uint32_t fyd_crc = 0;
    while ((fyd_n = fread(fyd_buf, 1, sizeof fyd_buf, fyd_f)) > 0) {
        fyd_crc ^= fyd_cap_crc32(fyd_buf, fyd_n) + (uint32_t)fyd_total;
        fyd_total += fyd_n;
    }
    fclose(fyd_f);
    if (fyd_tamanho) *fyd_tamanho = fyd_total;
    return fyd_crc;
}

static int fyd_copiar_arquivo(const char *fyd_origem, const char *fyd_destino) {
    FILE *fyd_in = fopen(fyd_origem, "rb");
    if (!fyd_in) return -1;
    FILE *fyd_out = fopen(fyd_destino, "wb");
    if (!fyd_out) { fclose(fyd_in); return -1; }
    unsigned char fyd_buf[65536];
    size_t fyd_n;
    int fyd_ok = 1;
    while ((fyd_n = fread(fyd_buf, 1, sizeof fyd_buf, fyd_in)) > 0) {
        if (fwrite(fyd_buf, 1, fyd_n, fyd_out) != fyd_n) { fyd_ok = 0; break; }
    }
    if (ferror(fyd_in)) fyd_ok = 0;
    fyd_fsync_arq(fyd_out);
    fclose(fyd_in);
    if (fclose(fyd_out) != 0) fyd_ok = 0;
#ifndef _WIN32
    if (fyd_ok) chmod(fyd_destino, 0600);
#endif
    return fyd_ok ? 0 : -1;
}

static int fyd_trocar_arquivo(const char *fyd_novo, const char *fyd_destino) {
#ifdef _WIN32
    char fyd_velho[1400];
    snprintf(fyd_velho, sizeof fyd_velho, "%s.trocando", fyd_destino);
    remove(fyd_velho);
    if (rename(fyd_destino, fyd_velho) != 0) {
        /* destino pode não existir */
        if (rename(fyd_novo, fyd_destino) == 0) return 0;
        return -1;
    }
    if (rename(fyd_novo, fyd_destino) != 0) {
        rename(fyd_velho, fyd_destino);
        return -1;
    }
    remove(fyd_velho);
    return 0;
#else
    return rename(fyd_novo, fyd_destino);
#endif
}

static uint64_t fyd_tamanho_arquivo(const char *fyd_caminho) {
    FILE *fyd_f = fopen(fyd_caminho, "rb");
    if (!fyd_f) return 0;
    fyd_fseek64(fyd_f, 0);
    /* vai ao fim */
#ifdef _WIN32
    _fseeki64(fyd_f, 0, SEEK_END);
#else
    fseeko(fyd_f, 0, SEEK_END);
#endif
    long long fyd_tam = (long long)fyd_ftell64(fyd_f);
    fclose(fyd_f);
    return fyd_tam > 0 ? (uint64_t)fyd_tam : 0;
}

/* ── Índice hash ─────────────────────────────────────────────────────── */
typedef struct FydEntrada {
    uint64_t fyd_id;
    uint64_t fyd_offset;
    uint32_t fyd_tam;
    int fyd_vivo;
} FydEntrada;

typedef struct FydNoId {
    uint64_t fyd_id;
    size_t fyd_entrada;
    struct FydNoId *fyd_prox;
} FydNoId;

typedef struct FydNoCampo {
    char *fyd_chave;          /* "coluna\x1fvalor" */
    uint64_t *fyd_ids;
    size_t fyd_qtd, fyd_cap;
    struct FydNoCampo *fyd_prox;
} FydNoCampo;

struct FydTabelaCap {
    char fyd_caminho[1200];
    char fyd_caminho_blob[1300];
    FILE *fyd_arq;
    uint64_t fyd_capacidade;
    uint64_t fyd_vivos;
    uint64_t fyd_proximo_id;
    uint64_t fyd_fim;         /* fim válido dos dados */
    int fyd_migrada;
    uint64_t fyd_examinados;
    FydEntrada *fyd_entradas;
    size_t fyd_qtd_entradas, fyd_cap_entradas;
    uint64_t *fyd_ids;        /* ids na ordem de criação (pode ter mortos) */
    size_t fyd_qtd_ids, fyd_cap_ids;
    FydNoId **fyd_hash_id;
    size_t fyd_hash_id_tam;
    FydNoCampo **fyd_hash_campo;
    size_t fyd_hash_campo_tam;
    size_t fyd_qtd_nos_campo;
    int fyd_colunas_indexadas[64];
    int fyd_em_lote;
    uint64_t fyd_lote_inicio;
};

static uint64_t fyd_hash_texto(const char *fyd_s) {
    uint64_t fyd_h = 1469598103934665603ull;
    while (*fyd_s) { fyd_h ^= (unsigned char)*fyd_s++; fyd_h *= 1099511628211ull; }
    return fyd_h;
}

static int fyd_hash_id_criar(FydTabelaCap *fyd_t, size_t fyd_tam) {
    free(fyd_t->fyd_hash_id);
    fyd_t->fyd_hash_id = (FydNoId **)calloc(fyd_tam, sizeof(FydNoId *));
    if (!fyd_t->fyd_hash_id) return -1;
    fyd_t->fyd_hash_id_tam = fyd_tam;
    return 0;
}

static FydNoId *fyd_hash_id_buscar(FydTabelaCap *fyd_t, uint64_t fyd_id) {
    if (!fyd_t->fyd_hash_id) return NULL;
    size_t fyd_pos = (size_t)((fyd_id * 11400714819323198485ull) % fyd_t->fyd_hash_id_tam);
    for (FydNoId *fyd_no = fyd_t->fyd_hash_id[fyd_pos]; fyd_no; fyd_no = fyd_no->fyd_prox)
        if (fyd_no->fyd_id == fyd_id) return fyd_no;
    return NULL;
}

static int fyd_hash_id_por(FydTabelaCap *fyd_t, uint64_t fyd_id, size_t fyd_entrada) {
    FydNoId *fyd_no = fyd_hash_id_buscar(fyd_t, fyd_id);
    if (fyd_no) { fyd_no->fyd_entrada = fyd_entrada; return 0; }
    if (!fyd_t->fyd_hash_id && fyd_hash_id_criar(fyd_t, 1024) != 0) return -1;
    /* cresce quando a carga passa de ~2 por balde */
    if (fyd_t->fyd_qtd_ids > fyd_t->fyd_hash_id_tam * 2) {
        size_t fyd_novo_tam = fyd_t->fyd_hash_id_tam * 2;
        FydNoId **fyd_novo = (FydNoId **)calloc(fyd_novo_tam, sizeof(FydNoId *));
        if (fyd_novo) {
            for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_hash_id_tam; fyd_i++) {
                FydNoId *fyd_atual = fyd_t->fyd_hash_id[fyd_i];
                while (fyd_atual) {
                    FydNoId *fyd_prox = fyd_atual->fyd_prox;
                    size_t fyd_pos = (size_t)((fyd_atual->fyd_id * 11400714819323198485ull) % fyd_novo_tam);
                    fyd_atual->fyd_prox = fyd_novo[fyd_pos];
                    fyd_novo[fyd_pos] = fyd_atual;
                    fyd_atual = fyd_prox;
                }
            }
            free(fyd_t->fyd_hash_id);
            fyd_t->fyd_hash_id = fyd_novo;
            fyd_t->fyd_hash_id_tam = fyd_novo_tam;
        }
    }
    fyd_no = (FydNoId *)malloc(sizeof(FydNoId));
    if (!fyd_no) return -1;
    fyd_no->fyd_id = fyd_id;
    fyd_no->fyd_entrada = fyd_entrada;
    size_t fyd_pos = (size_t)((fyd_id * 11400714819323198485ull) % fyd_t->fyd_hash_id_tam);
    fyd_no->fyd_prox = fyd_t->fyd_hash_id[fyd_pos];
    fyd_t->fyd_hash_id[fyd_pos] = fyd_no;
    return 0;
}

static void fyd_hash_campo_limpar(FydTabelaCap *fyd_t) {
    if (fyd_t->fyd_hash_campo) {
        for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_hash_campo_tam; fyd_i++) {
            FydNoCampo *fyd_no = fyd_t->fyd_hash_campo[fyd_i];
            while (fyd_no) {
                FydNoCampo *fyd_prox = fyd_no->fyd_prox;
                free(fyd_no->fyd_chave); free(fyd_no->fyd_ids); free(fyd_no);
                fyd_no = fyd_prox;
            }
        }
        free(fyd_t->fyd_hash_campo);
        fyd_t->fyd_hash_campo = NULL;
        fyd_t->fyd_hash_campo_tam = 0;
        fyd_t->fyd_qtd_nos_campo = 0;
    }
    memset(fyd_t->fyd_colunas_indexadas, 0, sizeof fyd_t->fyd_colunas_indexadas);
}

static FydNoCampo *fyd_hash_campo_no(FydTabelaCap *fyd_t, const char *fyd_chave, int fyd_criar) {
    if (!fyd_t->fyd_hash_campo) {
        if (!fyd_criar) return NULL;
        fyd_t->fyd_hash_campo_tam = 4096;
        fyd_t->fyd_hash_campo = (FydNoCampo **)calloc(fyd_t->fyd_hash_campo_tam, sizeof(FydNoCampo *));
        if (!fyd_t->fyd_hash_campo) return NULL;
    }
    size_t fyd_pos = (size_t)(fyd_hash_texto(fyd_chave) % fyd_t->fyd_hash_campo_tam);
    for (FydNoCampo *fyd_no = fyd_t->fyd_hash_campo[fyd_pos]; fyd_no; fyd_no = fyd_no->fyd_prox)
        if (strcmp(fyd_no->fyd_chave, fyd_chave) == 0) return fyd_no;
    if (!fyd_criar) return NULL;
    if (fyd_t->fyd_qtd_nos_campo > fyd_t->fyd_hash_campo_tam * 2) {
        size_t fyd_novo_tam = fyd_t->fyd_hash_campo_tam * 2;
        FydNoCampo **fyd_novo = (FydNoCampo **)calloc(fyd_novo_tam, sizeof(FydNoCampo *));
        if (fyd_novo) {
            for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_hash_campo_tam; fyd_i++) {
                FydNoCampo *fyd_atual = fyd_t->fyd_hash_campo[fyd_i];
                while (fyd_atual) {
                    FydNoCampo *fyd_prox = fyd_atual->fyd_prox;
                    size_t fyd_np = (size_t)(fyd_hash_texto(fyd_atual->fyd_chave) % fyd_novo_tam);
                    fyd_atual->fyd_prox = fyd_novo[fyd_np];
                    fyd_novo[fyd_np] = fyd_atual;
                    fyd_atual = fyd_prox;
                }
            }
            free(fyd_t->fyd_hash_campo);
            fyd_t->fyd_hash_campo = fyd_novo;
            fyd_t->fyd_hash_campo_tam = fyd_novo_tam;
            fyd_pos = (size_t)(fyd_hash_texto(fyd_chave) % fyd_t->fyd_hash_campo_tam);
        }
    }
    FydNoCampo *fyd_no = (FydNoCampo *)calloc(1, sizeof(FydNoCampo));
    if (!fyd_no) return NULL;
    fyd_no->fyd_chave = (char *)malloc(strlen(fyd_chave) + 1);
    if (!fyd_no->fyd_chave) { free(fyd_no); return NULL; }
    strcpy(fyd_no->fyd_chave, fyd_chave);
    fyd_no->fyd_prox = fyd_t->fyd_hash_campo[fyd_pos];
    fyd_t->fyd_hash_campo[fyd_pos] = fyd_no;
    fyd_t->fyd_qtd_nos_campo++;
    return fyd_no;
}

static void fyd_campo_chave(char *fyd_destino, size_t fyd_tam, int fyd_coluna, const char *fyd_valor) {
    snprintf(fyd_destino, fyd_tam, "%d\x1f%s", fyd_coluna, fyd_valor);
}

static int fyd_campo_adicionar(FydTabelaCap *fyd_t, int fyd_coluna, const char *fyd_valor, uint64_t fyd_id) {
    char fyd_chave[8192];
    if (strlen(fyd_valor) > 8000) return 0; /* valor gigante: busca cai para varredura */
    fyd_campo_chave(fyd_chave, sizeof fyd_chave, fyd_coluna, fyd_valor);
    FydNoCampo *fyd_no = fyd_hash_campo_no(fyd_t, fyd_chave, 1);
    if (!fyd_no) return -1;
    for (size_t fyd_i = 0; fyd_i < fyd_no->fyd_qtd; fyd_i++)
        if (fyd_no->fyd_ids[fyd_i] == fyd_id) return 0;
    if (fyd_no->fyd_qtd == fyd_no->fyd_cap) {
        size_t fyd_nova = fyd_no->fyd_cap ? fyd_no->fyd_cap * 2 : 4;
        uint64_t *fyd_ids = (uint64_t *)realloc(fyd_no->fyd_ids, fyd_nova * sizeof(uint64_t));
        if (!fyd_ids) return -1;
        fyd_no->fyd_ids = fyd_ids;
        fyd_no->fyd_cap = fyd_nova;
    }
    fyd_no->fyd_ids[fyd_no->fyd_qtd++] = fyd_id;
    return 0;
}

static void fyd_campo_remover(FydTabelaCap *fyd_t, int fyd_coluna, const char *fyd_valor, uint64_t fyd_id) {
    char fyd_chave[8192];
    if (strlen(fyd_valor) > 8000) return;
    fyd_campo_chave(fyd_chave, sizeof fyd_chave, fyd_coluna, fyd_valor);
    FydNoCampo *fyd_no = fyd_hash_campo_no(fyd_t, fyd_chave, 0);
    if (!fyd_no) return;
    for (size_t fyd_i = 0; fyd_i < fyd_no->fyd_qtd; fyd_i++) {
        if (fyd_no->fyd_ids[fyd_i] == fyd_id) {
            fyd_no->fyd_ids[fyd_i] = fyd_no->fyd_ids[fyd_no->fyd_qtd - 1];
            fyd_no->fyd_qtd--;
            return;
        }
    }
}

/* Divide payload codificado em campos decodificados (malloc por campo). */
static int fyd_dividir_payload(const char *fyd_payload, char ***fyd_valores) {
    int fyd_qtd = 1;
    for (const char *fyd_p = fyd_payload; *fyd_p; fyd_p++) if (*fyd_p == '|') fyd_qtd++;
    char **fyd_v = (char **)calloc((size_t)fyd_qtd, sizeof(char *));
    if (!fyd_v) return -1;
    const char *fyd_inicio = fyd_payload;
    int fyd_idx = 0;
    for (const char *fyd_p = fyd_payload; ; fyd_p++) {
        if (*fyd_p == '|' || *fyd_p == '\0') {
            size_t fyd_len = (size_t)(fyd_p - fyd_inicio);
            char *fyd_bruto = (char *)malloc(fyd_len + 1);
            if (!fyd_bruto) { for (int fyd_i = 0; fyd_i < fyd_idx; fyd_i++) free(fyd_v[fyd_i]); free(fyd_v); return -1; }
            memcpy(fyd_bruto, fyd_inicio, fyd_len);
            fyd_bruto[fyd_len] = '\0';
            /* decodifica %XX no lugar */
            char *fyd_out = fyd_bruto;
            for (char *fyd_in = fyd_bruto; *fyd_in; fyd_in++) {
                if (*fyd_in == '%' && fyd_in[1] && fyd_in[2]) {
                    char fyd_hex[3] = {fyd_in[1], fyd_in[2], 0};
                    char *fyd_fim = NULL;
                    long fyd_val = strtol(fyd_hex, &fyd_fim, 16);
                    if (fyd_fim && *fyd_fim == '\0') { *fyd_out++ = (char)fyd_val; fyd_in += 2; continue; }
                }
                *fyd_out++ = *fyd_in;
            }
            *fyd_out = '\0';
            fyd_v[fyd_idx++] = fyd_bruto;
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

static void fyd_indexar_payload(FydTabelaCap *fyd_t, uint64_t fyd_id,
                                const char *fyd_payload, int fyd_adicionar) {
    char **fyd_valores = NULL;
    int fyd_qtd = fyd_dividir_payload(fyd_payload, &fyd_valores);
    if (fyd_qtd < 0) return;
    for (int fyd_c = 0; fyd_c < fyd_qtd && fyd_c < 64; fyd_c++) {
        if (!fyd_t->fyd_colunas_indexadas[fyd_c]) continue;
        if (fyd_adicionar) fyd_campo_adicionar(fyd_t, fyd_c, fyd_valores[fyd_c], fyd_id);
        else fyd_campo_remover(fyd_t, fyd_c, fyd_valores[fyd_c], fyd_id);
    }
    fyd_liberar_valores(fyd_valores, fyd_qtd);
}

/* ── Cabeçalho e journal por operação ────────────────────────────────── */
static int fyd_escrever_cabecalho(FILE *fyd_f, const char *fyd_magic, uint64_t fyd_capacidade) {
    unsigned char fyd_cab[FYD_CAB_TAM];
    memset(fyd_cab, 0, sizeof fyd_cab);
    memcpy(fyd_cab, fyd_magic, 8);
    fyd_por_u32(fyd_cab + 8, 4);                 /* versão do formato */
    fyd_por_u32(fyd_cab + 12, FYD_CAB_TAM);
    fyd_por_u64(fyd_cab + 16, fyd_capacidade);
    fyd_por_u64(fyd_cab + 24, (uint64_t)time(NULL));
    fyd_por_u32(fyd_cab + 120, fyd_cap_crc32(fyd_cab, 120));
    if (fyd_fseek64(fyd_f, 0) != 0) return -1;
    if (fwrite(fyd_cab, 1, sizeof fyd_cab, fyd_f) != sizeof fyd_cab) return -1;
    fyd_fsync_arq(fyd_f);
    return 0;
}

static int fyd_ler_cabecalho(FILE *fyd_f, const char *fyd_magic, uint64_t *fyd_capacidade) {
    unsigned char fyd_cab[FYD_CAB_TAM];
    if (fyd_fseek64(fyd_f, 0) != 0) return -1;
    if (fread(fyd_cab, 1, sizeof fyd_cab, fyd_f) != sizeof fyd_cab) return -1;
    if (memcmp(fyd_cab, fyd_magic, 8) != 0) return -1;
    if (fyd_ler_u32(fyd_cab + 120) != fyd_cap_crc32(fyd_cab, 120)) return -1;
    if (fyd_capacidade) *fyd_capacidade = fyd_ler_u64(fyd_cab + 16);
    return 0;
}

/* Journal pequeno da operação: offset, tamanho total e CRC do registro.
 * Escrito e sincronizado ANTES de anexar; removido depois de confirmar. */
static int fyd_journal_op_escrever(const char *fyd_caminho, uint64_t fyd_offset,
                                   uint64_t fyd_tamanho, uint32_t fyd_crc) {
    char fyd_journal[1400];
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    FILE *fyd_f = fopen(fyd_journal, "wb");
    if (!fyd_f) return -1;
    unsigned char fyd_buf[32];
    memset(fyd_buf, 0, sizeof fyd_buf);
    memcpy(fyd_buf, "FYJ4", 4);
    fyd_por_u64(fyd_buf + 4, fyd_offset);
    fyd_por_u64(fyd_buf + 12, fyd_tamanho);
    fyd_por_u32(fyd_buf + 20, fyd_crc);
    fyd_por_u32(fyd_buf + 24, fyd_cap_crc32(fyd_buf, 24));
    int fyd_ok = fwrite(fyd_buf, 1, sizeof fyd_buf, fyd_f) == sizeof fyd_buf;
    fyd_fsync_arq(fyd_f);
    fclose(fyd_f);
#ifndef _WIN32
    chmod(fyd_journal, 0600);
#endif
    return fyd_ok ? 0 : -1;
}

static void fyd_journal_op_remover(const char *fyd_caminho) {
    char fyd_journal[1400];
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    remove(fyd_journal);
}

/* Recuperação: se sobrou journal, a operação só vale se o registro estiver
 * inteiro, com CRC certo e byte de confirmação ligado. Senão trunca. */
static int fyd_recuperar_journal(FILE *fyd_f, const char *fyd_caminho, uint64_t *fyd_fim) {
    char fyd_journal[1400];
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    FILE *fyd_j = fopen(fyd_journal, "rb");
    if (!fyd_j) return 0;
    unsigned char fyd_buf[32];
    size_t fyd_lido = fread(fyd_buf, 1, sizeof fyd_buf, fyd_j);
    fclose(fyd_j);
    if (fyd_lido != sizeof fyd_buf || memcmp(fyd_buf, "FYJ4", 4) != 0 ||
        fyd_ler_u32(fyd_buf + 24) != fyd_cap_crc32(fyd_buf, 24)) {
        /* journal ilegível: não dá para confiar na cauda; varredura decide */
        remove(fyd_journal);
        return 0;
    }
    uint64_t fyd_offset = fyd_ler_u64(fyd_buf + 4);
    uint64_t fyd_tamanho = fyd_ler_u64(fyd_buf + 12);
    uint32_t fyd_crc = fyd_ler_u32(fyd_buf + 20);
    int fyd_confirmado = 0;
    if (fyd_tamanho >= FYD_REC_TAM && fyd_offset >= FYD_CAB_TAM) {
        unsigned char fyd_cab[FYD_REC_TAM];
        if (fyd_fseek64(fyd_f, fyd_offset) == 0 &&
            fread(fyd_cab, 1, sizeof fyd_cab, fyd_f) == sizeof fyd_cab &&
            memcmp(fyd_cab, "FYR4", 4) == 0 && fyd_cab[5] == 1 &&
            fyd_ler_u32(fyd_cab + 24) == fyd_crc) {
            /* lote: tamanho pode cobrir vários registros; confere o fim */
            if (fyd_fseek64(fyd_f, fyd_offset + fyd_tamanho - 1) == 0 && fgetc(fyd_f) != EOF)
                fyd_confirmado = 1;
        }
    }
    if (!fyd_confirmado && fyd_offset >= FYD_CAB_TAM) {
        if (fyd_truncar_arq(fyd_f, fyd_offset) != 0) return -1;
        fyd_fsync_arq(fyd_f);
        if (*fyd_fim > fyd_offset) *fyd_fim = fyd_offset;
    }
    remove(fyd_journal);
    return 0;
}

static int fyd_registrar_entrada(FydTabelaCap *fyd_t, uint64_t fyd_id,
                                 uint64_t fyd_offset, uint32_t fyd_tam, int fyd_vivo) {
    if (fyd_t->fyd_qtd_entradas == fyd_t->fyd_cap_entradas) {
        size_t fyd_nova = fyd_t->fyd_cap_entradas ? fyd_t->fyd_cap_entradas * 2 : 1024;
        FydEntrada *fyd_e = (FydEntrada *)realloc(fyd_t->fyd_entradas, fyd_nova * sizeof(FydEntrada));
        if (!fyd_e) return -1;
        fyd_t->fyd_entradas = fyd_e;
        fyd_t->fyd_cap_entradas = fyd_nova;
    }
    FydNoId *fyd_existente = fyd_hash_id_buscar(fyd_t, fyd_id);
    size_t fyd_idx = fyd_t->fyd_qtd_entradas++;
    fyd_t->fyd_entradas[fyd_idx].fyd_id = fyd_id;
    fyd_t->fyd_entradas[fyd_idx].fyd_offset = fyd_offset;
    fyd_t->fyd_entradas[fyd_idx].fyd_tam = fyd_tam;
    fyd_t->fyd_entradas[fyd_idx].fyd_vivo = fyd_vivo;
    if (!fyd_existente) {
        if (fyd_t->fyd_qtd_ids == fyd_t->fyd_cap_ids) {
            size_t fyd_nova = fyd_t->fyd_cap_ids ? fyd_t->fyd_cap_ids * 2 : 1024;
            uint64_t *fyd_ids = (uint64_t *)realloc(fyd_t->fyd_ids, fyd_nova * sizeof(uint64_t));
            if (!fyd_ids) return -1;
            fyd_t->fyd_ids = fyd_ids;
            fyd_t->fyd_cap_ids = fyd_nova;
        }
        fyd_t->fyd_ids[fyd_t->fyd_qtd_ids++] = fyd_id;
    }
    return fyd_hash_id_por(fyd_t, fyd_id, fyd_idx);
}

static FydEntrada *fyd_entrada_de(FydTabelaCap *fyd_t, uint64_t fyd_id) {
    FydNoId *fyd_no = fyd_hash_id_buscar(fyd_t, fyd_id);
    if (!fyd_no) return NULL;
    return &fyd_t->fyd_entradas[fyd_no->fyd_entrada];
}

static int fyd_ler_payload(FydTabelaCap *fyd_t, FydEntrada *fyd_e, char **fyd_saida) {
    char *fyd_buf = (char *)malloc((size_t)fyd_e->fyd_tam + 1);
    if (!fyd_buf) return FYD_CAP_ERRO_IO;
    if (fyd_fseek64(fyd_t->fyd_arq, fyd_e->fyd_offset + FYD_REC_TAM) != 0 ||
        fread(fyd_buf, 1, fyd_e->fyd_tam, fyd_t->fyd_arq) != fyd_e->fyd_tam) {
        free(fyd_buf);
        return FYD_CAP_ERRO_IO;
    }
    fyd_buf[fyd_e->fyd_tam] = '\0';
    *fyd_saida = fyd_buf;
    return FYD_CAP_OK;
}

/* Varredura de abertura: valida registros, ignora cauda incompleta. */
static int fyd_varrer(FydTabelaCap *fyd_t) {
    uint64_t fyd_offset = FYD_CAB_TAM;
    uint64_t fyd_tam_arquivo = fyd_tamanho_arquivo(fyd_t->fyd_caminho);
    fyd_t->fyd_vivos = 0;
    fyd_t->fyd_proximo_id = 0;
    while (fyd_offset + FYD_REC_TAM <= fyd_tam_arquivo) {
        unsigned char fyd_cab[FYD_REC_TAM];
        if (fyd_fseek64(fyd_t->fyd_arq, fyd_offset) != 0) return FYD_CAP_ERRO_IO;
        if (fread(fyd_cab, 1, sizeof fyd_cab, fyd_t->fyd_arq) != sizeof fyd_cab) break;
        if (memcmp(fyd_cab, "FYR4", 4) != 0) break;
        unsigned char fyd_status = fyd_cab[4];
        unsigned char fyd_commit = fyd_cab[5];
        uint64_t fyd_id = fyd_ler_u64(fyd_cab + 8);
        uint32_t fyd_tam = fyd_ler_u32(fyd_cab + 16);
        uint32_t fyd_crc = fyd_ler_u32(fyd_cab + 24);
        if (fyd_tam > FYD_CAP_MAX_REGISTRO_BYTES) break;
        if (fyd_offset + FYD_REC_TAM + fyd_tam > fyd_tam_arquivo) break;
        char *fyd_payload = (char *)malloc((size_t)fyd_tam + 1);
        if (!fyd_payload) return FYD_CAP_ERRO_IO;
        if (fread(fyd_payload, 1, fyd_tam, fyd_t->fyd_arq) != fyd_tam) { free(fyd_payload); break; }
        fyd_payload[fyd_tam] = '\0';
        int fyd_valido = fyd_commit == 1 &&
            fyd_crc == fyd_crc_registro(fyd_id, fyd_status, fyd_payload, fyd_tam);
        free(fyd_payload);
        if (!fyd_valido) break; /* cauda não confirmada/corrompida: para aqui */
        FydEntrada *fyd_antiga = fyd_entrada_de(fyd_t, fyd_id);
        int fyd_era_vivo = fyd_antiga && fyd_antiga->fyd_vivo;
        int fyd_vivo = fyd_status == 1;
        if (fyd_registrar_entrada(fyd_t, fyd_id, fyd_offset, fyd_tam, fyd_vivo) != 0)
            return FYD_CAP_ERRO_IO;
        if (fyd_vivo && !fyd_era_vivo) fyd_t->fyd_vivos++;
        if (!fyd_vivo && fyd_era_vivo) fyd_t->fyd_vivos--;
        if (fyd_id >= fyd_t->fyd_proximo_id) fyd_t->fyd_proximo_id = fyd_id + 1;
        fyd_offset += FYD_REC_TAM + fyd_tam;
    }
    fyd_t->fyd_fim = fyd_offset;
    if (fyd_tam_arquivo > fyd_offset) {
        /* cauda incompleta de queda: corta para não confundir o futuro */
        if (fyd_truncar_arq(fyd_t->fyd_arq, fyd_offset) == 0) fyd_fsync_arq(fyd_t->fyd_arq);
    }
    return FYD_CAP_OK;
}

/* Retrato do índice: acelera abertura; qualquer dúvida = varredura. */
static void fyd_indice_salvar(FydTabelaCap *fyd_t) {
    char fyd_caminho[1400], fyd_tmp[1450];
    snprintf(fyd_caminho, sizeof fyd_caminho, "%s.idx", fyd_t->fyd_caminho);
    snprintf(fyd_tmp, sizeof fyd_tmp, "%s.tmp", fyd_caminho);
    FILE *fyd_f = fopen(fyd_tmp, "wb");
    if (!fyd_f) return;
    unsigned char fyd_cab[64];
    memset(fyd_cab, 0, sizeof fyd_cab);
    memcpy(fyd_cab, fyd_magic_indice, 8);
    fyd_por_u64(fyd_cab + 8, fyd_t->fyd_fim);
    fyd_por_u64(fyd_cab + 16, fyd_t->fyd_vivos);
    fyd_por_u64(fyd_cab + 24, (uint64_t)fyd_t->fyd_qtd_ids);
    fwrite(fyd_cab, 1, sizeof fyd_cab, fyd_f);
    uint32_t fyd_crc = fyd_cap_crc32(fyd_cab, sizeof fyd_cab);
    for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_qtd_ids; fyd_i++) {
        FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_t->fyd_ids[fyd_i]);
        if (!fyd_e) continue;
        unsigned char fyd_reg[32];
        memset(fyd_reg, 0, sizeof fyd_reg);
        fyd_por_u64(fyd_reg, fyd_e->fyd_id);
        fyd_por_u64(fyd_reg + 8, fyd_e->fyd_offset);
        fyd_por_u32(fyd_reg + 16, fyd_e->fyd_tam);
        fyd_reg[20] = fyd_e->fyd_vivo ? 1 : 0;
        fwrite(fyd_reg, 1, sizeof fyd_reg, fyd_f);
        fyd_crc ^= fyd_cap_crc32(fyd_reg, sizeof fyd_reg);
    }
    unsigned char fyd_rodape[8];
    fyd_por_u32(fyd_rodape, fyd_crc);
    fyd_por_u32(fyd_rodape + 4, 0x46594442u);
    fwrite(fyd_rodape, 1, sizeof fyd_rodape, fyd_f);
    fyd_fsync_arq(fyd_f);
    fclose(fyd_f);
    fyd_trocar_arquivo(fyd_tmp, fyd_caminho);
}

static int fyd_indice_carregar(FydTabelaCap *fyd_t) {
    char fyd_caminho[1400];
    snprintf(fyd_caminho, sizeof fyd_caminho, "%s.idx", fyd_t->fyd_caminho);
    uint64_t fyd_tam_dados = fyd_tamanho_arquivo(fyd_t->fyd_caminho);
    FILE *fyd_f = fopen(fyd_caminho, "rb");
    if (!fyd_f) return -1;
    unsigned char fyd_cab[64];
    if (fread(fyd_cab, 1, sizeof fyd_cab, fyd_f) != sizeof fyd_cab ||
        memcmp(fyd_cab, fyd_magic_indice, 8) != 0 ||
        fyd_ler_u64(fyd_cab + 8) != fyd_tam_dados) { fclose(fyd_f); return -1; }
    uint64_t fyd_vivos = fyd_ler_u64(fyd_cab + 16);
    uint64_t fyd_qtd = fyd_ler_u64(fyd_cab + 24);
    if (fyd_qtd > FYD_CAP_CAPACIDADE_MAXIMA) { fclose(fyd_f); return -1; }
    uint32_t fyd_crc = fyd_cap_crc32(fyd_cab, sizeof fyd_cab);
    for (uint64_t fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        unsigned char fyd_reg[32];
        if (fread(fyd_reg, 1, sizeof fyd_reg, fyd_f) != sizeof fyd_reg) { fclose(fyd_f); return -1; }
        fyd_crc ^= fyd_cap_crc32(fyd_reg, sizeof fyd_reg);
        uint64_t fyd_id = fyd_ler_u64(fyd_reg);
        uint64_t fyd_offset = fyd_ler_u64(fyd_reg + 8);
        uint32_t fyd_tam = fyd_ler_u32(fyd_reg + 16);
        if (fyd_offset + FYD_REC_TAM + fyd_tam > fyd_tam_dados) { fclose(fyd_f); return -1; }
        if (fyd_registrar_entrada(fyd_t, fyd_id, fyd_offset, fyd_tam, fyd_reg[20] == 1) != 0) {
            fclose(fyd_f); return -1;
        }
        if (fyd_id >= fyd_t->fyd_proximo_id) fyd_t->fyd_proximo_id = fyd_id + 1;
    }
    unsigned char fyd_rodape[8];
    int fyd_ok = fread(fyd_rodape, 1, sizeof fyd_rodape, fyd_f) == sizeof fyd_rodape &&
                 fyd_ler_u32(fyd_rodape) == fyd_crc && fyd_ler_u32(fyd_rodape + 4) == 0x46594442u;
    fclose(fyd_f);
    if (!fyd_ok) return -1;
    fyd_t->fyd_vivos = fyd_vivos;
    fyd_t->fyd_fim = fyd_tam_dados;
    return 0;
}

static void fyd_limpar_estado(FydTabelaCap *fyd_t) {
    if (fyd_t->fyd_hash_id) {
        for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_hash_id_tam; fyd_i++) {
            FydNoId *fyd_no = fyd_t->fyd_hash_id[fyd_i];
            while (fyd_no) { FydNoId *fyd_p = fyd_no->fyd_prox; free(fyd_no); fyd_no = fyd_p; }
        }
        free(fyd_t->fyd_hash_id);
        fyd_t->fyd_hash_id = NULL;
        fyd_t->fyd_hash_id_tam = 0;
    }
    fyd_hash_campo_limpar(fyd_t);
    free(fyd_t->fyd_entradas); fyd_t->fyd_entradas = NULL;
    free(fyd_t->fyd_ids); fyd_t->fyd_ids = NULL;
    fyd_t->fyd_qtd_entradas = fyd_t->fyd_cap_entradas = 0;
    fyd_t->fyd_qtd_ids = fyd_t->fyd_cap_ids = 0;
    fyd_t->fyd_vivos = 0;
    fyd_t->fyd_proximo_id = 0;
}

int fyd_cap_reconstruir_indice(FydTabelaCap *fyd_t) {
    char fyd_idx[1400];
    snprintf(fyd_idx, sizeof fyd_idx, "%s.idx", fyd_t->fyd_caminho);
    remove(fyd_idx);
    fyd_limpar_estado(fyd_t);
    int fyd_r = fyd_varrer(fyd_t);
    if (fyd_r == FYD_CAP_OK) fyd_indice_salvar(fyd_t);
    return fyd_r;
}

/* ── Migração do formato Fase 2 (slots fixos 512 bytes) ──────────────── */
static int fyd_migrar_legado(const char *fyd_caminho, uint64_t fyd_capacidade,
                             FydCapTransformar fyd_transformar, void *fyd_ctx,
                             char *fyd_erro, size_t fyd_tam_erro) {
    char fyd_backup[1400], fyd_tmp[1400], fyd_manifesto[1400];
    snprintf(fyd_backup, sizeof fyd_backup, "%s.fase2.bak", fyd_caminho);
    snprintf(fyd_tmp, sizeof fyd_tmp, "%s.migrando", fyd_caminho);
    snprintf(fyd_manifesto, sizeof fyd_manifesto, "%s.migracao.txt", fyd_caminho);
    if (fyd_tamanho_arquivo(fyd_backup) == 0 &&
        fyd_copiar_arquivo(fyd_caminho, fyd_backup) != 0) {
        snprintf(fyd_erro, fyd_tam_erro, "migracao: nao consegui fazer backup antes");
        return FYD_CAP_ERRO_IO;
    }
    /* lê o legado pelo núcleo Assembly, como a Fase 2 fazia */
#ifdef _WIN32
    int fyd_fd = _open(fyd_backup, _O_RDONLY | _O_BINARY);
#else
    int fyd_fd = open(fyd_backup, O_RDONLY);
#endif
    if (fyd_fd < 0) { snprintf(fyd_erro, fyd_tam_erro, "migracao: nao abriu backup"); return FYD_CAP_ERRO_IO; }
    fydb_definir_credenciais(0, 0);
    if (fydb_init(fyd_fd, 512, 4096) != FYDB_OK) {
        close(fyd_fd);
        snprintf(fyd_erro, fyd_tam_erro, "migracao: arquivo antigo nao reconhecido; nada foi alterado");
        return FYD_CAP_ERRO_PARAM;
    }
    int fyd_cap_legado = fydb_capacidade(fyd_fd);
    /* escreve o formato novo em arquivo temporário */
    remove(fyd_tmp);
    FydTabelaCap *fyd_nova = NULL;
    char fyd_erro_tmp[256] = "";
    if (fyd_cap_abrir(fyd_tmp, fyd_capacidade, NULL, NULL, &fyd_nova,
                      fyd_erro_tmp, sizeof fyd_erro_tmp) != FYD_CAP_OK) {
        close(fyd_fd);
        snprintf(fyd_erro, fyd_tam_erro, "migracao: %s", fyd_erro_tmp);
        return FYD_CAP_ERRO_IO;
    }
    uint64_t fyd_contagem = 0;
    uint32_t fyd_checksum = 0;
    int fyd_falhou = 0;
    if (fyd_cap_lote_iniciar(fyd_nova) != FYD_CAP_OK) fyd_falhou = 1;
    for (int fyd_i = 0; !fyd_falhou && fyd_i < fyd_cap_legado; fyd_i++) {
        char fyd_registro[513];
        memset(fyd_registro, 0, sizeof fyd_registro);
        if (fydb_ler(fyd_fd, fyd_i, fyd_registro) != FYDB_OK) continue;
        fyd_registro[512] = '\0';
        char *fyd_payload = fyd_registro;
        char *fyd_transformado = NULL;
        if (fyd_transformar) {
            fyd_transformado = fyd_transformar(fyd_registro, fyd_ctx);
            if (fyd_transformado) fyd_payload = fyd_transformado;
        }
        uint64_t fyd_id = 0;
        /* preserva o índice antigo como id, inclusive com buracos */
        if (fyd_cap_inserir_com_id(fyd_nova, (uint64_t)fyd_i, fyd_payload) != FYD_CAP_OK)
            fyd_falhou = 1;
        else {
            fyd_id = (uint64_t)fyd_i;
            (void)fyd_id;
            fyd_contagem++;
            fyd_checksum ^= fyd_cap_crc32(fyd_payload, strlen(fyd_payload)) + (uint32_t)fyd_i;
        }
        free(fyd_transformado);
    }
    close(fyd_fd);
    if (!fyd_falhou && fyd_cap_lote_confirmar(fyd_nova) != FYD_CAP_OK) fyd_falhou = 1;
    FydCapInfo fyd_info;
    fyd_cap_info(fyd_nova, &fyd_info);
    if (fyd_info.fyd_registros != fyd_contagem) fyd_falhou = 1;
    fyd_cap_fechar(fyd_nova);
    if (fyd_falhou) {
        remove(fyd_tmp);
        snprintf(fyd_erro, fyd_tam_erro,
                 "migracao falhou na conferencia; arquivo antigo mantido e backup em %s", fyd_backup);
        return FYD_CAP_ERRO_IO;
    }
    if (fyd_trocar_arquivo(fyd_tmp, fyd_caminho) != 0) {
        snprintf(fyd_erro, fyd_tam_erro, "migracao: nao trocou o arquivo; antigo mantido");
        return FYD_CAP_ERRO_IO;
    }
    FILE *fyd_m = fopen(fyd_manifesto, "w");
    if (fyd_m) {
        fprintf(fyd_m, "migracao Fase 2 -> Fase 3 (capacidade)\n");
        fprintf(fyd_m, "registros=%llu\n", (unsigned long long)fyd_contagem);
        fprintf(fyd_m, "checksum=%08x\n", fyd_checksum);
        fprintf(fyd_m, "backup=%s\n", fyd_backup);
        fprintf(fyd_m, "capacidade=%llu\n", (unsigned long long)fyd_capacidade);
        fclose(fyd_m);
    }
    return FYD_CAP_OK;
}

int fyd_cap_abrir(const char *fyd_caminho, uint64_t fyd_capacidade_inicial,
                  FydCapTransformar fyd_transformar, void *fyd_ctx,
                  FydTabelaCap **fyd_saida, char *fyd_erro, size_t fyd_tam_erro) {
    if (!fyd_caminho || !fyd_saida) return FYD_CAP_ERRO_PARAM;
    if (fyd_capacidade_inicial == 0) fyd_capacidade_inicial = FYD_CAP_CAPACIDADE_PADRAO;
    if (fyd_capacidade_inicial > FYD_CAP_CAPACIDADE_MAXIMA)
        fyd_capacidade_inicial = FYD_CAP_CAPACIDADE_MAXIMA;
    uint64_t fyd_tam = fyd_tamanho_arquivo(fyd_caminho);
    int fyd_migrada = 0;
    if (fyd_tam > 0) {
        FILE *fyd_f = fopen(fyd_caminho, "rb");
        unsigned char fyd_magic[8] = {0};
        if (fyd_f) { size_t fyd_l = fread(fyd_magic, 1, 8, fyd_f); (void)fyd_l; fclose(fyd_f); }
        if (memcmp(fyd_magic, fyd_magic_tabela, 8) != 0) {
            if (memcmp(fyd_magic, "FYDB", 4) == 0) {
                int fyd_r = fyd_migrar_legado(fyd_caminho, fyd_capacidade_inicial,
                                              fyd_transformar, fyd_ctx, fyd_erro, fyd_tam_erro);
                if (fyd_r != FYD_CAP_OK) return fyd_r;
                fyd_migrada = 1;
            } else {
                snprintf(fyd_erro, fyd_tam_erro, "arquivo de tabela nao reconhecido; nada foi alterado");
                return FYD_CAP_ERRO_PARAM;
            }
        }
    }
    FydTabelaCap *fyd_t = (FydTabelaCap *)calloc(1, sizeof(FydTabelaCap));
    if (!fyd_t) return FYD_CAP_ERRO_IO;
    snprintf(fyd_t->fyd_caminho, sizeof fyd_t->fyd_caminho, "%s", fyd_caminho);
    snprintf(fyd_t->fyd_caminho_blob, sizeof fyd_t->fyd_caminho_blob, "%s.blob", fyd_caminho);
    fyd_t->fyd_migrada = fyd_migrada;
    fyd_t->fyd_arq = fopen(fyd_caminho, "r+b");
    if (!fyd_t->fyd_arq) fyd_t->fyd_arq = fopen(fyd_caminho, "w+b");
    if (!fyd_t->fyd_arq) {
        snprintf(fyd_erro, fyd_tam_erro, "nao abriu arquivo da tabela");
        free(fyd_t);
        return FYD_CAP_ERRO_IO;
    }
#ifndef _WIN32
    chmod(fyd_caminho, 0600);
#endif
    fyd_tam = fyd_tamanho_arquivo(fyd_caminho);
    if (fyd_tam == 0) {
        if (fyd_escrever_cabecalho(fyd_t->fyd_arq, fyd_magic_tabela, fyd_capacidade_inicial) != 0) {
            snprintf(fyd_erro, fyd_tam_erro, "nao criou cabecalho da tabela");
            fclose(fyd_t->fyd_arq); free(fyd_t);
            return FYD_CAP_ERRO_IO;
        }
        fyd_t->fyd_capacidade = fyd_capacidade_inicial;
        fyd_t->fyd_fim = FYD_CAB_TAM;
    } else {
        uint64_t fyd_cap = 0;
        if (fyd_ler_cabecalho(fyd_t->fyd_arq, fyd_magic_tabela, &fyd_cap) != 0) {
            snprintf(fyd_erro, fyd_tam_erro, "cabecalho da tabela corrompido; nada foi alterado");
            fclose(fyd_t->fyd_arq); free(fyd_t);
            return FYD_CAP_ERRO_PARAM;
        }
        fyd_t->fyd_capacidade = fyd_cap ? fyd_cap : fyd_capacidade_inicial;
        uint64_t fyd_fim = fyd_tam;
        if (fyd_recuperar_journal(fyd_t->fyd_arq, fyd_caminho, &fyd_fim) != 0) {
            snprintf(fyd_erro, fyd_tam_erro, "falha ao recuperar journal da tabela");
            fclose(fyd_t->fyd_arq); free(fyd_t);
            return FYD_CAP_ERRO_IO;
        }
        if (fyd_indice_carregar(fyd_t) != 0) {
            fyd_limpar_estado(fyd_t);
            if (fyd_varrer(fyd_t) != FYD_CAP_OK) {
                snprintf(fyd_erro, fyd_tam_erro, "falha ao varrer tabela");
                fclose(fyd_t->fyd_arq); free(fyd_t);
                return FYD_CAP_ERRO_IO;
            }
            fyd_indice_salvar(fyd_t);
        }
    }
    *fyd_saida = fyd_t;
    return FYD_CAP_OK;
}

void fyd_cap_fechar(FydTabelaCap *fyd_t) {
    if (!fyd_t) return;
    fyd_indice_salvar(fyd_t);
    if (fyd_t->fyd_arq) fclose(fyd_t->fyd_arq);
    fyd_limpar_estado(fyd_t);
    free(fyd_t);
}

void fyd_cap_info(FydTabelaCap *fyd_t, FydCapInfo *fyd_info) {
    memset(fyd_info, 0, sizeof *fyd_info);
    if (!fyd_t) return;
    fyd_info->fyd_registros = fyd_t->fyd_vivos;
    fyd_info->fyd_capacidade = fyd_t->fyd_capacidade;
    fyd_info->fyd_arquivo_bytes = fyd_tamanho_arquivo(fyd_t->fyd_caminho);
    fyd_info->fyd_blob_bytes = fyd_tamanho_arquivo(fyd_t->fyd_caminho_blob);
    fyd_info->fyd_proximo_id = fyd_t->fyd_proximo_id;
    fyd_info->fyd_migrada = fyd_t->fyd_migrada;
    fyd_info->fyd_examinados = fyd_t->fyd_examinados;
}

int fyd_cap_definir_capacidade(FydTabelaCap *fyd_t, uint64_t fyd_capacidade) {
    if (!fyd_t || fyd_capacidade == 0 || fyd_capacidade > FYD_CAP_CAPACIDADE_MAXIMA)
        return FYD_CAP_ERRO_PARAM;
    if (fyd_capacidade < fyd_t->fyd_vivos) return FYD_CAP_ERRO_PARAM;
    if (fyd_escrever_cabecalho(fyd_t->fyd_arq, fyd_magic_tabela, fyd_capacidade) != 0)
        return FYD_CAP_ERRO_IO;
    fyd_t->fyd_capacidade = fyd_capacidade;
    return FYD_CAP_OK;
}

/* Anexa um registro com journal por operação (ou dentro do lote). */
static int fyd_anexar(FydTabelaCap *fyd_t, uint64_t fyd_id, unsigned char fyd_status,
                      const char *fyd_payload) {
    size_t fyd_tam = strlen(fyd_payload);
    if (fyd_tam > FYD_CAP_MAX_REGISTRO_BYTES) return FYD_CAP_MUITO_GRANDE;
    uint32_t fyd_crc = fyd_crc_registro(fyd_id, fyd_status, fyd_payload, fyd_tam);
    uint64_t fyd_offset = fyd_t->fyd_fim;
    if (!fyd_t->fyd_em_lote &&
        fyd_journal_op_escrever(fyd_t->fyd_caminho, fyd_offset,
                                FYD_REC_TAM + fyd_tam, fyd_crc) != 0)
        return FYD_CAP_ERRO_IO;
    unsigned char fyd_cab[FYD_REC_TAM];
    memset(fyd_cab, 0, sizeof fyd_cab);
    memcpy(fyd_cab, "FYR4", 4);
    fyd_cab[4] = fyd_status;
    fyd_cab[5] = fyd_t->fyd_em_lote ? 1 : 0; /* lote confirma no fim */
    fyd_por_u64(fyd_cab + 8, fyd_id);
    fyd_por_u32(fyd_cab + 16, (uint32_t)fyd_tam);
    fyd_por_u32(fyd_cab + 24, fyd_crc);
    fyd_por_u64(fyd_cab + 28, (uint64_t)time(NULL));
    if (fyd_fseek64(fyd_t->fyd_arq, fyd_offset) != 0 ||
        fwrite(fyd_cab, 1, sizeof fyd_cab, fyd_t->fyd_arq) != sizeof fyd_cab ||
        (fyd_tam && fwrite(fyd_payload, 1, fyd_tam, fyd_t->fyd_arq) != fyd_tam)) {
        if (!fyd_t->fyd_em_lote) {
            if (fyd_truncar_arq(fyd_t->fyd_arq, fyd_offset) != 0) { /* journal recupera */ }
            fyd_journal_op_remover(fyd_t->fyd_caminho);
        }
        return FYD_CAP_ERRO_IO;
    }
    if (!fyd_t->fyd_em_lote) {
        fyd_fsync_arq(fyd_t->fyd_arq);
        /* liga o byte de confirmação: a operação passa a valer */
        if (fyd_fseek64(fyd_t->fyd_arq, fyd_offset + 5) != 0 || fputc(1, fyd_t->fyd_arq) == EOF)
            return FYD_CAP_ERRO_IO;
        fyd_fsync_arq(fyd_t->fyd_arq);
        fyd_journal_op_remover(fyd_t->fyd_caminho);
    }
    fyd_t->fyd_fim = fyd_offset + FYD_REC_TAM + fyd_tam;
    FydEntrada *fyd_antiga = fyd_entrada_de(fyd_t, fyd_id);
    int fyd_era_vivo = fyd_antiga && fyd_antiga->fyd_vivo;
    char *fyd_payload_antigo = NULL;
    if (fyd_era_vivo) fyd_ler_payload(fyd_t, fyd_antiga, &fyd_payload_antigo);
    if (fyd_registrar_entrada(fyd_t, fyd_id, fyd_offset, (uint32_t)fyd_tam, fyd_status == 1) != 0) {
        free(fyd_payload_antigo);
        return FYD_CAP_ERRO_IO;
    }
    if (fyd_payload_antigo) {
        fyd_indexar_payload(fyd_t, fyd_id, fyd_payload_antigo, 0);
        free(fyd_payload_antigo);
    }
    if (fyd_status == 1) {
        fyd_indexar_payload(fyd_t, fyd_id, fyd_payload, 1);
        if (!fyd_era_vivo) fyd_t->fyd_vivos++;
    } else if (fyd_era_vivo) {
        fyd_t->fyd_vivos--;
    }
    if (fyd_id >= fyd_t->fyd_proximo_id) fyd_t->fyd_proximo_id = fyd_id + 1;
    return FYD_CAP_OK;
}

int fyd_cap_inserir_com_id(FydTabelaCap *fyd_t, uint64_t fyd_id, const char *fyd_payload) {
    if (!fyd_t || !fyd_payload) return FYD_CAP_ERRO_PARAM;
    FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_id);
    if (fyd_e && fyd_e->fyd_vivo) return FYD_CAP_ERRO_PARAM;
    if (fyd_t->fyd_vivos >= fyd_t->fyd_capacidade) return FYD_CAP_CHEIO;
    return fyd_anexar(fyd_t, fyd_id, 1, fyd_payload);
}

int fyd_cap_inserir(FydTabelaCap *fyd_t, const char *fyd_payload, uint64_t *fyd_id) {
    if (!fyd_t || !fyd_payload) return FYD_CAP_ERRO_PARAM;
    if (strlen(fyd_payload) > FYD_CAP_MAX_REGISTRO_BYTES) return FYD_CAP_MUITO_GRANDE;
    if (fyd_t->fyd_vivos >= fyd_t->fyd_capacidade) return FYD_CAP_CHEIO;
    uint64_t fyd_novo = fyd_t->fyd_proximo_id;
    int fyd_r = fyd_anexar(fyd_t, fyd_novo, 1, fyd_payload);
    if (fyd_r == FYD_CAP_OK && fyd_id) *fyd_id = fyd_novo;
    return fyd_r;
}

int fyd_cap_atualizar(FydTabelaCap *fyd_t, uint64_t fyd_id, const char *fyd_payload) {
    if (!fyd_t || !fyd_payload) return FYD_CAP_ERRO_PARAM;
    FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_id);
    if (!fyd_e || !fyd_e->fyd_vivo) return FYD_CAP_NAO_ENCONTRADO;
    return fyd_anexar(fyd_t, fyd_id, 1, fyd_payload);
}

int fyd_cap_remover(FydTabelaCap *fyd_t, uint64_t fyd_id) {
    if (!fyd_t) return FYD_CAP_ERRO_PARAM;
    FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_id);
    if (!fyd_e || !fyd_e->fyd_vivo) return FYD_CAP_NAO_ENCONTRADO;
    return fyd_anexar(fyd_t, fyd_id, 2, "");
}

int fyd_cap_ler(FydTabelaCap *fyd_t, uint64_t fyd_id, char **fyd_payload) {
    if (!fyd_t || !fyd_payload) return FYD_CAP_ERRO_PARAM;
    FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_id);
    if (!fyd_e || !fyd_e->fyd_vivo) return FYD_CAP_NAO_ENCONTRADO;
    fyd_t->fyd_examinados = 1;
    return fyd_ler_payload(fyd_t, fyd_e, fyd_payload);
}

int fyd_cap_iterar(FydTabelaCap *fyd_t, FydCapVisitar fyd_visitar, void *fyd_ctx) {
    if (!fyd_t || !fyd_visitar) return FYD_CAP_ERRO_PARAM;
    uint64_t fyd_examinados = 0;
    for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_qtd_ids; fyd_i++) {
        FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_t->fyd_ids[fyd_i]);
        if (!fyd_e || !fyd_e->fyd_vivo) continue;
        char *fyd_payload = NULL;
        if (fyd_ler_payload(fyd_t, fyd_e, &fyd_payload) != FYD_CAP_OK) return FYD_CAP_ERRO_IO;
        fyd_examinados++;
        int fyd_r = fyd_visitar(fyd_e->fyd_id, fyd_payload, strlen(fyd_payload), fyd_ctx);
        free(fyd_payload);
        if (fyd_r != 0) break;
    }
    fyd_t->fyd_examinados = fyd_examinados;
    return FYD_CAP_OK;
}

static char *fyd_valor_campo(const char *fyd_payload, int fyd_coluna) {
    const char *fyd_inicio = fyd_payload;
    int fyd_atual = 0;
    for (const char *fyd_p = fyd_payload; ; fyd_p++) {
        if (*fyd_p == '|' || *fyd_p == '\0') {
            if (fyd_atual == fyd_coluna) {
                size_t fyd_len = (size_t)(fyd_p - fyd_inicio);
                char *fyd_bruto = (char *)malloc(fyd_len + 1);
                if (!fyd_bruto) return NULL;
                memcpy(fyd_bruto, fyd_inicio, fyd_len);
                fyd_bruto[fyd_len] = '\0';
                char *fyd_out = fyd_bruto;
                for (char *fyd_in = fyd_bruto; *fyd_in; fyd_in++) {
                    if (*fyd_in == '%' && fyd_in[1] && fyd_in[2]) {
                        char fyd_hex[3] = {fyd_in[1], fyd_in[2], 0};
                        char *fyd_fim = NULL;
                        long fyd_val = strtol(fyd_hex, &fyd_fim, 16);
                        if (fyd_fim && *fyd_fim == '\0') { *fyd_out++ = (char)fyd_val; fyd_in += 2; continue; }
                    }
                    *fyd_out++ = *fyd_in;
                }
                *fyd_out = '\0';
                return fyd_bruto;
            }
            if (*fyd_p == '\0') return NULL;
            fyd_atual++;
            fyd_inicio = fyd_p + 1;
        }
    }
}

static int fyd_construir_indice_campo(FydTabelaCap *fyd_t, int fyd_coluna) {
    if (fyd_coluna < 0 || fyd_coluna >= 64) return FYD_CAP_ERRO_PARAM;
    if (fyd_t->fyd_colunas_indexadas[fyd_coluna]) return FYD_CAP_OK;
    fyd_t->fyd_colunas_indexadas[fyd_coluna] = 1;
    for (size_t fyd_i = 0; fyd_i < fyd_t->fyd_qtd_ids; fyd_i++) {
        FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_t->fyd_ids[fyd_i]);
        if (!fyd_e || !fyd_e->fyd_vivo) continue;
        char *fyd_payload = NULL;
        if (fyd_ler_payload(fyd_t, fyd_e, &fyd_payload) != FYD_CAP_OK) return FYD_CAP_ERRO_IO;
        char *fyd_valor = fyd_valor_campo(fyd_payload, fyd_coluna);
        if (fyd_valor) {
            fyd_campo_adicionar(fyd_t, fyd_coluna, fyd_valor, fyd_e->fyd_id);
            free(fyd_valor);
        }
        free(fyd_payload);
    }
    return FYD_CAP_OK;
}

int fyd_cap_buscar_campo(FydTabelaCap *fyd_t, int fyd_coluna, const char *fyd_valor,
                         FydCapVisitar fyd_visitar, void *fyd_ctx) {
    if (!fyd_t || !fyd_valor || !fyd_visitar) return FYD_CAP_ERRO_PARAM;
    if (strlen(fyd_valor) > 8000) {
        /* valor gigante não entra no índice: varredura honesta */
        return fyd_cap_iterar(fyd_t, fyd_visitar, fyd_ctx);
    }
    int fyd_r = fyd_construir_indice_campo(fyd_t, fyd_coluna);
    if (fyd_r != FYD_CAP_OK) return fyd_r;
    char fyd_chave[8192];
    fyd_campo_chave(fyd_chave, sizeof fyd_chave, fyd_coluna, fyd_valor);
    FydNoCampo *fyd_no = fyd_hash_campo_no(fyd_t, fyd_chave, 0);
    fyd_t->fyd_examinados = 0;
    if (!fyd_no) return FYD_CAP_OK;
    /* copia ids: o visitante pode remover/atualizar durante a visita */
    size_t fyd_qtd = fyd_no->fyd_qtd;
    uint64_t *fyd_ids = (uint64_t *)malloc((fyd_qtd ? fyd_qtd : 1) * sizeof(uint64_t));
    if (!fyd_ids) return FYD_CAP_ERRO_IO;
    memcpy(fyd_ids, fyd_no->fyd_ids, fyd_qtd * sizeof(uint64_t));
    for (size_t fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_ids[fyd_i]);
        if (!fyd_e || !fyd_e->fyd_vivo) continue;
        char *fyd_payload = NULL;
        if (fyd_ler_payload(fyd_t, fyd_e, &fyd_payload) != FYD_CAP_OK) { free(fyd_ids); return FYD_CAP_ERRO_IO; }
        fyd_t->fyd_examinados++;
        int fyd_vr = fyd_visitar(fyd_e->fyd_id, fyd_payload, strlen(fyd_payload), fyd_ctx);
        free(fyd_payload);
        if (fyd_vr != 0) break;
    }
    free(fyd_ids);
    return FYD_CAP_OK;
}

int fyd_cap_lote_iniciar(FydTabelaCap *fyd_t) {
    if (!fyd_t || fyd_t->fyd_em_lote) return FYD_CAP_ERRO_PARAM;
    /* journal do lote: offset inicial; tamanho/CRC fecham na confirmação.
     * Se cair antes, a recuperação trunca tudo a partir do offset. */
    if (fyd_journal_op_escrever(fyd_t->fyd_caminho, fyd_t->fyd_fim, 0, 0) != 0)
        return FYD_CAP_ERRO_IO;
    fyd_t->fyd_em_lote = 1;
    fyd_t->fyd_lote_inicio = fyd_t->fyd_fim;
    return FYD_CAP_OK;
}

int fyd_cap_lote_confirmar(FydTabelaCap *fyd_t) {
    if (!fyd_t || !fyd_t->fyd_em_lote) return FYD_CAP_ERRO_PARAM;
    fyd_fsync_arq(fyd_t->fyd_arq);
    /* marca o journal como confirmado antes de remover: se cair entre
     * confirmar e remover, a recuperação mantém o lote inteiro. */
    if (fyd_t->fyd_fim > fyd_t->fyd_lote_inicio) {
        unsigned char fyd_cab[FYD_REC_TAM];
        uint32_t fyd_crc = 0;
        if (fyd_fseek64(fyd_t->fyd_arq, fyd_t->fyd_lote_inicio) == 0 &&
            fread(fyd_cab, 1, sizeof fyd_cab, fyd_t->fyd_arq) == sizeof fyd_cab)
            fyd_crc = fyd_ler_u32(fyd_cab + 24);
        fyd_journal_op_escrever(fyd_t->fyd_caminho, fyd_t->fyd_lote_inicio,
                                fyd_t->fyd_fim - fyd_t->fyd_lote_inicio, fyd_crc);
    }
    fyd_t->fyd_em_lote = 0;
    fyd_journal_op_remover(fyd_t->fyd_caminho);
    return FYD_CAP_OK;
}

/* ── Blob separado ───────────────────────────────────────────────────── */
static FILE *fyd_blob_abrir(FydTabelaCap *fyd_t, int fyd_criar) {
    FILE *fyd_f = fopen(fyd_t->fyd_caminho_blob, "r+b");
    if (!fyd_f && fyd_criar) {
        fyd_f = fopen(fyd_t->fyd_caminho_blob, "w+b");
        if (fyd_f) {
            fyd_escrever_cabecalho(fyd_f, fyd_magic_blob, 0);
#ifndef _WIN32
            chmod(fyd_t->fyd_caminho_blob, 0600);
#endif
        }
    }
    return fyd_f;
}

static char *fyd_codificar_valor(const char *fyd_valor) {
    static const char *fyd_hex = "0123456789ABCDEF";
    size_t fyd_tam = strlen(fyd_valor);
    char *fyd_out = (char *)malloc(fyd_tam * 3 + 1);
    if (!fyd_out) return NULL;
    size_t fyd_o = 0;
    for (size_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++) {
        unsigned char fyd_c = (unsigned char)fyd_valor[fyd_i];
        if ((fyd_c >= 'a' && fyd_c <= 'z') || (fyd_c >= 'A' && fyd_c <= 'Z') ||
            (fyd_c >= '0' && fyd_c <= '9') || fyd_c == '-' || fyd_c == '_' || fyd_c == '.')
            fyd_out[fyd_o++] = (char)fyd_c;
        else {
            fyd_out[fyd_o++] = '%';
            fyd_out[fyd_o++] = fyd_hex[fyd_c >> 4];
            fyd_out[fyd_o++] = fyd_hex[fyd_c & 15];
        }
    }
    fyd_out[fyd_o] = '\0';
    return fyd_out;
}

int fyd_cap_blob_gravar(FydTabelaCap *fyd_t, uint64_t fyd_id, int fyd_coluna,
                        const unsigned char *fyd_dados, size_t fyd_tam,
                        char *fyd_token, size_t fyd_tam_token) {
    if (!fyd_t || !fyd_dados || fyd_coluna < 0) return FYD_CAP_ERRO_PARAM;
    if (fyd_tam > FYD_CAP_MAX_BLOB_BYTES) return FYD_CAP_MUITO_GRANDE;
    char *fyd_payload = NULL;
    if (fyd_cap_ler(fyd_t, fyd_id, &fyd_payload) != FYD_CAP_OK) return FYD_CAP_NAO_ENCONTRADO;
    char **fyd_valores = NULL;
    int fyd_qtd = fyd_dividir_payload(fyd_payload, &fyd_valores);
    free(fyd_payload);
    if (fyd_qtd < 0 || fyd_coluna >= fyd_qtd) {
        fyd_liberar_valores(fyd_valores, fyd_qtd > 0 ? fyd_qtd : 0);
        return FYD_CAP_ERRO_PARAM;
    }
    FILE *fyd_blob = fyd_blob_abrir(fyd_t, 1);
    if (!fyd_blob) { fyd_liberar_valores(fyd_valores, fyd_qtd); return FYD_CAP_ERRO_IO; }
    uint64_t fyd_fim_blob = fyd_tamanho_arquivo(fyd_t->fyd_caminho_blob);
    if (fyd_fim_blob < FYD_CAB_TAM) fyd_fim_blob = FYD_CAB_TAM;
    uint64_t fyd_blob_id = fyd_fim_blob; /* offset serve de id único e estável */
    uint32_t fyd_crc = fyd_cap_crc32(fyd_dados, fyd_tam);
    if (fyd_journal_op_escrever(fyd_t->fyd_caminho_blob, fyd_fim_blob,
                                FYD_REC_TAM + fyd_tam, fyd_crc) != 0) {
        fclose(fyd_blob); fyd_liberar_valores(fyd_valores, fyd_qtd);
        return FYD_CAP_ERRO_IO;
    }
    unsigned char fyd_cab[FYD_REC_TAM];
    memset(fyd_cab, 0, sizeof fyd_cab);
    memcpy(fyd_cab, "FYB4", 4);
    fyd_cab[4] = 1;
    fyd_cab[5] = 0;
    fyd_por_u64(fyd_cab + 8, fyd_blob_id);
    fyd_por_u32(fyd_cab + 16, (uint32_t)fyd_tam);
    fyd_por_u32(fyd_cab + 24, fyd_crc);
    fyd_por_u64(fyd_cab + 28, (uint64_t)time(NULL));
    int fyd_ok = fyd_fseek64(fyd_blob, fyd_fim_blob) == 0 &&
                 fwrite(fyd_cab, 1, sizeof fyd_cab, fyd_blob) == sizeof fyd_cab &&
                 (fyd_tam == 0 || fwrite(fyd_dados, 1, fyd_tam, fyd_blob) == fyd_tam);
    if (fyd_ok) {
        fyd_fsync_arq(fyd_blob);
        fyd_ok = fyd_fseek64(fyd_blob, fyd_fim_blob + 5) == 0 && fputc(1, fyd_blob) != EOF;
        fyd_fsync_arq(fyd_blob);
    }
    fclose(fyd_blob);
    if (!fyd_ok) {
        fyd_journal_op_remover(fyd_t->fyd_caminho_blob);
        fyd_liberar_valores(fyd_valores, fyd_qtd);
        return FYD_CAP_ERRO_IO;
    }
    fyd_journal_op_remover(fyd_t->fyd_caminho_blob);
    char fyd_token_bruto[128];
    snprintf(fyd_token_bruto, sizeof fyd_token_bruto, "@blob:%llu:%llu:%08x",
             (unsigned long long)fyd_blob_id, (unsigned long long)fyd_tam, fyd_crc);
    if (fyd_token) snprintf(fyd_token, fyd_tam_token, "%s", fyd_token_bruto);
    free(fyd_valores[fyd_coluna]);
    fyd_valores[fyd_coluna] = (char *)malloc(strlen(fyd_token_bruto) + 1);
    if (!fyd_valores[fyd_coluna]) { fyd_liberar_valores(fyd_valores, fyd_qtd); return FYD_CAP_ERRO_IO; }
    strcpy(fyd_valores[fyd_coluna], fyd_token_bruto);
    /* remonta o payload codificado */
    size_t fyd_total = 1;
    char **fyd_cod = (char **)calloc((size_t)fyd_qtd, sizeof(char *));
    if (!fyd_cod) { fyd_liberar_valores(fyd_valores, fyd_qtd); return FYD_CAP_ERRO_IO; }
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        fyd_cod[fyd_i] = fyd_codificar_valor(fyd_valores[fyd_i]);
        if (!fyd_cod[fyd_i]) {
            for (int fyd_j = 0; fyd_j < fyd_i; fyd_j++) free(fyd_cod[fyd_j]);
            free(fyd_cod); fyd_liberar_valores(fyd_valores, fyd_qtd);
            return FYD_CAP_ERRO_IO;
        }
        fyd_total += strlen(fyd_cod[fyd_i]) + 1;
    }
    char *fyd_novo = (char *)malloc(fyd_total);
    if (!fyd_novo) {
        for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) free(fyd_cod[fyd_i]);
        free(fyd_cod); fyd_liberar_valores(fyd_valores, fyd_qtd);
        return FYD_CAP_ERRO_IO;
    }
    fyd_novo[0] = '\0';
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        if (fyd_i) strcat(fyd_novo, "|");
        strcat(fyd_novo, fyd_cod[fyd_i]);
        free(fyd_cod[fyd_i]);
    }
    free(fyd_cod);
    fyd_liberar_valores(fyd_valores, fyd_qtd);
    int fyd_r = fyd_cap_atualizar(fyd_t, fyd_id, fyd_novo);
    free(fyd_novo);
    return fyd_r;
}

int fyd_cap_blob_ler(FydTabelaCap *fyd_t, const char *fyd_token,
                     unsigned char **fyd_dados, size_t *fyd_tam, uint32_t *fyd_crc) {
    if (!fyd_t || !fyd_token || !fyd_dados || !fyd_tam) return FYD_CAP_ERRO_PARAM;
    unsigned long long fyd_blob_id = 0, fyd_tamanho = 0;
    unsigned int fyd_crc_token = 0;
    if (sscanf(fyd_token, "@blob:%llu:%llu:%x", &fyd_blob_id, &fyd_tamanho, &fyd_crc_token) != 3)
        return FYD_CAP_ERRO_PARAM;
    if (fyd_tamanho > FYD_CAP_MAX_BLOB_BYTES) return FYD_CAP_MUITO_GRANDE;
    FILE *fyd_blob = fyd_blob_abrir(fyd_t, 0);
    if (!fyd_blob) return FYD_CAP_NAO_ENCONTRADO;
    unsigned char fyd_cab[FYD_REC_TAM];
    int fyd_ok = fyd_fseek64(fyd_blob, fyd_blob_id) == 0 &&
                 fread(fyd_cab, 1, sizeof fyd_cab, fyd_blob) == sizeof fyd_cab &&
                 memcmp(fyd_cab, "FYB4", 4) == 0 && fyd_cab[5] == 1 &&
                 fyd_ler_u64(fyd_cab + 8) == fyd_blob_id &&
                 fyd_ler_u32(fyd_cab + 16) == fyd_tamanho &&
                 fyd_ler_u32(fyd_cab + 24) == fyd_crc_token;
    if (!fyd_ok) { fclose(fyd_blob); return FYD_CAP_ERRO_IO; }
    unsigned char *fyd_buf = (unsigned char *)malloc(fyd_tamanho ? (size_t)fyd_tamanho : 1);
    if (!fyd_buf) { fclose(fyd_blob); return FYD_CAP_ERRO_IO; }
    if (fyd_tamanho && fread(fyd_buf, 1, (size_t)fyd_tamanho, fyd_blob) != fyd_tamanho) {
        free(fyd_buf); fclose(fyd_blob);
        return FYD_CAP_ERRO_IO;
    }
    fclose(fyd_blob);
    uint32_t fyd_crc_real = fyd_cap_crc32(fyd_buf, (size_t)fyd_tamanho);
    if (fyd_crc_real != fyd_crc_token) { free(fyd_buf); return FYD_CAP_ERRO_IO; }
    *fyd_dados = fyd_buf;
    *fyd_tam = (size_t)fyd_tamanho;
    if (fyd_crc) *fyd_crc = fyd_crc_real;
    return FYD_CAP_OK;
}

/* ── Backup, restauração e compactação ───────────────────────────────── */
int fyd_cap_backup(FydTabelaCap *fyd_t, const char *fyd_prefixo,
                   char *fyd_erro, size_t fyd_tam_erro) {
    if (!fyd_t || !fyd_prefixo || !*fyd_prefixo) return FYD_CAP_ERRO_PARAM;
    fyd_fsync_arq(fyd_t->fyd_arq);
    char fyd_destino[1400], fyd_destino_blob[1400], fyd_manifesto[1400];
    snprintf(fyd_destino, sizeof fyd_destino, "%s.fydb", fyd_prefixo);
    snprintf(fyd_destino_blob, sizeof fyd_destino_blob, "%s.blob", fyd_prefixo);
    snprintf(fyd_manifesto, sizeof fyd_manifesto, "%s.manifesto", fyd_prefixo);
    if (fyd_copiar_arquivo(fyd_t->fyd_caminho, fyd_destino) != 0) {
        snprintf(fyd_erro, fyd_tam_erro, "backup: nao copiou a tabela");
        return FYD_CAP_ERRO_IO;
    }
    int fyd_tem_blob = fyd_tamanho_arquivo(fyd_t->fyd_caminho_blob) > 0;
    if (fyd_tem_blob && fyd_copiar_arquivo(fyd_t->fyd_caminho_blob, fyd_destino_blob) != 0) {
        snprintf(fyd_erro, fyd_tam_erro, "backup: nao copiou os blobs");
        return FYD_CAP_ERRO_IO;
    }
    uint64_t fyd_tam_dados = 0, fyd_tam_blob = 0;
    uint32_t fyd_crc_dados = fyd_cap_crc32_arquivo(fyd_destino, &fyd_tam_dados);
    uint32_t fyd_crc_blob = fyd_tem_blob ? fyd_cap_crc32_arquivo(fyd_destino_blob, &fyd_tam_blob) : 0;
    FILE *fyd_m = fopen(fyd_manifesto, "w");
    if (!fyd_m) { snprintf(fyd_erro, fyd_tam_erro, "backup: nao gravou manifesto"); return FYD_CAP_ERRO_IO; }
    fprintf(fyd_m, "backup FYDB Fase 3\n");
    fprintf(fyd_m, "registros=%llu\n", (unsigned long long)fyd_t->fyd_vivos);
    fprintf(fyd_m, "capacidade=%llu\n", (unsigned long long)fyd_t->fyd_capacidade);
    fprintf(fyd_m, "dados_bytes=%llu\n", (unsigned long long)fyd_tam_dados);
    fprintf(fyd_m, "dados_crc=%08x\n", fyd_crc_dados);
    fprintf(fyd_m, "blob_bytes=%llu\n", (unsigned long long)fyd_tam_blob);
    fprintf(fyd_m, "blob_crc=%08x\n", fyd_crc_blob);
    fclose(fyd_m);
    return FYD_CAP_OK;
}

static int fyd_manifesto_valor(const char *fyd_caminho, const char *fyd_chave,
                               char *fyd_saida, size_t fyd_tam) {
    FILE *fyd_f = fopen(fyd_caminho, "r");
    if (!fyd_f) return -1;
    char fyd_linha[512];
    size_t fyd_len = strlen(fyd_chave);
    int fyd_achou = -1;
    while (fgets(fyd_linha, sizeof fyd_linha, fyd_f)) {
        if (strncmp(fyd_linha, fyd_chave, fyd_len) == 0 && fyd_linha[fyd_len] == '=') {
            snprintf(fyd_saida, fyd_tam, "%s", fyd_linha + fyd_len + 1);
            fyd_saida[strcspn(fyd_saida, "\r\n")] = '\0';
            fyd_achou = 0;
            break;
        }
    }
    fclose(fyd_f);
    return fyd_achou;
}

int fyd_cap_restaurar(FydTabelaCap *fyd_t, const char *fyd_prefixo,
                      char *fyd_erro, size_t fyd_tam_erro) {
    if (!fyd_t || !fyd_prefixo || !*fyd_prefixo) return FYD_CAP_ERRO_PARAM;
    char fyd_origem[1400], fyd_origem_blob[1400], fyd_manifesto[1400];
    snprintf(fyd_origem, sizeof fyd_origem, "%s.fydb", fyd_prefixo);
    snprintf(fyd_origem_blob, sizeof fyd_origem_blob, "%s.blob", fyd_prefixo);
    snprintf(fyd_manifesto, sizeof fyd_manifesto, "%s.manifesto", fyd_prefixo);
    char fyd_valor[128];
    uint64_t fyd_tam = 0;
    if (fyd_manifesto_valor(fyd_manifesto, "dados_crc", fyd_valor, sizeof fyd_valor) != 0) {
        snprintf(fyd_erro, fyd_tam_erro, "restaurar: manifesto nao encontrado ou invalido");
        return FYD_CAP_ERRO_PARAM;
    }
    uint32_t fyd_crc_esperado = (uint32_t)strtoul(fyd_valor, NULL, 16);
    if (fyd_cap_crc32_arquivo(fyd_origem, &fyd_tam) != fyd_crc_esperado || fyd_tam == 0) {
        snprintf(fyd_erro, fyd_tam_erro, "restaurar: backup nao confere no CRC; nada foi alterado");
        return FYD_CAP_ERRO_IO;
    }
    if (fyd_manifesto_valor(fyd_manifesto, "blob_crc", fyd_valor, sizeof fyd_valor) == 0) {
        uint32_t fyd_crc_blob = (uint32_t)strtoul(fyd_valor, NULL, 16);
        uint64_t fyd_tam_blob = 0;
        if (fyd_crc_blob != 0 &&
            fyd_cap_crc32_arquivo(fyd_origem_blob, &fyd_tam_blob) != fyd_crc_blob) {
            snprintf(fyd_erro, fyd_tam_erro, "restaurar: blob do backup nao confere; nada foi alterado");
            return FYD_CAP_ERRO_IO;
        }
    }
    /* guarda o estado atual antes de trocar */
    char fyd_antes[1450], fyd_antes_blob[1450];
    snprintf(fyd_antes, sizeof fyd_antes, "%s.antes-restaurar", fyd_t->fyd_caminho);
    snprintf(fyd_antes_blob, sizeof fyd_antes_blob, "%s.antes-restaurar", fyd_t->fyd_caminho_blob);
    fyd_fsync_arq(fyd_t->fyd_arq);
    fclose(fyd_t->fyd_arq);
    fyd_t->fyd_arq = NULL;
    fyd_copiar_arquivo(fyd_t->fyd_caminho, fyd_antes);
    if (fyd_tamanho_arquivo(fyd_t->fyd_caminho_blob) > 0)
        fyd_copiar_arquivo(fyd_t->fyd_caminho_blob, fyd_antes_blob);
    char fyd_tmp[1450];
    snprintf(fyd_tmp, sizeof fyd_tmp, "%s.restaurando", fyd_t->fyd_caminho);
    int fyd_ok = fyd_copiar_arquivo(fyd_origem, fyd_tmp) == 0 &&
                 fyd_trocar_arquivo(fyd_tmp, fyd_t->fyd_caminho) == 0;
    if (fyd_ok && fyd_tamanho_arquivo(fyd_origem_blob) > 0) {
        char fyd_tmp_blob[1450];
        snprintf(fyd_tmp_blob, sizeof fyd_tmp_blob, "%s.restaurando", fyd_t->fyd_caminho_blob);
        fyd_ok = fyd_copiar_arquivo(fyd_origem_blob, fyd_tmp_blob) == 0 &&
                 fyd_trocar_arquivo(fyd_tmp_blob, fyd_t->fyd_caminho_blob) == 0;
    }
    if (!fyd_ok) {
        fyd_copiar_arquivo(fyd_antes, fyd_t->fyd_caminho);
        snprintf(fyd_erro, fyd_tam_erro, "restaurar falhou; estado anterior recuperado");
    }
    fyd_t->fyd_arq = fopen(fyd_t->fyd_caminho, "r+b");
    if (!fyd_t->fyd_arq) return FYD_CAP_ERRO_IO;
    uint64_t fyd_cap = 0;
    fyd_ler_cabecalho(fyd_t->fyd_arq, fyd_magic_tabela, &fyd_cap);
    if (fyd_cap) fyd_t->fyd_capacidade = fyd_cap;
    char fyd_idx[1400];
    snprintf(fyd_idx, sizeof fyd_idx, "%s.idx", fyd_t->fyd_caminho);
    remove(fyd_idx);
    fyd_limpar_estado(fyd_t);
    int fyd_r = fyd_varrer(fyd_t);
    if (fyd_r == FYD_CAP_OK) fyd_indice_salvar(fyd_t);
    return fyd_ok ? fyd_r : FYD_CAP_ERRO_IO;
}

int fyd_cap_compactar(FydTabelaCap *fyd_t, char *fyd_erro, size_t fyd_tam_erro) {
    if (!fyd_t) return FYD_CAP_ERRO_PARAM;
    char fyd_tmp[1400];
    snprintf(fyd_tmp, sizeof fyd_tmp, "%s.compactando", fyd_t->fyd_caminho);
    remove(fyd_tmp);
    FydTabelaCap *fyd_nova = NULL;
    char fyd_erro_tmp[256] = "";
    if (fyd_cap_abrir(fyd_tmp, fyd_t->fyd_capacidade, NULL, NULL, &fyd_nova,
                      fyd_erro_tmp, sizeof fyd_erro_tmp) != FYD_CAP_OK) {
        snprintf(fyd_erro, fyd_tam_erro, "compactar: %s", fyd_erro_tmp);
        return FYD_CAP_ERRO_IO;
    }
    int fyd_falhou = fyd_cap_lote_iniciar(fyd_nova) != FYD_CAP_OK;
    for (size_t fyd_i = 0; !fyd_falhou && fyd_i < fyd_t->fyd_qtd_ids; fyd_i++) {
        FydEntrada *fyd_e = fyd_entrada_de(fyd_t, fyd_t->fyd_ids[fyd_i]);
        if (!fyd_e || !fyd_e->fyd_vivo) continue;
        char *fyd_payload = NULL;
        if (fyd_ler_payload(fyd_t, fyd_e, &fyd_payload) != FYD_CAP_OK ||
            fyd_cap_inserir_com_id(fyd_nova, fyd_e->fyd_id, fyd_payload) != FYD_CAP_OK)
            fyd_falhou = 1;
        free(fyd_payload);
    }
    if (!fyd_falhou && fyd_cap_lote_confirmar(fyd_nova) != FYD_CAP_OK) fyd_falhou = 1;
    FydCapInfo fyd_info;
    fyd_cap_info(fyd_nova, &fyd_info);
    if (fyd_info.fyd_registros != fyd_t->fyd_vivos) fyd_falhou = 1;
    fyd_cap_fechar(fyd_nova);
    if (fyd_falhou) {
        remove(fyd_tmp);
        snprintf(fyd_erro, fyd_tam_erro, "compactar falhou na conferencia; arquivo mantido");
        return FYD_CAP_ERRO_IO;
    }
    fclose(fyd_t->fyd_arq);
    fyd_t->fyd_arq = NULL;
    if (fyd_trocar_arquivo(fyd_tmp, fyd_t->fyd_caminho) != 0) {
        fyd_t->fyd_arq = fopen(fyd_t->fyd_caminho, "r+b");
        snprintf(fyd_erro, fyd_tam_erro, "compactar: nao trocou o arquivo");
        return FYD_CAP_ERRO_IO;
    }
    char fyd_idx[1400];
    snprintf(fyd_idx, sizeof fyd_idx, "%s.idx", fyd_t->fyd_caminho);
    remove(fyd_idx);
    fyd_t->fyd_arq = fopen(fyd_t->fyd_caminho, "r+b");
    if (!fyd_t->fyd_arq) return FYD_CAP_ERRO_IO;
    fyd_limpar_estado(fyd_t);
    int fyd_r = fyd_varrer(fyd_t);
    if (fyd_r == FYD_CAP_OK) fyd_indice_salvar(fyd_t);
    return fyd_r;
}
