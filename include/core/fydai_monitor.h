/* ============================================================================
 * FYDAI-MONITOR — Deteccao e Relatorio de Falhas do Modulo de IA
 * Integracao com: Modulo CVE / Controle de Bugs do FydelisTech OS
 * Arquivo: fydai_monitor.h
 * Padrao: FydelisTech OS x86_64 (-ffreestanding -nostdlib, sem libc/<time.h>)
 * ============================================================================ */

#ifndef FYDAI_MONITOR_H
#define FYDAI_MONITOR_H

#include <stdint.h>
#include <stddef.h>
#include "core/fydai.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ══════════════════════════════════════════════════════════════════════════
 * CODIGOS DE STATUS E FALHA
 * ══════════════════════════════════════════════════════════════════════════ */

#define FYDAI_STATUS_OK                0
#define FYDAI_FALHA_MEMORIA           -100
#define FYDAI_FALHA_INFERENCIA        -101
#define FYDAI_FALHA_MODELO_CORRUPTO   -102
#define FYDAI_FALHA_EMBEDDING         -103
#define FYDAI_FALHA_QUANTIZACAO       -104
#define FYDAI_FALHA_ANOMALIA_ALTA     -105
#define FYDAI_FALHA_CHECKSUM_INVALIDO -106
#define FYDAI_FALHA_INTEGRACAO_FYDB   -107
#define FYDAI_FALHA_DECODIFICACAO     -108

/* ══════════════════════════════════════════════════════════════════════════
 * NIVEL DE SEVERIDADE — Alinhado com padrao CVE / CVSS
 * ══════════════════════════════════════════════════════════════════════════ */

typedef enum {
    FYDAI_SEV_DESCONHECIDO = 0,
    FYDAI_SEV_INFORMATIVO  = 1,
    FYDAI_SEV_BAIXA        = 2,
    FYDAI_SEV_MEDIA        = 3,
    FYDAI_SEV_ALTA         = 4,
    FYDAI_SEV_CRITICA      = 5
} FydAI_Severidade;

/* ══════════════════════════════════════════════════════════════════════════
 * ESTRUTURA DE REGISTRO DE FALHA — FYDB e Modulo CVE
 * ══════════════════════════════════════════════════════════════════════════ */

#define FYDAI_MAX_FALHAS_REGISTROS   128u
#define FYDAI_TAM_MSG_FALHA          256u
#define FYDAI_TAM_LOCALIZACAO        64u
#define FYDAI_TAM_HASH               64u

#pragma pack(push, 1)
typedef struct {
    uint32_t         id_falha;
    uint64_t         timestamp;
    uint32_t         codigo_erro;
    char             mensagem[FYDAI_TAM_MSG_FALHA];
    char             local[FYDAI_TAM_LOCALIZACAO];
    uint32_t         linha_codigo;
    uint32_t         contagem_ocorrencias;
    FydAI_Severidade severidade;
    char             modelo_usado[FYDAI_TAM_NOME];
    uint8_t          hash_estado[FYDAI_TAM_HASH];
    uint8_t          ativo;
    uint8_t          enviado_para_cve;
    char             observacao[FYDAI_TAM_MSG_FALHA];
} FydAI_Falha;
#pragma pack(pop)

/* ══════════════════════════════════════════════════════════════════════════
 * SISTEMA DE MONITORAMENTO COMPLETO
 * ══════════════════════════════════════════════════════════════════════════ */

typedef struct {
    uint32_t    total_inferencias;
    uint32_t    falhas_ocorridas;
    uint32_t    falhas_resolvidas;
    uint32_t    contador_id;
    FydAI_Falha registro[FYDAI_MAX_FALHAS_REGISTROS];
    uint8_t     inicializado;
    int         fd_relatorio;
} FydAI_Monitor;

/* ══════════════════════════════════════════════════════════════════════════
 * MACROS DE DETECCAO
 * ══════════════════════════════════════════════════════════════════════════ */

#define FYDAI_REGISTRAR_FALHA(monitor, codigo, msg, sev) \
    fydai_monitor_registrar_falha((monitor), (codigo), (msg), \
                                  __FILE__, __func__, __LINE__, (sev))

#define FYDAI_VERIFICAR(condicao, monitor, codigo, msg, sev) \
    do { \
        if (!(condicao)) { \
            FYDAI_REGISTRAR_FALHA((monitor), (codigo), (msg), (sev)); \
            return (codigo); \
        } \
    } while (0)

/* ══════════════════════════════════════════════════════════════════════════
 * PROTOTIPOS DAS FUNCOES
 * ══════════════════════════════════════════════════════════════════════════ */

int  fydai_monitor_iniciar(FydAI_Monitor *mon, const char *arquivo_relatorio);
int  fydai_monitor_registrar_falha(FydAI_Monitor *mon, uint32_t codigo,
                                   const char *mensagem, const char *arquivo,
                                   const char *funcao, uint32_t linha,
                                   FydAI_Severidade sev);
int  fydai_monitor_verificar_rede(FydAI_Monitor *mon, FydAI_Rede *rede);
void fydai_monitor_relatorio_resumo(FydAI_Monitor *mon, char *buffer, size_t tam_buf);
int  fydai_monitor_gerar_relatorio_cve(FydAI_Monitor *mon, uint32_t indice,
                                      char *saida, size_t tam_saida);
int  fydai_monitor_resolver_falha(FydAI_Monitor *mon, uint32_t id_falha, const char *solucao);
int  fydai_monitor_salvar(FydAI_Monitor *mon);
int  fydai_monitor_carregar(FydAI_Monitor *mon);
void fydai_monitor_limpar(FydAI_Monitor *mon);

#ifdef __cplusplus
}
#endif

#endif /* FYDAI_MONITOR_H */
