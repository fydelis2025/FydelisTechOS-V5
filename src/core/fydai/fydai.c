/* ============================================================================
 * FYDAI — Motor de Inferencia em Rede Neural Pequena (Bare-Metal / Freestanding)
 * Arquivo: fydai.c
 * Padrao: FydelisTech OS x86_64 (-ffreestanding -nostdlib, sem libc)
 * ============================================================================ */

#include "core/fydai.h"

/* ══════════════════════════════════════════════════════════════════════════
 * ARENA ESTATICA BARE-METAL (Sem malloc / free / libc)
 * ══════════════════════════════════════════════════════════════════════════ */
#ifndef FYDAI_ARENA_BYTES
#define FYDAI_ARENA_BYTES (1024u * 1024u) /* 1 MB estatico em .bss */
#endif

static uint8_t fydai_arena[FYDAI_ARENA_BYTES] __attribute__((aligned(16)));
static size_t  fydai_arena_offset = 0;
static uint64_t fydai_seq_counter = 1;

static void *fydai_arena_alloc(size_t bytes) {
    if (bytes == 0) return (void *)0;
    size_t aligned = (bytes + 15u) & ~((size_t)15u);
    if (aligned < bytes) return (void *)0;
    if (fydai_arena_offset + aligned > FYDAI_ARENA_BYTES) {
        return (void *)0;
    }
    void *ptr = &fydai_arena[fydai_arena_offset];
    fydai_arena_offset += aligned;
    return ptr;
}

/* ══════════════════════════════════════════════════════════════════════════
 * AUXILIARES DE MEMORIA E STRING (Sem string.h)
 * ══════════════════════════════════════════════════════════════════════════ */
static void fydai_mem_set(void *dst, uint8_t val, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) {
        p[i] = val;
    }
}

static void fydai_mem_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
}

static int fydai_mem_cmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) {
            return (pa[i] < pb[i]) ? -1 : 1;
        }
    }
    return 0;
}

