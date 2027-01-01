/* ============================================================================
 * FYDAI — Modulo de Inteligencia Artificial Nativa do FydelisTech OS
 * Arquivo: fydai.h
 * Padrao: FydelisTech OS x86_64 (-ffreestanding -nostdlib, sem libc/<math.h>)
 * ============================================================================ */

#ifndef FYDAI_H
#define FYDAI_H

#include <stdint.h>
#include <stddef.h>
#include "core/fydb.h"
#include "security/fycrypto.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ══════════════════════════════════════════════════════════════════════════
 * CONSTANTES E LIMITES
 * ══════════════════════════════════════════════════════════════════════════ */

#define FYDAI_TAM_NOME          64u
#define FYDAI_MAX_NEURONIOS     256u
#define FYDAI_MAX_CAMADAS       4u
#define FYDAI_MAX_ENTRADA       128u
#define FYDAI_MAX_SAIDA         32u
#define FYDAI_MAX_VOCABULARIO   512u
#define FYDAI_MAGIC             0x46594441UL  /* "FYDA" / FYDAI */
#define FYDAI_VERSAO            0x0101u       /* v1.1 */
#define FYDAI_CHECKSUM_LEN      32u           /* SHA-256 */

/* ══════════════════════════════════════════════════════════════════════════
 * CODIGOS DE RETORNO
 * ══════════════════════════════════════════════════════════════════════════ */

#define FYDAI_OK                 0
#define FYDAI_ERRO              -1
#define FYDAI_MODELO_INVALIDO   -2
#define FYDAI_DIMENSAO_ERRADA   -3
#define FYDAI_SEM_MEMORIA       -4
#define FYDAI_NAO_INICIALIZADO  -5
#define FYDAI_CHECKSUM_ERRADO   -6
#define FYDAI_VOCAB_CHEIO       -7

/* ══════════════════════════════════════════════════════════════════════════
 * TIPOS DE FUNCAO DE ATIVACAO E PRECISAO
 * ══════════════════════════════════════════════════════════════════════════ */

typedef enum {
    FYDAI_ATIV_SIGMOID   = 0,
    FYDAI_ATIV_RELU      = 1,
    FYDAI_ATIV_TANH      = 2,
    FYDAI_ATIV_SOFTMAX   = 3,
    FYDAI_ATIV_LINEAR    = 4,
    FYDAI_ATIV_LRELU     = 5,
    FYDAI_ATIV_LEAKY_RELU = 5
} FydAI_Ativacao;

typedef enum {
    FYDAI_FLOAT32 = 0,
    FYDAI_FLOAT16 = 1,
    FYDAI_INT8    = 2
} FydAI_Precisao;

/* ══════════════════════════════════════════════════════════════════════════
 * ESTRUTURAS PERSISTENTES (FYDB / CABECALHO)
 * ══════════════════════════════════════════════════════════════════════════ */

#pragma pack(push, 1)
typedef struct {
    char          nome[FYDAI_TAM_NOME];
    uint32_t      quantidade;
    uint32_t      camada_idx;
    uint32_t      ativacao;
    uint32_t      precisao;
    float         escala;
    float         zero_point;
    union {
        float     dados_f32[FYDAI_MAX_NEURONIOS * FYDAI_MAX_NEURONIOS / 4u];
        uint16_t  dados_f16[FYDAI_MAX_NEURONIOS * FYDAI_MAX_NEURONIOS / 2u];
        int8_t    dados_i8[FYDAI_MAX_NEURONIOS * FYDAI_MAX_NEURONIOS];
    };
} FydAI_Registro;
#pragma pack(pop)

#pragma pack(push, 1)
typedef struct {
    uint32_t      magic;
    uint16_t      versao;
    char          nome[FYDAI_TAM_NOME];
    uint32_t      qtd_camadas;
    uint8_t       checksum[FYDAI_CHECKSUM_LEN];
    uint64_t      data_criacao;
    uint32_t      tam_modelo;
    uint32_t      reservado[4];
} FydAI_Cabecalho;
#pragma pack(pop)

