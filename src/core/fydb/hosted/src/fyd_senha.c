/* fyd_senha.c — SHA-256, HMAC e PBKDF2 próprios, auditáveis.
 * Autor: Adiel Santos Fontes · Muse coautor. */
#include "fyd_senha.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <unistd.h>
#include <fcntl.h>
#endif

typedef struct {
    uint32_t fyd_estado[8];
    uint64_t fyd_bits;
    unsigned char fyd_bloco[64];
    size_t fyd_usado;
} FydSha256;

static const uint32_t fyd_k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

#define FYD_ROTR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void fyd_sha256_bloco(FydSha256 *fyd_s, const unsigned char *fyd_p) {
    uint32_t fyd_w[64];
    for (int fyd_i = 0; fyd_i < 16; fyd_i++)
        fyd_w[fyd_i] = ((uint32_t)fyd_p[fyd_i * 4] << 24) | ((uint32_t)fyd_p[fyd_i * 4 + 1] << 16) |
                       ((uint32_t)fyd_p[fyd_i * 4 + 2] << 8) | (uint32_t)fyd_p[fyd_i * 4 + 3];
    for (int fyd_i = 16; fyd_i < 64; fyd_i++) {
        uint32_t fyd_s0 = FYD_ROTR(fyd_w[fyd_i - 15], 7) ^ FYD_ROTR(fyd_w[fyd_i - 15], 18) ^ (fyd_w[fyd_i - 15] >> 3);
        uint32_t fyd_s1 = FYD_ROTR(fyd_w[fyd_i - 2], 17) ^ FYD_ROTR(fyd_w[fyd_i - 2], 19) ^ (fyd_w[fyd_i - 2] >> 10);
        fyd_w[fyd_i] = fyd_w[fyd_i - 16] + fyd_s0 + fyd_w[fyd_i - 7] + fyd_s1;
    }
    uint32_t fyd_a = fyd_s->fyd_estado[0], fyd_b = fyd_s->fyd_estado[1],
             fyd_c = fyd_s->fyd_estado[2], fyd_d = fyd_s->fyd_estado[3],
             fyd_e = fyd_s->fyd_estado[4], fyd_f = fyd_s->fyd_estado[5],
             fyd_g = fyd_s->fyd_estado[6], fyd_h = fyd_s->fyd_estado[7];
    for (int fyd_i = 0; fyd_i < 64; fyd_i++) {
        uint32_t fyd_S1 = FYD_ROTR(fyd_e, 6) ^ FYD_ROTR(fyd_e, 11) ^ FYD_ROTR(fyd_e, 25);
        uint32_t fyd_ch = (fyd_e & fyd_f) ^ ((~fyd_e) & fyd_g);
        uint32_t fyd_t1 = fyd_h + fyd_S1 + fyd_ch + fyd_k[fyd_i] + fyd_w[fyd_i];
        uint32_t fyd_S0 = FYD_ROTR(fyd_a, 2) ^ FYD_ROTR(fyd_a, 13) ^ FYD_ROTR(fyd_a, 22);
        uint32_t fyd_maj = (fyd_a & fyd_b) ^ (fyd_a & fyd_c) ^ (fyd_b & fyd_c);
        uint32_t fyd_t2 = fyd_S0 + fyd_maj;
        fyd_h = fyd_g; fyd_g = fyd_f; fyd_f = fyd_e; fyd_e = fyd_d + fyd_t1;
        fyd_d = fyd_c; fyd_c = fyd_b; fyd_b = fyd_a; fyd_a = fyd_t1 + fyd_t2;
    }
    fyd_s->fyd_estado[0] += fyd_a; fyd_s->fyd_estado[1] += fyd_b;
    fyd_s->fyd_estado[2] += fyd_c; fyd_s->fyd_estado[3] += fyd_d;
    fyd_s->fyd_estado[4] += fyd_e; fyd_s->fyd_estado[5] += fyd_f;
    fyd_s->fyd_estado[6] += fyd_g; fyd_s->fyd_estado[7] += fyd_h;
}

