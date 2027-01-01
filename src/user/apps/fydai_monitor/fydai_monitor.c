/* ============================================================================
 * FYDAI-MONITOR — Sistema de Detecção e Relatório de Falhas
 * Integração com módulo CVE do FydelisTech OS
 * Arquivo: fydai_monitor.c
 * ============================================================================ */

#include "core/fydai_monitor.h"
#include "core/fydb/fydb.h"
#include "security/fycrypto.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* ══════════════════════════════════════════════════════════════════════════
 *  fydai_monitor_iniciar
 * ════════════════════════════════════════════════════════════════════════ */
int fydai_monitor_iniciar(FydAI_Monitor *mon, const char *arquivo_relatorio) {
    if (!mon) return FYDAI_ERRO;

    memset(mon, 0, sizeof(FydAI_Monitor));
    mon->contador_id = 1;
    mon->inicializado = 1;

    // Abrir/criar arquivo de relatório no formato FYDB
    if (arquivo_relatorio) {
        mon->fd_relatorio = fydb_abrir(arquivo_relatorio, 1);
        if (mon->fd_relatorio < 0) {
            mon->fd_relatorio = fydb_criar(arquivo_relatorio,
                                            sizeof(FydAI_Falha),
                                            FYDAI_MAX_FALHAS_REGISTROS);
        }
        if (mon->fd_relatorio >= 0) {
            fydai_monitor_carregar(mon);
        }
    }
    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  fydai_monitor_registrar_falha — NÚCLEO DO SISTEMA DE RELATÓRIO
 * ════════════════════════════════════════════════════════════════════════ */
int fydai_monitor_registrar_falha(FydAI_Monitor *mon, uint32_t codigo,
                                   const char *mensagem, const char *arquivo,
                                   const char *funcao, uint32_t linha,
                                   FydAI_Severidade sev) {
    if (!mon || !mon->inicializado) return FYDAI_NAO_INICIALIZADO;

    // Encontrar espaço vazio no registro
    uint32_t idx = UINT32_MAX;
    for (uint32_t i = 0; i < FYDAI_MAX_FALHAS_REGISTROS; i++) {
        if (mon->registro[i].ativo == 0) {
            idx = i;
            break;
        }
    }

    if (idx == UINT32_MAX) {
        // Sobreescrever o mais antigo se cheio
        idx = 0;
        for (uint32_t i = 1; i < FYDAI_MAX_FALHAS_REGISTROS; i++) {
            if (mon->registro[i].timestamp < mon->registro[idx].timestamp)
                idx = i;
        }
    }

    FydAI_Falha *falha = &mon->registro[idx];

    // Preencher dados da falha
    falha->id_falha = mon->contador_id++;
    falha->timestamp = (uint64_t)time(NULL);
    falha->codigo_erro = codigo;
    falha->severidade = sev;
    falha->linha_codigo = linha;
    falha->contagem_ocorrencias = 1;
    falha->ativo = 1;
    falha->enviado_para_cve = 0;

    strncpy(falha->mensagem, mensagem, FYDAI_TAM_MSG_FALHA - 1);
    falha->mensagem[FYDAI_TAM_MSG_FALHA - 1] = '\0';

    snprintf(falha->local, FYDAI_TAM_LOCALIZACAO, "%s:%s", arquivo, funcao);
    falha->local[FYDAI_TAM_LOCALIZACAO - 1] = '\0';

    // Calcular hash do estado atual para auditoria
    SHA256_CTX ctx;
    sha256_inicia(&ctx);
    sha256_atualiza(&ctx, (uint8_t*)&falha->timestamp, sizeof(uint64_t));
    sha256_atualiza(&ctx, (uint8_t*)mensagem, strlen(mensagem));
    sha256_finaliza(&ctx, falha->hash_estado);

    // Atualizar contadores
    mon->total_inferencias++;
    mon->falhas_ocorridas++;

    // Salvar no banco automaticamente
    if (mon->fd_relatorio >= 0) {
        fydb_escrever(mon->fd_relatorio, idx, falha);
    }

    return falha->id_falha;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  fydai_monitor_verificar_rede — ANTES DE CADA INFERÊNCIA
 * ════════════════════════════════════════════════════════════════════════ */
int fydai_monitor_verificar_rede(FydAI_Monitor *mon, FydAI_Rede *rede) {
    if (!rede) {
        FYDAI_REGISTRAR_FALHA(mon, FYDAI_FALHA_MODELO_CORRUPTO,
                              "Ponteiro de rede nulo", FYDAI_SEV_CRITICA);
        return FYDAI_FALHA_MODELO_CORRUPTO;
    }

    if (!rede->inicializada) {
        FYDAI_REGISTRAR_FALHA(mon, FYDAI_FALHA_MODELO_CORRUPTO,
                              "Rede não inicializada", FYDAI_SEV_ALTA);
        return FYDAI_FALHA_MODELO_CORRUPTO;
    }

    if (rede->cabecalho.magic != FYDAI_MAGIC) {
        FYDAI_REGISTRAR_FALHA(mon, FYDAI_FALHA_MODELO_CORRUPTO,
                              "Cabeçalho inválido — modelo corrompido",
                              FYDAI_SEV_CRITICA);
        return FYDAI_FALHA_MODELO_CORRUPTO;
    }

    int valid = fydai_validar_modelo(rede);
    if (valid == FYDAI_CHECKSUM_ERRADO) {
        FYDAI_REGISTRAR_FALHA(mon, FYDAI_FALHA_CHECKSUM_INVALIDO,
                              "Checksum do modelo não confere — dados alterados",
                              FYDAI_SEV_CRITICA);
        return FYDAI_FALHA_CHECKSUM_INVALIDO;
    }

    // Verificar integridade de cada camada
    for (uint32_t i = 0; i < rede->cabecalho.qtd_camadas; i++) {
        FydAI_Camada *c = &rede->camadas[i];
        if (!c->pesos || !c->vieses) {
            char msg[128];
            snprintf(msg, 128, "Camada %u (%s) sem alocação de memória",
                     i, c->nome);
            FYDAI_REGISTRAR_FALHA(mon, FYDAI_FALHA_MEMORIA, msg, FYDAI_SEV_ALTA);
            return FYDAI_FALHA_MEMORIA;
        }
    }

    return FYDAI_OK;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  fydai_monitor_relatorio_resumo — EXIBIR STATUS GERAL
 * ════════════════════════════════════════════════════════════════════════ */
void fydai_monitor_relatorio_resumo(FydAI_Monitor *mon, char *buffer, size_t tam_buf) {
    if (!mon || !buffer || tam_buf == 0) return;

    size_t pos = 0;
    pos += snprintf(buffer + pos, tam_buf - pos,
        "╔══════════════════════════════════════════════════════════╗\n");
    pos += snprintf(buffer + pos, tam_buf - pos,
        "║    FYDAI — RELATÓRIO DE MONITORAMENTO E FALHAS           ║\n");
    pos += snprintf(buffer + pos, tam_buf - pos,
        "╠══════════════════════════════════════════════════════════╣\n");
    pos += snprintf(buffer + pos, tam_buf - pos,
        "║ Total de verificações: %-32u║\n", mon->total_inferencias);
    pos += snprintf(buffer + pos, tam_buf - pos,
        "║ Falhas registradas:    %-32u║\n", mon->falhas_ocorridas);
    pos += snprintf(buffer + pos, tam_buf - pos,
        "║ Falhas resolvidas:     %-32u║\n", mon->falhas_resolvidas);
    pos += snprintf(buffer + pos, tam_buf - pos,
        "║ Falhas ativas:         %-32u║\n", mon->falhas_ocorridas - mon->falhas_resolvidas);
    pos += snprintf(buffer + pos, tam_buf - pos,
        "╠══════════════════════════════════════════════════════════╣\n");

    uint32_t ativas = 0;
    for (uint32_t i = 0; i < FYDAI_MAX_FALHAS_REGISTROS; i++) {
        if (mon->registro[i].ativo) {
            FydAI_Falha *f = &mon->registro[i];
            const char *sev_str = "????";
            switch(f->severidade) {
                case FYDAI_SEV_INFORMATIVO: sev_str = "INFO"; break;
                case FYDAI_SEV_BAIXA: sev_str = "BAIXA"; break;
                case FYDAI_SEV_MEDIA: sev_str = "MEDIA"; break;
                case FYDAI_SEV_ALTA: sev_str = "ALTA"; break;
                case FYDAI_SEV_CRITICA: sev_str = "CRÍTICA"; break;
                default: sev_str = "DESCONH."; break;
            }
            pos += snprintf(buffer + pos, tam_buf - pos,
                "║ [%s] #%u — %s\n", sev_str, f->id_falha, f->mensagem);
            pos += snprintf(buffer + pos, tam_buf - pos,
                "║      em: %s (linha %u) — ocorrências: %u\n",
                f->local, f->linha_codigo, f->contagem_ocorrencias);
            ativas++;
        }
    }

    if (ativas == 0) {
        pos += snprintf(buffer + pos, tam_buf - pos,
            "║ ✅ Nenhuma falha ativa — sistema operacional normal       ║\n");
    }

    pos += snprintf(buffer + pos, tam_buf - pos,
        "╚══════════════════════════════════════════════════════════╝\n");
    buffer[tam_buf - 1] = '\0';
}

/* ══════════════════════════════════════════════════════════════════════════
 *  fydai_monitor_gerar_relatorio_cve — FORMATO PARA BANCO DE CVE
 * ════════════════════════════════════════════════════════════════════════ */
int fydai_monitor_gerar_relatorio_cve(FydAI_Monitor *mon, uint32_t indice,
                                       char *saida, size_t tam_saida) {
    if (!mon || !saida || indice >= FYDAI_MAX_FALHAS_REGISTROS)
        return FYDAI_ERRO;

    FydAI_Falha *f = &mon->registro[indice];
    if (!f->ativo) return FYDAI_ERRO;

    const char *sev_cvss;
    switch(f->severidade) {
        case FYDAI_SEV_BAIXA:    sev_cvss = "CVSS:3.1/AV:L/AC:L/PR:N/UI:N/S:U/C:N/I:L/A:N (Baixa)"; break;
        case FYDAI_SEV_MEDIA:    sev_cvss = "CVSS:3.1/AV:L/AC:L/PR:N/UI:N/S:U/C:L/I:L/A:N (Média)";
		#include "fydai.h"
#include "fydai_monitor.h"

int main() {
    FydAI_Rede rede;
    FydAI_Monitor monitor;

    // 1. Iniciar monitoramento
    fydai_monitor_iniciar(&monitor, "fydai_falhas.fydb");

    // 2. Inicializar rede
    fydai_iniciar(&rede, "AssistenteComandos");
    fydai_adicionar_camada(&rede, "entrada", 16, 32, FYDAI_ATIV_RELU);
    fydai_adicionar_camada(&rede, "saida", 32, 8, FYDAI_ATIV_SOFTMAX);

    // 3. Verificar rede antes de usar
    int verificado = fydai_monitor_verificar_rede(&monitor, &rede);
    if (verificado != FYDAI_OK) {
        char relatorio[4096];
        fydai_monitor_relatorio_resumo(&monitor, relatorio, sizeof(relatorio));
        printf("%s\n", relatorio);
        return 1;
    }

    // 4. Usar a rede — com verificação automática
    float entrada[16] = {0.5f, 0.8f, 0.2f, /* ... */};
    float saida[8];

    if (fydai_forward(&rede, entrada, saida) != FYDAI_OK) {
        printf("⚠️ Falha durante inferência!\n");
    }

    // 5. Gerar relatório para o banco de CVE
    char relatorio_cve[2048];
    for (uint32_t i = 0; i < FYDAI_MAX_FALHAS_REGISTROS; i++) {
        if (monitor.registro[i].ativo) {
            fydai_monitor_gerar_relatorio_cve(&monitor, i, relatorio_cve, sizeof(relatorio_cve));
            printf("%s\n", relatorio_cve);
        }
    }

    // 6. Limpar
    fydai_limpar(&rede);
    fydai_monitor_limpar(&monitor);
    return 0;
}