/* ══════════════════════════════════════════════════════════════════════════
 * ESTRUTURAS DE REDE, EMBEDDING E ANOMALIAS
 * ══════════════════════════════════════════════════════════════════════════ */

typedef struct {
    uint32_t      tamanho_vocab;
    uint32_t      dim_vetor;
    float        *vetores;
    char        **vocabulario;
} FydAI_Embedding;

typedef struct {
    char           nome[FYDAI_TAM_NOME];
    uint32_t       entrada;
    uint32_t       saida;
    FydAI_Ativacao ativacao;
    FydAI_Precisao precisao;
    float         *pesos;
    float         *vieses;
    float          escala_w;
    float          escala_b;
} FydAI_Camada;

typedef struct {
    FydAI_Cabecalho cabecalho;
    FydAI_Camada    camadas[FYDAI_MAX_CAMADAS];
    FydAI_Embedding *embedding;
    uint8_t         inicializada;
} FydAI_Rede;

#define FYDAI_N_METRICAS 6u

typedef struct {
    const char *nome;
    float       media;
    float       desvio;
    float       limite_superior;
    float       limite_inferior;
    uint32_t    contagem_anomalias;
} FydAI_Metrica;

typedef struct {
    FydAI_Metrica metricas[FYDAI_N_METRICAS];
    uint32_t      qtd_metricas;
    uint32_t      janela_tamanho;
    float        *historico;
    uint32_t      ptr_historico;
} FydAI_Anomalia;

/* ══════════════════════════════════════════════════════════════════════════
 * ATIVACOES INLINE FREESTANDING (Sem math.h / libc)
 * ══════════════════════════════════════════════════════════════════════════ */

static inline uint32_t fydai_bits_from_f32(float x) {
    uint32_t u = 0;
    const uint8_t *src = (const uint8_t *)&x;
    uint8_t *dst = (uint8_t *)&u;
    for (size_t i = 0; i < sizeof(uint32_t); i++) dst[i] = src[i];
    return u;
}

static inline float fydai_f32_from_bits(uint32_t u) {
    float x = 0.0f;
    const uint8_t *src = (const uint8_t *)&u;
    uint8_t *dst = (uint8_t *)&x;
    for (size_t i = 0; i < sizeof(float); i++) dst[i] = src[i];
    return x;
}

static inline float fydai_exp_bm(float x) {
    if (x > 80.0f) x = 80.0f;
    if (x < -80.0f) return 0.0f;

    const float ln2 = 0.69314718056f;
    const float inv_ln2 = 1.44269504089f;
    float scaled = x * inv_ln2;
    int32_t k = (scaled >= 0.0f) ? (int32_t)(scaled + 0.5f) : (int32_t)(scaled - 0.5f);
    float r = x - ((float)k) * ln2;

    float r2 = r * r;
    float r3 = r2 * r;
    float r4 = r3 * r;
    float r5 = r4 * r;
    float r6 = r5 * r;
    float exp_r = 1.0f + r + (r2 * 0.5f) + (r3 * 0.16666667f) +
                  (r4 * 0.04166667f) + (r5 * 0.00833333f) + (r6 * 0.00138889f);

    uint32_t u = fydai_bits_from_f32(exp_r);
    int32_t exp_bits = (int32_t)((u >> 23) & 0xFFu) + k;
    if (exp_bits <= 0) return 0.0f;
    if (exp_bits >= 255) exp_bits = 254;
    u = (u & 0x807FFFFFu) | (((uint32_t)exp_bits) << 23);
    return fydai_f32_from_bits(u);
}

static inline float fydai_sigmoid(float x) {
    return 1.0f / (1.0f + fydai_exp_bm(-x));
}

static inline float fydai_relu(float x) {
    return (x > 0.0f) ? x : 0.0f;
}

static inline float fydai_lrelu(float x) {
    return (x > 0.0f) ? x : (0.01f * x);
}

static inline float fydai_tanh_bm(float x) {
    if (x > 10.0f) return 1.0f;
    if (x < -10.0f) return -1.0f;
    float e2x = fydai_exp_bm(2.0f * x);
    return (e2x - 1.0f) / (e2x + 1.0f);
}

