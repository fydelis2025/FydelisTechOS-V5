/* Modulo HTTPS/TLS do FydelisTechOS (fyd_): cliente TLS 1.3 real.
   - Cipher: TLS_AES_128_GCM_SHA256; grupo: X25519; SNI enviado.
   - CertificateVerify: ECDSA P-256/P-384 e RSA-PSS (SHA-256/384).
   - Cadeia X.509 validada ate uma raiz embutida (fyd_raizes.h) ou
     raiz extra do dono (/fyd/seguranca/raiz.der). Hostname (SAN),
     validade (relogio RTC) e assinaturas conferidos. Se algo falhar,
     erro claro por etapa - nunca fingimos conexao segura.
   - Transporte agnostico: quem chama alimenta bytes TCP e recebe
     bytes para enviar / texto claro da aplicacao.
   Autor: Adiel Santos Fontes. */
#ifndef FYD_TLS_H
#define FYD_TLS_H
#include <stdint.h>
#include <stddef.h>

typedef int  (*fyd_tls_enviar_fn)(void *ctx, const uint8_t *dados, int len);
typedef void (*fyd_tls_receber_fn)(void *ctx, const uint8_t *dados, int len);
typedef void (*fyd_tls_aleatorio_fn)(uint8_t *saida, int len);
typedef uint64_t (*fyd_tls_tempo_fn)(void); /* segundos desde 1970 (UTC) */

typedef struct {
    const char *host;                 /* nome p/ SNI e validacao SAN */
    fyd_tls_enviar_fn enviar;         /* bytes crus p/ o TCP */
    fyd_tls_receber_fn receber;       /* texto claro da aplicacao */
    void *ctx;
    fyd_tls_aleatorio_fn aleatorio;
    fyd_tls_tempo_fn tempo;
    const uint8_t *raiz_extra_der;    /* raiz do dono (opcional) */
    int raiz_extra_tam;
} FydTlsConfig;

/* 0 ok (ClientHello enviado), -1 erro imediato */
int fyd_tls_iniciar(const FydTlsConfig *cfg);
/* Alimenta bytes vindos do TCP. 0 ok, -1 erro (ver fyd_tls_erro). */
int fyd_tls_alimentar(const uint8_t *dados, int len);
/* Envia dados da aplicacao (so apos handshake). 0 ok, -1 erro. */
int fyd_tls_enviar_app(const uint8_t *dados, int len);
/* 0 parado, 1 handshake, 2 estabelecido, 3 fechado, -1 erro */
int fyd_tls_estado(void);
const char *fyd_tls_erro(void);
/* Resumo honesto: cipher, host validado, emissor do certificado. */
const char *fyd_tls_info(void);
void fyd_tls_fechar(void); /* close_notify e limpa segredos */

#endif