static void fyd_sha256_iniciar(FydSha256 *fyd_s) {
    static const uint32_t fyd_inicial[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(fyd_s->fyd_estado, fyd_inicial, sizeof fyd_inicial);
    fyd_s->fyd_bits = 0;
    fyd_s->fyd_usado = 0;
}

static void fyd_sha256_atualizar(FydSha256 *fyd_s, const unsigned char *fyd_dados, size_t fyd_tam) {
    fyd_s->fyd_bits += (uint64_t)fyd_tam * 8;
    while (fyd_tam) {
        size_t fyd_cabe = 64 - fyd_s->fyd_usado;
        size_t fyd_n = fyd_tam < fyd_cabe ? fyd_tam : fyd_cabe;
        memcpy(fyd_s->fyd_bloco + fyd_s->fyd_usado, fyd_dados, fyd_n);
        fyd_s->fyd_usado += fyd_n;
        fyd_dados += fyd_n;
        fyd_tam -= fyd_n;
        if (fyd_s->fyd_usado == 64) {
            fyd_sha256_bloco(fyd_s, fyd_s->fyd_bloco);
            fyd_s->fyd_usado = 0;
        }
    }
}

static void fyd_sha256_final(FydSha256 *fyd_s, unsigned char fyd_saida[32]) {
    uint64_t fyd_bits = fyd_s->fyd_bits;
    unsigned char fyd_um = 0x80;
    fyd_sha256_atualizar(fyd_s, &fyd_um, 1);
    fyd_s->fyd_bits = fyd_bits;
    unsigned char fyd_zero = 0;
    while (fyd_s->fyd_usado != 56) fyd_sha256_atualizar(fyd_s, &fyd_zero, 1);
    unsigned char fyd_len[8];
    for (int fyd_i = 0; fyd_i < 8; fyd_i++) fyd_len[fyd_i] = (unsigned char)(fyd_bits >> (56 - fyd_i * 8));
    /* escreve o tamanho sem mexer no contador */
    memcpy(fyd_s->fyd_bloco + 56, fyd_len, 8);
    fyd_sha256_bloco(fyd_s, fyd_s->fyd_bloco);
    for (int fyd_i = 0; fyd_i < 8; fyd_i++) {
        fyd_saida[fyd_i * 4] = (unsigned char)(fyd_s->fyd_estado[fyd_i] >> 24);
        fyd_saida[fyd_i * 4 + 1] = (unsigned char)(fyd_s->fyd_estado[fyd_i] >> 16);
        fyd_saida[fyd_i * 4 + 2] = (unsigned char)(fyd_s->fyd_estado[fyd_i] >> 8);
        fyd_saida[fyd_i * 4 + 3] = (unsigned char)fyd_s->fyd_estado[fyd_i];
    }
}

typedef struct { FydSha256 fyd_interno; FydSha256 fyd_externo; } FydHmac;

static void fyd_hmac_iniciar(FydHmac *fyd_h, const unsigned char *fyd_chave, size_t fyd_tam_chave) {
    unsigned char fyd_chave_bloco[64];
    memset(fyd_chave_bloco, 0, sizeof fyd_chave_bloco);
    if (fyd_tam_chave > 64) {
        FydSha256 fyd_s;
        fyd_sha256_iniciar(&fyd_s);
        fyd_sha256_atualizar(&fyd_s, fyd_chave, fyd_tam_chave);
        fyd_sha256_final(&fyd_s, fyd_chave_bloco);
    } else {
        memcpy(fyd_chave_bloco, fyd_chave, fyd_tam_chave);
    }
    unsigned char fyd_pad[64];
    for (int fyd_i = 0; fyd_i < 64; fyd_i++) fyd_pad[fyd_i] = (unsigned char)(fyd_chave_bloco[fyd_i] ^ 0x36);
    fyd_sha256_iniciar(&fyd_h->fyd_interno);
    fyd_sha256_atualizar(&fyd_h->fyd_interno, fyd_pad, 64);
    for (int fyd_i = 0; fyd_i < 64; fyd_i++) fyd_pad[fyd_i] = (unsigned char)(fyd_chave_bloco[fyd_i] ^ 0x5c);
    fyd_sha256_iniciar(&fyd_h->fyd_externo);
    fyd_sha256_atualizar(&fyd_h->fyd_externo, fyd_pad, 64);
}

static void fyd_hmac_calcular(const FydHmac *fyd_h, const unsigned char *fyd_msg,
                              size_t fyd_tam_msg, unsigned char fyd_saida[32]) {
    FydSha256 fyd_s = fyd_h->fyd_interno;
    fyd_sha256_atualizar(&fyd_s, fyd_msg, fyd_tam_msg);
    unsigned char fyd_interno[32];
    fyd_sha256_final(&fyd_s, fyd_interno);
    fyd_s = fyd_h->fyd_externo;
    fyd_sha256_atualizar(&fyd_s, fyd_interno, 32);
    fyd_sha256_final(&fyd_s, fyd_saida);
}

static void fyd_pbkdf2(const char *fyd_senha, const unsigned char *fyd_salt, size_t fyd_tam_salt,
                       int fyd_iteracoes, unsigned char fyd_saida[32]) {
    FydHmac fyd_h;
    fyd_hmac_iniciar(&fyd_h, (const unsigned char *)fyd_senha, strlen(fyd_senha));
    unsigned char fyd_msg[64];
    memcpy(fyd_msg, fyd_salt, fyd_tam_salt);
    fyd_msg[fyd_tam_salt] = 0; fyd_msg[fyd_tam_salt + 1] = 0;
    fyd_msg[fyd_tam_salt + 2] = 0; fyd_msg[fyd_tam_salt + 3] = 1;
    unsigned char fyd_u[32];
    fyd_hmac_calcular(&fyd_h, fyd_msg, fyd_tam_salt + 4, fyd_u);
    memcpy(fyd_saida, fyd_u, 32);
    for (int fyd_i = 1; fyd_i < fyd_iteracoes; fyd_i++) {
        fyd_hmac_calcular(&fyd_h, fyd_u, 32, fyd_u);
        for (int fyd_j = 0; fyd_j < 32; fyd_j++) fyd_saida[fyd_j] ^= fyd_u[fyd_j];
    }
}

static int fyd_aleatorio(unsigned char *fyd_buf, size_t fyd_tam) {
#ifdef _WIN32
    return BCryptGenRandom(NULL, fyd_buf, (ULONG)fyd_tam, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? 0 : -1;
#else
    int fyd_fd = open("/dev/urandom", O_RDONLY);
    if (fyd_fd < 0) return -1;
    size_t fyd_lido = 0;
    while (fyd_lido < fyd_tam) {
        ssize_t fyd_n = read(fyd_fd, fyd_buf + fyd_lido, fyd_tam - fyd_lido);
        if (fyd_n <= 0) { close(fyd_fd); return -1; }
        fyd_lido += (size_t)fyd_n;
    }
    close(fyd_fd);
    return 0;
#endif
}

static void fyd_para_hex(const unsigned char *fyd_dados, size_t fyd_tam, char *fyd_saida) {
    static const char *fyd_hex = "0123456789abcdef";
    for (size_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++) {
        fyd_saida[fyd_i * 2] = fyd_hex[fyd_dados[fyd_i] >> 4];
        fyd_saida[fyd_i * 2 + 1] = fyd_hex[fyd_dados[fyd_i] & 15];
    }
    fyd_saida[fyd_tam * 2] = '\0';
}

static int fyd_de_hex(const char *fyd_hex, unsigned char *fyd_saida, size_t fyd_tam) {
    if (strlen(fyd_hex) != fyd_tam * 2) return -1;
    for (size_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++) {
        char fyd_par[3] = {fyd_hex[fyd_i * 2], fyd_hex[fyd_i * 2 + 1], 0};
        char *fyd_fim = NULL;
        long fyd_v = strtol(fyd_par, &fyd_fim, 16);
        if (!fyd_fim || *fyd_fim) return -1;
        fyd_saida[fyd_i] = (unsigned char)fyd_v;
    }
    return 0;
}

int fyd_senha_formato_hash(const char *fyd_texto) {
    return fyd_texto && strncmp(fyd_texto, "pbkdf2-sha256$", 14) == 0;
}

int fyd_senha_gerar(const char *fyd_senha, char *fyd_saida, size_t fyd_tam) {
    if (!fyd_senha || !*fyd_senha || !fyd_saida || fyd_tam < FYD_SENHA_TAM_GUARDADA) return -1;
    unsigned char fyd_salt[16];
    if (fyd_aleatorio(fyd_salt, sizeof fyd_salt) != 0) return -1;
    unsigned char fyd_hash[32];
    fyd_pbkdf2(fyd_senha, fyd_salt, sizeof fyd_salt, FYD_SENHA_ITERACOES, fyd_hash);
    char fyd_salt_hex[33], fyd_hash_hex[65];
    fyd_para_hex(fyd_salt, sizeof fyd_salt, fyd_salt_hex);
    fyd_para_hex(fyd_hash, sizeof fyd_hash, fyd_hash_hex);
    snprintf(fyd_saida, fyd_tam, "pbkdf2-sha256$%d$%s$%s",
             FYD_SENHA_ITERACOES, fyd_salt_hex, fyd_hash_hex);
    return 0;
}

int fyd_senha_conferir(const char *fyd_senha, const char *fyd_guardada) {
    if (!fyd_senha || !fyd_guardada) return -1;
    int fyd_iteracoes = 0;
    char fyd_salt_hex[64] = "", fyd_hash_hex[128] = "";
    if (sscanf(fyd_guardada, "pbkdf2-sha256$%d$%63[^$]$%127s",
               &fyd_iteracoes, fyd_salt_hex, fyd_hash_hex) != 3) return -1;
    if (fyd_iteracoes < 1000 || fyd_iteracoes > 5000000) return -1;
    unsigned char fyd_salt[16], fyd_esperado[32], fyd_calculado[32];
    if (fyd_de_hex(fyd_salt_hex, fyd_salt, sizeof fyd_salt) != 0) return -1;
    if (fyd_de_hex(fyd_hash_hex, fyd_esperado, sizeof fyd_esperado) != 0) return -1;
    fyd_pbkdf2(fyd_senha, fyd_salt, sizeof fyd_salt, fyd_iteracoes, fyd_calculado);
    unsigned char fyd_dif = 0;
    for (int fyd_i = 0; fyd_i < 32; fyd_i++) fyd_dif |= (unsigned char)(fyd_calculado[fyd_i] ^ fyd_esperado[fyd_i]);
    return fyd_dif == 0 ? 1 : 0;
}