static void fydai_str_copy_n(char *dst, const char *src, size_t max_len) {
    if (!dst || max_len == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < max_len && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int fydai_str_eq(const char *a, const char *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    size_t i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static size_t fydai_str_len(const char *s) {
    if (!s) return 0;
    size_t len = 0;
    while (s[len] != '\0') len++;
    return len;
}

/* ══════════════════════════════════════════════════════════════════════════
 * AUXILIARES MATEMATICOS BARE-METAL (Sem math.h)
 * ══════════════════════════════════════════════════════════════════════════ */
static float fydai_fabsf(float x) {
    uint32_t u = 0;
    fydai_mem_copy(&u, &x, sizeof(uint32_t));
    u &= 0x7FFFFFFFu;
    float out = 0.0f;
    fydai_mem_copy(&out, &u, sizeof(float));
    return out;
}

static float fydai_roundf(float x) {
    if (x >= 0.0f) {
        int32_t i = (int32_t)(x + 0.5f);
        return (float)i;
    } else {
        int32_t i = (int32_t)(x - 0.5f);
        return (float)i;
    }
}

static float fydai_expf_approx(float x) {
    /* Clamp para evitar overflow/underflow em precisao simples */
    if (x > 80.0f) x = 80.0f;
    if (x < -80.0f) return 0.0f;

    /* Reducao de faixa: e^x = 2^k * e^r, |r| <= ln(2)/2 */
    const float ln2 = 0.69314718056f;
    const float inv_ln2 = 1.44269504089f;
    int32_t k = (int32_t)fydai_roundf(x * inv_ln2);
    float r = x - ((float)k) * ln2;

    /* Polinomio de Taylor de 6a ordem para e^r */
    float r2 = r * r;
    float r3 = r2 * r;
    float r4 = r3 * r;
    float r5 = r4 * r;
    float r6 = r5 * r;
    float exp_r = 1.0f + r + (r2 * 0.5f) + (r3 * 0.16666667f) +
                  (r4 * 0.04166667f) + (r5 * 0.00833333f) + (r6 * 0.00138889f);

    /* Escala por 2^k via ajuste direto do expoente IEEE-754 */
    uint32_t u = 0;
    fydai_mem_copy(&u, &exp_r, sizeof(uint32_t));
    int32_t exp_bits = (int32_t)((u >> 23) & 0xFFu) + k;
    if (exp_bits <= 0) return 0.0f;
    if (exp_bits >= 255) exp_bits = 254;
    u = (u & 0x807FFFFFu) | (((uint32_t)exp_bits) << 23);

    float res = 0.0f;
    fydai_mem_copy(&res, &u, sizeof(float));
    return res;
}

static float fydai_tanhf_approx(float x) {
    if (x > 10.0f) return 1.0f;
    if (x < -10.0f) return -1.0f;
    float e2x = fydai_expf_approx(2.0f * x);
    return (e2x - 1.0f) / (e2x + 1.0f);
}

/* Ativacoes e Softmax caso nao estejam definidos fora de fydai.c */
#ifndef FYDAI_EXTERNAL_ACTIVATIONS
float fydai_ativar(float x, FydAI_Ativacao ativ) {
    switch (ativ) {
        case FYDAI_ATIV_LINEAR:
        case FYDAI_ATIV_SOFTMAX:
            return x;
        case FYDAI_ATIV_RELU:
            return (x > 0.0f) ? x : 0.0f;
        case FYDAI_ATIV_LEAKY_RELU:
            return (x > 0.0f) ? x : (0.01f * x);
        case FYDAI_ATIV_SIGMOID:
            return 1.0f / (1.0f + fydai_expf_approx(-x));
        case FYDAI_ATIV_TANH:
            return fydai_tanhf_approx(x);
        default:
            return x;
    }
}

void fydai_softmax(float *valores, uint32_t n) {
    if (!valores || n == 0) return;
    float max_v = valores[0];
    for (uint32_t i = 1; i < n; i++) {
        if (valores[i] > max_v) max_v = valores[i];
    }
    float soma = 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        valores[i] = fydai_expf_approx(valores[i] - max_v);
        soma += valores[i];
    }
    if (soma <= 0.0f) soma = 1.0f;
    float inv_soma = 1.0f / soma;
    for (uint32_t i = 0; i < n; i++) {
        valores[i] *= inv_soma;
    }
}
#endif

/* ══════════════════════════════════════════════════════════════════════════
 * CONVERSAO FLOAT32 <-> FLOAT16 (16-bit IEEE 754)
 * ══════════════════════════════════════════════════════════════════════════ */
static uint16_t fydai_f32_to_f16(float valor) {
    uint32_t u = 0;
    fydai_mem_copy(&u, &valor, sizeof(uint32_t));

    uint32_t sign = (u >> 16) & 0x8000u;
    int32_t exp = (int32_t)((u >> 23) & 0xFFu) - 127 + 15;
    uint32_t frac = u & 0x007FFFFFu;

    if (((u >> 23) & 0xFFu) == 0xFFu) {
        if (frac == 0u) return (uint16_t)(sign | 0x7C00u);
        return (uint16_t)(sign | 0x7C00u | (frac >> 13) | 1u);
    }

    if (exp <= 0) {
        if (exp < -10) return (uint16_t)sign;
        uint32_t mant = frac | 0x00800000u;
        int shift = 14 - exp;
        uint16_t rounded = (uint16_t)(mant >> shift);
        uint32_t rem_mask = (1u << shift) - 1u;
        uint32_t half = 1u << (shift - 1);
        uint32_t rem = mant & rem_mask;
        if (rem > half || (rem == half && (rounded & 1u))) {
            rounded++;
        }
        return (uint16_t)(sign | rounded);
    }

    if (exp >= 31) {
        return (uint16_t)(sign | 0x7C00u);
    }

    uint32_t exp16 = (uint32_t)exp << 10;
    uint32_t mant16 = frac >> 13;
    uint32_t round_bit = frac & 0x00001000u;
    uint32_t sticky = frac & 0x00000FFFu;

    uint16_t res = (uint16_t)(sign | exp16 | mant16);
    if (round_bit && (sticky || (mant16 & 1u))) {
        res++;
    }
    return res;
}

static float fydai_f16_to_f32(uint16_t valor) {
    uint32_t sign = ((uint32_t)(valor & 0x8000u)) << 16;
    uint32_t exp = (valor >> 10) & 0x1Fu;
    uint32_t frac = valor & 0x03FFu;
    uint32_t out_u = 0;

    if (exp == 0u) {
        if (frac == 0u) {
            out_u = sign;
        } else {
            exp = 127u - 14u;
            while ((frac & 0x0400u) == 0u) {
                frac <<= 1;
                exp--;
            }
            frac &= 0x03FFu;
            out_u = sign | (exp << 23) | (frac << 13);
        }
    } else if (exp == 31u) {
        out_u = sign | 0x7F800000u | (frac << 13);
    } else {
        uint32_t exp32 = exp + (127u - 15u);
        out_u = sign | (exp32 << 23) | (frac << 13);
    }

    float out_f = 0.0f;
    fydai_mem_copy(&out_f, &out_u, sizeof(float));
    return out_f;
}

static float fydai_ler_peso_elem(const FydAI_Camada *camada, size_t idx) {
    if (camada->precisao == FYDAI_FLOAT32) {
        return camada->pesos[idx];
    }
    if (camada->precisao == FYDAI_FLOAT16) {
        const uint16_t *w16 = (const uint16_t *)camada->pesos;
        return fydai_f16_to_f32(w16[idx]) * camada->escala_w;
    }
    if (camada->precisao == FYDAI_INT8) {
        const int8_t *w8 = (const int8_t *)camada->pesos;
        return ((float)w8[idx]) * camada->escala_w;
    }
    return 0.0f;
}

static float fydai_ler_vies_elem(const FydAI_Camada *camada, size_t idx) {
    if (camada->precisao == FYDAI_FLOAT32) {
        return camada->vieses[idx];
    }
    if (camada->precisao == FYDAI_FLOAT16) {
        const uint16_t *b16 = (const uint16_t *)camada->vieses;
        return fydai_f16_to_f32(b16[idx]) * camada->escala_b;
    }
    if (camada->precisao == FYDAI_INT8) {
        const int8_t *b8 = (const int8_t *)camada->vieses;
        return ((float)b8[idx]) * camada->escala_b;
    }
    return 0.0f;
}

/* ══════════════════════════════════════════════════════════════════════════
 * INICIALIZACAO E CAMADAS
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_iniciar(FydAI_Rede *rede, const char *nome) {
    if (!rede) return FYDAI_ERRO;
    fydai_mem_set(rede, 0, sizeof(FydAI_Rede));
    rede->cabecalho.magic = FYDAI_MAGIC;
    rede->cabecalho.versao = FYDAI_VERSAO;
    rede->cabecalho.data_criacao = fydai_seq_counter++;
    rede->inicializada = 1;
    fydai_str_copy_n(rede->cabecalho.nome, nome, FYDAI_TAM_NOME);
    return FYDAI_OK;
}

int fydai_adicionar_camada(FydAI_Rede *rede, const char *nome,
                           uint32_t tam_entrada, uint32_t tam_saida,
                           FydAI_Ativacao ativacao) {
    if (!rede || !rede->inicializada) return FYDAI_NAO_INICIALIZADO;
    if (rede->cabecalho.qtd_camadas >= FYDAI_MAX_CAMADAS) return FYDAI_ERRO;
    if (tam_entrada == 0 || tam_saida == 0 || tam_saida > FYDAI_MAX_NEURONIOS) {
        return FYDAI_ERRO;
    }

    FydAI_Camada *camada = &rede->camadas[rede->cabecalho.qtd_camadas];
    fydai_mem_set(camada, 0, sizeof(FydAI_Camada));
    fydai_str_copy_n(camada->nome, nome, FYDAI_TAM_NOME);
    camada->entrada = tam_entrada;
    camada->saida = tam_saida;
    camada->ativacao = ativacao;
    camada->precisao = FYDAI_FLOAT32;
    camada->escala_w = 1.0f;
    camada->escala_b = 1.0f;

    size_t n_pesos = (size_t)tam_entrada * (size_t)tam_saida;
    size_t n_vieses = (size_t)tam_saida;
    camada->pesos = (float *)fydai_arena_alloc(n_pesos * sizeof(float));
    camada->vieses = (float *)fydai_arena_alloc(n_vieses * sizeof(float));
    if (!camada->pesos || !camada->vieses) {
        camada->pesos = (void *)0;
        camada->vieses = (void *)0;
        return FYDAI_SEM_MEMORIA;
    }

    fydai_mem_set(camada->pesos, 0, n_pesos * sizeof(float));
    fydai_mem_set(camada->vieses, 0, n_vieses * sizeof(float));
    rede->cabecalho.qtd_camadas++;
    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 * CHECKSUM E VALIDACAO
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_calcular_checksum(FydAI_Rede *rede, uint8_t *hash_out) {
    if (!rede || !hash_out) return FYDAI_ERRO;
    SHA256_CTX ctx;
    sha256_inicia(&ctx);
    for (uint32_t i = 0; i < rede->cabecalho.qtd_camadas; i++) {
        FydAI_Camada *c = &rede->camadas[i];
        size_t n_pesos = (size_t)c->entrada * (size_t)c->saida;
        size_t n_vieses = (size_t)c->saida;
        if (c->precisao == FYDAI_FLOAT32) {
            sha256_adiciona(&ctx, (const uint8_t *)c->pesos, n_pesos * sizeof(float));
            sha256_adiciona(&ctx, (const uint8_t *)c->vieses, n_vieses * sizeof(float));
        } else if (c->precisao == FYDAI_FLOAT16) {
            sha256_adiciona(&ctx, (const uint8_t *)c->pesos, n_pesos * sizeof(uint16_t));
            sha256_adiciona(&ctx, (const uint8_t *)c->vieses, n_vieses * sizeof(uint16_t));
        } else if (c->precisao == FYDAI_INT8) {
            sha256_adiciona(&ctx, (const uint8_t *)c->pesos, n_pesos * sizeof(int8_t));
            sha256_adiciona(&ctx, (const uint8_t *)c->vieses, n_vieses * sizeof(int8_t));
        }
    }
    sha256_finaliza(&ctx, hash_out);
    return FYDAI_OK;
}

int fydai_validar_modelo(FydAI_Rede *rede) {
    if (!rede || !rede->inicializada) return FYDAI_NAO_INICIALIZADO;
    if (rede->cabecalho.magic != FYDAI_MAGIC) return FYDAI_MODELO_INVALIDO;
    if (rede->cabecalho.versao != FYDAI_VERSAO) return FYDAI_MODELO_INVALIDO;
    uint8_t hash_calc[FYDAI_CHECKSUM_LEN];
    if (fydai_calcular_checksum(rede, hash_calc) != FYDAI_OK) return FYDAI_ERRO;
    if (fydai_mem_cmp(hash_calc, rede->cabecalho.checksum, FYDAI_CHECKSUM_LEN) != 0) {
        return FYDAI_CHECKSUM_ERRADO;
    }
    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 * CARREGAR / SALVAR PESOS E MODELO (FYDB)
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_carregar_pesos(FydAI_Camada *camada, FydAI_Registro *reg) {
    if (!camada || !reg || !camada->pesos) return FYDAI_ERRO;
    size_t esperado = (size_t)camada->entrada * (size_t)camada->saida;
    if (reg->quantidade != esperado) return FYDAI_DIMENSAO_ERRADA;

    camada->precisao = (FydAI_Precisao)reg->precisao;
    camada->escala_w = (reg->escala != 0.0f) ? reg->escala : 1.0f;

    if (camada->precisao == FYDAI_FLOAT32) {
        fydai_mem_copy(camada->pesos, reg->dados_f32, esperado * sizeof(float));
    } else if (camada->precisao == FYDAI_FLOAT16) {
        for (size_t i = 0; i < esperado; i++) {
            camada->pesos[i] = fydai_f16_to_f32(reg->dados_f16[i]) * camada->escala_w;
        }
        camada->precisao = FYDAI_FLOAT32;
    } else if (camada->precisao == FYDAI_INT8) {
        float zp = reg->zero_point;
        float sc = camada->escala_w;
        for (size_t i = 0; i < esperado; i++) {
            camada->pesos[i] = ((float)reg->dados_i8[i] - zp) * sc;
        }
        camada->precisao = FYDAI_FLOAT32;
    } else {
        return FYDAI_ERRO;
    }
    return FYDAI_OK;
}

int fydai_salvar_pesos(FydAI_Camada *camada, FydAI_Registro *reg) {
    if (!camada || !reg || !camada->pesos) return FYDAI_ERRO;

    fydai_mem_set(reg, 0, sizeof(FydAI_Registro));
    fydai_str_copy_n(reg->nome, camada->nome, FYDAI_TAM_NOME);
    reg->quantidade = (size_t)camada->entrada * (size_t)camada->saida;
    reg->camada_idx = 0;
    reg->ativacao = (uint32_t)camada->ativacao;
    reg->precisao = (uint32_t)camada->precisao;
    reg->escala = camada->escala_w;
    reg->zero_point = 0.0f;

    if (camada->precisao == FYDAI_FLOAT32) {
        fydai_mem_copy(reg->dados_f32, camada->pesos, reg->quantidade * sizeof(float));
    } else if (camada->precisao == FYDAI_FLOAT16) {
        for (size_t i = 0; i < reg->quantidade; i++) {
            reg->dados_f16[i] = fydai_f32_to_f16(camada->pesos[i]);
        }
    } else if (camada->precisao == FYDAI_INT8 && reg->quantidade > 0) {
        float minv = camada->pesos[0];
        float maxv = camada->pesos[0];
        for (size_t i = 1; i < reg->quantidade; i++) {
            if (camada->pesos[i] < minv) minv = camada->pesos[i];
            if (camada->pesos[i] > maxv) maxv = camada->pesos[i];
        }
        float span = maxv - minv;
        if (fydai_fabsf(span) < 1e-12f) {
            reg->escala = 1.0f;
            reg->zero_point = 0.0f;
            for (size_t i = 0; i < reg->quantidade; i++) {
                reg->dados_i8[i] = 0;
            }
        } else {
            reg->escala = span / 255.0f;
            reg->zero_point = (-minv / reg->escala) - 128.0f;
            for (size_t i = 0; i < reg->quantidade; i++) {
                float q = fydai_roundf((camada->pesos[i] / reg->escala) + reg->zero_point);
                if (q < -128.0f) q = -128.0f;
                if (q > 127.0f) q = 127.0f;
                reg->dados_i8[i] = (int8_t)q;
            }
        }
    }
    return FYDAI_OK;
}

int fydai_carregar_modelo(FydAI_Rede *rede, int fd) {
    if (!rede || !rede->inicializada) return FYDAI_NAO_INICIALIZADO;

    FydAI_Registro reg;
    int resultado;

    for (uint32_t i = 0; i < rede->cabecalho.qtd_camadas; i++) {
        resultado = fydb_ler(fd, i * 2, &reg);
        if (resultado != FYDB_OK) return FYDAI_ERRO;
        resultado = fydai_carregar_pesos(&rede->camadas[i], &reg);
        if (resultado != FYDAI_OK) return resultado;

        resultado = fydb_ler(fd, i * 2 + 1, &reg);
        if (resultado != FYDB_OK) return FYDAI_ERRO;
        size_t esperado = (size_t)rede->camadas[i].saida;
        if (reg.quantidade != esperado) return FYDAI_DIMENSAO_ERRADA;

        if (reg.precisao == FYDAI_FLOAT32) {
            fydai_mem_copy(rede->camadas[i].vieses, reg.dados_f32, esperado * sizeof(float));
        } else if (reg.precisao == FYDAI_FLOAT16) {
            for (size_t j = 0; j < esperado; j++) {
                rede->camadas[i].vieses[j] = fydai_f16_to_f32(reg.dados_f16[j]);
            }
        }
    }

    uint8_t hash_lido[FYDAI_CHECKSUM_LEN];
    uint8_t hash_atual[FYDAI_CHECKSUM_LEN];
    fydai_mem_copy(hash_lido, rede->cabecalho.checksum, FYDAI_CHECKSUM_LEN);
    if (fydai_calcular_checksum(rede, hash_atual) != FYDAI_OK) return FYDAI_ERRO;
    if (fydai_mem_cmp(hash_lido, hash_atual, FYDAI_CHECKSUM_LEN) != 0) {
        return FYDAI_CHECKSUM_ERRADO;
    }

    return FYDAI_OK;
}

int fydai_salvar_modelo(FydAI_Rede *rede, int fd) {
    if (!rede || !rede->inicializada) return FYDAI_NAO_INICIALIZADO;

    FydAI_Registro reg;
    int resultado;

    if (fydai_calcular_checksum(rede, rede->cabecalho.checksum) != FYDAI_OK) {
        return FYDAI_ERRO;
    }

    for (uint32_t i = 0; i < rede->cabecalho.qtd_camadas; i++) {
        resultado = fydai_salvar_pesos(&rede->camadas[i], &reg);
        if (resultado != FYDAI_OK) return resultado;
        reg.camada_idx = i;
        resultado = fydb_escrever(fd, i * 2, &reg);
        if (resultado != FYDB_OK) return FYDAI_ERRO;

        fydai_mem_set(&reg, 0, sizeof(FydAI_Registro));
        fydai_str_copy_n(reg.nome, "vieses", FYDAI_TAM_NOME);
        reg.quantidade = (size_t)rede->camadas[i].saida;
        reg.camada_idx = i;
        reg.precisao = (uint32_t)rede->camadas[i].precisao;
        if (rede->camadas[i].precisao == FYDAI_FLOAT32) {
            fydai_mem_copy(reg.dados_f32, rede->camadas[i].vieses, reg.quantidade * sizeof(float));
        } else if (rede->camadas[i].precisao == FYDAI_FLOAT16) {
            for (size_t j = 0; j < reg.quantidade; j++) {
                reg.dados_f16[j] = fydai_f32_to_f16(rede->camadas[i].vieses[j]);
            }
        }
        resultado = fydb_escrever(fd, i * 2 + 1, &reg);
        if (resultado != FYDB_OK) return FYDAI_ERRO;
    }
    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 * FORWARD E ARGMAX
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_forward(FydAI_Rede *rede, const float *entrada, float *saida) {
    if (!rede || !rede->inicializada || !entrada || !saida) return FYDAI_ERRO;
    if (rede->cabecalho.qtd_camadas == 0) return FYDAI_ERRO;

    float buffer_a[FYDAI_MAX_NEURONIOS];
    float buffer_b[FYDAI_MAX_NEURONIOS];
    const float *atual = entrada;

    for (uint32_t c = 0; c < rede->cabecalho.qtd_camadas; c++) {
        FydAI_Camada *camada = &rede->camadas[c];
        if (camada->saida == 0 || camada->saida > FYDAI_MAX_NEURONIOS) {
            return FYDAI_ERRO;
        }

        float *destino = (c == rede->cabecalho.qtd_camadas - 1)
                         ? saida
                         : ((c % 2u == 0u) ? buffer_a : buffer_b);

        for (uint32_t j = 0; j < camada->saida; j++) {
            float soma = fydai_ler_vies_elem(camada, j);
            size_t base_idx = (size_t)j * (size_t)camada->entrada;
            for (uint32_t i = 0; i < camada->entrada; i++) {
                soma += atual[i] * fydai_ler_peso_elem(camada, base_idx + i);
            }
            destino[j] = fydai_ativar(soma, camada->ativacao);
        }

        if (camada->ativacao == FYDAI_ATIV_SOFTMAX) {
            fydai_softmax(destino, camada->saida);
        }

        atual = destino;
    }
    return FYDAI_OK;
}

void fydai_limpar(FydAI_Rede *rede) {
    if (!rede) return;
    for (uint32_t i = 0; i < rede->cabecalho.qtd_camadas; i++) {
        rede->camadas[i].pesos = (void *)0;
        rede->camadas[i].vieses = (void *)0;
    }
    if (rede->embedding) {
        fydai_embedding_limpar(rede->embedding);
        rede->embedding = (void *)0;
    }
    fydai_mem_set(rede, 0, sizeof(FydAI_Rede));
}

int fydai_argmax(const float *valores, size_t quantidade) {
    if (!valores || quantidade == 0) return -1;
    size_t indice_max = 0;
    float valor_max = valores[0];
    for (size_t i = 1; i < quantidade; i++) {
        if (valores[i] > valor_max) {
            valor_max = valores[i];
            indice_max = i;
        }
    }
    return (int)indice_max;
}

/* ══════════════════════════════════════════════════════════════════════════
 * EMBEDDING BARE-METAL
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_embedding_criar(FydAI_Embedding *emb, uint32_t vocab_tam, uint32_t dim) {
    if (!emb || vocab_tam == 0 || dim == 0 ||
        vocab_tam > FYDAI_MAX_VOCABULARIO || dim > FYDAI_MAX_ENTRADA) {
        return FYDAI_ERRO;
    }

    fydai_mem_set(emb, 0, sizeof(FydAI_Embedding));
    emb->tamanho_vocab = vocab_tam;
    emb->dim_vetor = dim;
    emb->vetores = (float *)fydai_arena_alloc((size_t)vocab_tam * (size_t)dim * sizeof(float));
    emb->vocabulario = (char **)fydai_arena_alloc((size_t)vocab_tam * sizeof(char *));

    if (!emb->vetores || !emb->vocabulario) {
        fydai_embedding_limpar(emb);
        return FYDAI_SEM_MEMORIA;
    }

    fydai_mem_set(emb->vetores, 0, (size_t)vocab_tam * (size_t)dim * sizeof(float));
    fydai_mem_set(emb->vocabulario, 0, (size_t)vocab_tam * sizeof(char *));
    return FYDAI_OK;
}

void fydai_embedding_limpar(FydAI_Embedding *emb) {
    if (!emb) return;
    fydai_mem_set(emb, 0, sizeof(FydAI_Embedding));
}

int fydai_embedding_adicionar_palavra(FydAI_Embedding *emb, const char *palavra, const float *vetor) {
    if (!emb || !palavra || !vetor || !emb->vetores || !emb->vocabulario) return FYDAI_ERRO;

    size_t stride = (size_t)emb->dim_vetor;
    for (uint32_t i = 0; i < emb->tamanho_vocab; i++) {
        if (emb->vocabulario[i] && fydai_str_eq(emb->vocabulario[i], palavra)) {
            fydai_mem_copy(&emb->vetores[(size_t)i * stride], vetor, stride * sizeof(float));
            return FYDAI_OK;
        }
    }

    size_t len = fydai_str_len(palavra);
    if (len >= FYDAI_TAM_NOME) len = FYDAI_TAM_NOME - 1;

    for (uint32_t i = 0; i < emb->tamanho_vocab; i++) {
        if (!emb->vocabulario[i]) {
            char *slot = (char *)fydai_arena_alloc(len + 1u);
            if (!slot) return FYDAI_SEM_MEMORIA;
            fydai_str_copy_n(slot, palavra, len + 1u);
            emb->vocabulario[i] = slot;
            fydai_mem_copy(&emb->vetores[(size_t)i * stride], vetor, stride * sizeof(float));
            return FYDAI_OK;
        }
    }
    return FYDAI_VOCAB_CHEIO;
}

int fydai_embedding_buscar(FydAI_Embedding *emb, const char *palavra, float *vetor_saida) {
    if (!emb || !palavra || !vetor_saida || !emb->vetores || !emb->vocabulario) return FYDAI_ERRO;

    size_t stride = (size_t)emb->dim_vetor;
    for (uint32_t i = 0; i < emb->tamanho_vocab; i++) {
        if (emb->vocabulario[i] && fydai_str_eq(emb->vocabulario[i], palavra)) {
            fydai_mem_copy(vetor_saida, &emb->vetores[(size_t)i * stride], stride * sizeof(float));
            return FYDAI_OK;
        }
    }
    return FYDAI_ERRO;
}

int fydai_embedding_indice_para_vetor(FydAI_Embedding *emb, uint32_t idx, float *vetor_saida) {
    if (!emb || !emb->vetores || idx >= emb->tamanho_vocab || !vetor_saida) return FYDAI_ERRO;
    size_t stride = (size_t)emb->dim_vetor;
    fydai_mem_copy(vetor_saida, &emb->vetores[(size_t)idx * stride], stride * sizeof(float));
    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 * QUANTIZACAO 16-BIT
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_quantizar_f32_para_f16(const float *src, uint16_t *dst, size_t n, float *escala) {
    if (!src || !dst || !escala) return FYDAI_ERRO;
    for (size_t i = 0; i < n; i++) {
        dst[i] = fydai_f32_to_f16(src[i]);
    }
    *escala = 1.0f;
    return FYDAI_OK;
}

int fydai_desquantizar_f16_para_f32(const uint16_t *src, float *dst, size_t n, float escala) {
    if (!src || !dst) return FYDAI_ERRO;
    float sc = (escala != 0.0f) ? escala : 1.0f;
    for (size_t i = 0; i < n; i++) {
        dst[i] = fydai_f16_to_f32(src[i]) * sc;
    }
    return FYDAI_OK;
}

int fydai_quantizar_camada(FydAI_Camada *camada) {
    if (!camada || camada->precisao != FYDAI_FLOAT32 || !camada->pesos || !camada->vieses) {
        return FYDAI_ERRO;
    }

    size_t n_pesos = (size_t)camada->entrada * (size_t)camada->saida;
    size_t n_vieses = (size_t)camada->saida;

    uint16_t *w_f16 = (uint16_t *)fydai_arena_alloc(n_pesos * sizeof(uint16_t));
    uint16_t *b_f16 = (uint16_t *)fydai_arena_alloc(n_vieses * sizeof(uint16_t));
    if (!w_f16 || !b_f16) return FYDAI_SEM_MEMORIA;

    for (size_t i = 0; i < n_pesos; i++) {
        w_f16[i] = fydai_f32_to_f16(camada->pesos[i]);
    }
    for (size_t i = 0; i < n_vieses; i++) {
        b_f16[i] = fydai_f32_to_f16(camada->vieses[i]);
    }

    camada->pesos = (float *)w_f16;
    camada->vieses = (float *)b_f16;
    camada->precisao = FYDAI_FLOAT16;
    camada->escala_w = 1.0f;
    camada->escala_b = 1.0f;

    return FYDAI_OK;
}

int fydai_desquantizar_camada(FydAI_Camada *camada) {
    if (!camada || camada->precisao != FYDAI_FLOAT16 || !camada->pesos || !camada->vieses) {
        return FYDAI_ERRO;
    }

    size_t n_pesos = (size_t)camada->entrada * (size_t)camada->saida;
    size_t n_vieses = (size_t)camada->saida;

    float *w_f32 = (float *)fydai_arena_alloc(n_pesos * sizeof(float));
    float *b_f32 = (float *)fydai_arena_alloc(n_vieses * sizeof(float));
    if (!w_f32 || !b_f32) return FYDAI_SEM_MEMORIA;

    const uint16_t *w_f16 = (const uint16_t *)camada->pesos;
    const uint16_t *b_f16 = (const uint16_t *)camada->vieses;

    for (size_t i = 0; i < n_pesos; i++) {
        w_f32[i] = fydai_f16_to_f32(w_f16[i]) * camada->escala_w;
    }
    for (size_t i = 0; i < n_vieses; i++) {
        b_f32[i] = fydai_f16_to_f32(b_f16[i]) * camada->escala_b;
    }

    camada->pesos = w_f32;
    camada->vieses = b_f32;
    camada->precisao = FYDAI_FLOAT32;

    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 * DETECCAO DE ANOMALIAS
 * ══════════════════════════════════════════════════════════════════════════ */
int fydai_anomalia_iniciar(FydAI_Anomalia *anom, uint32_t janela) {
    if (!anom || janela == 0 || janela > 1024) return FYDAI_ERRO;

    fydai_mem_set(anom, 0, sizeof(FydAI_Anomalia));
    anom->janela_tamanho = janela;
    anom->historico = (float *)fydai_arena_alloc((size_t)janela * (size_t)FYDAI_N_METRICAS * sizeof(float));

    if (!anom->historico) return FYDAI_SEM_MEMORIA;
    fydai_mem_set(anom->historico, 0, (size_t)janela * (size_t)FYDAI_N_METRICAS * sizeof(float));
    return FYDAI_OK;
}

int fydai_anomalia_adicionar_metrica(FydAI_Anomalia *anom, const char *nome, float media, float desvio) {
    if (!anom || anom->qtd_metricas >= FYDAI_N_METRICAS) return FYDAI_ERRO;

    FydAI_Metrica *m = &anom->metricas[anom->qtd_metricas];
    m->nome = nome;
    m->media = media;
    m->desvio = desvio;
    m->limite_superior = media + 3.0f * desvio;
    m->limite_inferior = media - 3.0f * desvio;
    m->contagem_anomalias = 0;
    anom->qtd_metricas++;
    return FYDAI_OK;
}

int fydai_anomalia_atualizar(FydAI_Anomalia *anom, uint32_t idx, float valor) {
    if (!anom || !anom->historico || idx >= anom->qtd_metricas) return FYDAI_ERRO;

    FydAI_Metrica *m = &anom->metricas[idx];
    size_t pos = (size_t)anom->ptr_historico * (size_t)FYDAI_N_METRICAS + (size_t)idx;
    anom->historico[pos] = valor;
    anom->ptr_historico = (anom->ptr_historico + 1u) % anom->janela_tamanho;

    if (valor > m->limite_superior || valor < m->limite_inferior) {
        m->contagem_anomalias++;
        return 1;
    }
    return 0;
}

int fydai_anomalia_verificar_todas(FydAI_Anomalia *anom, float *valores, uint8_t *resultados) {
    if (!anom || !anom->historico || !valores || !resultados) return FYDAI_ERRO;

    int total_anomalias = 0;
    size_t base = (size_t)anom->ptr_historico * (size_t)FYDAI_N_METRICAS;

    for (uint32_t i = 0; i < anom->qtd_metricas; i++) {
        FydAI_Metrica *m = &anom->metricas[i];
        anom->historico[base + (size_t)i] = valores[i];
        if (valores[i] > m->limite_superior || valores[i] < m->limite_inferior) {
            m->contagem_anomalias++;
            resultados[i] = 1;
            total_anomalias++;
        } else {
            resultados[i] = 0;
        }
    }

    anom->ptr_historico = (anom->ptr_historico + 1u) % anom->janela_tamanho;
    return total_anomalias;
}

void fydai_anomalia_limpar(FydAI_Anomalia *anom) {
    if (!anom) return;
    fydai_mem_set(anom, 0, sizeof(FydAI_Anomalia));
}