static inline void fydai_softmax_inline(float *saida, size_t n) {
    if (!saida || n == 0) return;
    float max_val = saida[0];
    for (size_t i = 1; i < n; i++) {
        if (saida[i] > max_val) max_val = saida[i];
    }

    float soma = 0.0f;
    for (size_t i = 0; i < n; i++) {
        saida[i] = fydai_exp_bm(saida[i] - max_val);
        soma += saida[i];
    }
    if (soma <= 0.0f) soma = 1.0f;
    float inv_soma = 1.0f / soma;
    for (size_t i = 0; i < n; i++) {
        saida[i] *= inv_soma;
    }
}

static inline float fydai_ativar_inline(float x, FydAI_Ativacao tipo) {
    switch (tipo) {
        case FYDAI_ATIV_SIGMOID: return fydai_sigmoid(x);
        case FYDAI_ATIV_RELU:    return fydai_relu(x);
        case FYDAI_ATIV_LRELU:   return fydai_lrelu(x);
        case FYDAI_ATIV_TANH:    return fydai_tanh_bm(x);
        case FYDAI_ATIV_LINEAR:
        case FYDAI_ATIV_SOFTMAX:
        default:                 return x;
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 * PROTOTIPOS DAS FUNCOES
 * ══════════════════════════════════════════════════════════════════════════ */

int  fydai_iniciar(FydAI_Rede *rede, const char *nome);
int  fydai_adicionar_camada(FydAI_Rede *rede, const char *nome,
                            uint32_t tam_entrada, uint32_t tam_saida,
                            FydAI_Ativacao ativacao);
int  fydai_carregar_pesos(FydAI_Camada *camada, FydAI_Registro *reg);
int  fydai_salvar_pesos(FydAI_Camada *camada, FydAI_Registro *reg);
int  fydai_calcular_checksum(FydAI_Rede *rede, uint8_t *hash_out);
int  fydai_validar_modelo(FydAI_Rede *rede);
int  fydai_carregar_modelo(FydAI_Rede *rede, int fd);
int  fydai_salvar_modelo(FydAI_Rede *rede, int fd);
int  fydai_forward(FydAI_Rede *rede, const float *entrada, float *saida);
void fydai_limpar(FydAI_Rede *rede);
int  fydai_argmax(const float *valores, size_t quantidade);

int  fydai_embedding_criar(FydAI_Embedding *emb, uint32_t vocab_tam, uint32_t dim);
void fydai_embedding_limpar(FydAI_Embedding *emb);
int  fydai_embedding_adicionar_palavra(FydAI_Embedding *emb, const char *palavra, const float *vetor);
int  fydai_embedding_buscar(FydAI_Embedding *emb, const char *palavra, float *vetor_saida);
int  fydai_embedding_indice_para_vetor(FydAI_Embedding *emb, uint32_t idx, float *vetor_saida);

int  fydai_quantizar_f32_para_f16(const float *src, uint16_t *dst, size_t n, float *escala);
int  fydai_desquantizar_f16_para_f32(const uint16_t *src, float *dst, size_t n, float escala);
int  fydai_quantizar_camada(FydAI_Camada *camada);
int  fydai_desquantizar_camada(FydAI_Camada *camada);

int  fydai_anomalia_iniciar(FydAI_Anomalia *anom, uint32_t janela);
int  fydai_anomalia_adicionar_metrica(FydAI_Anomalia *anom, const char *nome, float media, float desvio);
int  fydai_anomalia_atualizar(FydAI_Anomalia *anom, uint32_t idx, float valor);
int  fydai_anomalia_verificar_todas(FydAI_Anomalia *anom, float *valores, uint8_t *resultados);
void fydai_anomalia_limpar(FydAI_Anomalia *anom);

extern uint32_t fydai_produto_vetorial_bits(const float *A, const float *B, size_t n);
extern void  fydai_matriz_vetor(const float *W, const float *x, const float *b,
                                float *y, size_t linhas, size_t colunas);

float fydai_ativar(float x,FydAI_Ativacao tipo);
void fydai_softmax(float*valores,uint32_t n);
#ifdef __cplusplus
}
#endif

#endif /* FYDAI_H */
