/* fyd_capacidade.h — armazenamento variável de tabelas do FYDB (Fase 3).
 * Autor: Adiel Santos Fontes · Muse coautor.
 *
 * Formato FYDBT4: cabeçalho de 128 bytes + registros variáveis anexados.
 * Cada registro tem id de 64 bits, tamanho, CRC32 e byte de confirmação.
 * Antes de anexar, um journal pequeno (<arquivo>.journal) guarda offset,
 * tamanho e CRC da operação; se cair no meio, a abertura mantém só o que
 * foi confirmado e trunca a cauda incompleta. Nada de copiar o arquivo
 * inteiro a cada gravação.
 *
 * Índice hash em memória por id e por campo (preguiçoso, reconstruível a
 * partir dos dados). Um retrato <arquivo>.idx acelera a abertura quando
 * confere com o tamanho dos dados; se corromper, é ignorado e refeito.
 * Blob grande fica em <arquivo>.blob, referenciado por token com CRC32.
 */
#ifndef FYD_CAPACIDADE_H
#define FYD_CAPACIDADE_H

#include <stdint.h>
#include <stddef.h>

#define FYD_CAP_OK              0
#define FYD_CAP_ERRO_IO         (-1)
#define FYD_CAP_NAO_ENCONTRADO  (-2)
#define FYD_CAP_CHEIO           (-3)
#define FYD_CAP_ERRO_PARAM      (-4)
#define FYD_CAP_MUITO_GRANDE    (-5)

/* Limites claros desta fase (documentados no README). */
#define FYD_CAP_MAX_REGISTRO_BYTES   (1024u * 1024u)       /* 1 MiB codificado */
#define FYD_CAP_MAX_BLOB_BYTES       (32u * 1024u * 1024u) /* 32 MiB por blob */
#define FYD_CAP_CAPACIDADE_PADRAO    1000000ull            /* registros/tabela */
#define FYD_CAP_CAPACIDADE_MAXIMA    100000000ull          /* teto do desenho */

typedef struct FydTabelaCap FydTabelaCap;

typedef struct {
    uint64_t fyd_registros;
    uint64_t fyd_capacidade;
    uint64_t fyd_arquivo_bytes;
    uint64_t fyd_blob_bytes;
    uint64_t fyd_proximo_id;
    int fyd_migrada;          /* 1 se veio do formato Fase 2 nesta abertura */
    uint64_t fyd_examinados;  /* registros examinados na última busca */
} FydCapInfo;

/* Transforma payload durante a migração (ex.: senha antiga -> hash).
 * Retorna payload novo alocado com malloc, ou NULL para manter o original. */
typedef char *(*FydCapTransformar)(const char *fyd_payload, void *fyd_ctx);

typedef int (*FydCapVisitar)(uint64_t fyd_id, const char *fyd_payload,
                             size_t fyd_tam, void *fyd_ctx);

uint32_t fyd_cap_crc32(const void *fyd_dados, size_t fyd_tam);
uint32_t fyd_cap_crc32_arquivo(const char *fyd_caminho, uint64_t *fyd_tamanho);

/* Abre (criando se preciso) a tabela. Se o arquivo for do formato Fase 2
 * (slots fixos de 512 bytes), migra com backup .fase2.bak antes, confere
 * contagem e checksum, e só então troca o arquivo. */
int fyd_cap_abrir(const char *fyd_caminho, uint64_t fyd_capacidade_inicial,
                  FydCapTransformar fyd_transformar, void *fyd_ctx,
                  FydTabelaCap **fyd_saida, char *fyd_erro, size_t fyd_tam_erro);
void fyd_cap_fechar(FydTabelaCap *fyd_t);
void fyd_cap_info(FydTabelaCap *fyd_t, FydCapInfo *fyd_info);
int fyd_cap_definir_capacidade(FydTabelaCap *fyd_t, uint64_t fyd_capacidade);

int fyd_cap_inserir(FydTabelaCap *fyd_t, const char *fyd_payload, uint64_t *fyd_id);
int fyd_cap_inserir_com_id(FydTabelaCap *fyd_t, uint64_t fyd_id, const char *fyd_payload);
int fyd_cap_atualizar(FydTabelaCap *fyd_t, uint64_t fyd_id, const char *fyd_payload);
int fyd_cap_remover(FydTabelaCap *fyd_t, uint64_t fyd_id);
int fyd_cap_ler(FydTabelaCap *fyd_t, uint64_t fyd_id, char **fyd_payload);
int fyd_cap_iterar(FydTabelaCap *fyd_t, FydCapVisitar fyd_visitar, void *fyd_ctx);

/* Busca indexada por campo (coluna pelo índice, valor já decodificado).
 * A primeira busca num campo constrói o índice daquele campo; as seguintes
 * examinam só os registros que casam. */
int fyd_cap_buscar_campo(FydTabelaCap *fyd_t, int fyd_coluna, const char *fyd_valor,
                         FydCapVisitar fyd_visitar, void *fyd_ctx);
int fyd_cap_reconstruir_indice(FydTabelaCap *fyd_t);

/* Lote atômico: journal único para várias inserções (carga/importação).
 * Se cair no meio, o lote inteiro é desfeito na abertura. */
int fyd_cap_lote_iniciar(FydTabelaCap *fyd_t);
int fyd_cap_lote_confirmar(FydTabelaCap *fyd_t);

/* Blob em área separada, referenciado por token no campo do registro. */
int fyd_cap_blob_gravar(FydTabelaCap *fyd_t, uint64_t fyd_id, int fyd_coluna,
                        const unsigned char *fyd_dados, size_t fyd_tam,
                        char *fyd_token, size_t fyd_tam_token);
int fyd_cap_blob_ler(FydTabelaCap *fyd_t, const char *fyd_token,
                     unsigned char **fyd_dados, size_t *fyd_tam, uint32_t *fyd_crc);

/* Backup verificado: <prefixo>.fydb + <prefixo>.blob + <prefixo>.manifesto.
 * Restaurar confere CRCs antes e guarda cópia .antes-restaurar. */
int fyd_cap_backup(FydTabelaCap *fyd_t, const char *fyd_prefixo,
                   char *fyd_erro, size_t fyd_tam_erro);
int fyd_cap_restaurar(FydTabelaCap *fyd_t, const char *fyd_prefixo,
                      char *fyd_erro, size_t fyd_tam_erro);
int fyd_cap_compactar(FydTabelaCap *fyd_t, char *fyd_erro, size_t fyd_tam_erro);

#endif
