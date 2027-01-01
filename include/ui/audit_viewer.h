/* ============================================================================
 * FYDELIS GUI — Visualizador de Auditoria
 * FydelisTechOS v4.2 · Salvador, Bahia
 * Menu Iniciar → Painel de Controle → Auditoria do Sistema
 * ============================================================================ */

#ifndef AUDIT_VIEWER_H
#define AUDIT_VIEWER_H

#include "security/fyd_audit.h"
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ══════════════════════════════════════════════════════════════════════════
 *  CONFIGURAÇÃO DA JANELA
 * ════════════════════════════════════════════════════════════════════════ */

#define AUDITWIN_LARGURA   720
#define AUDITWIN_ALTURA    480
#define AUDITWIN_MARGEM     10
#define AUDITWIN_LINHA_ALTURA 18

#define AUDITWIN_MAX_LINHAS  ((AUDITWIN_ALTURA - 80) / AUDITWIN_LINHA_ALTURA)

/* ══════════════════════════════════════════════════════════════════════════
 *  CORES DO PAINEL DE AUDITORIA
 * ════════════════════════════════════════════════════════════════════════ */

#define COR_AUDIT_FUNDO        0x181818   // Cinza escuro
#define COR_AUDIT_BORDA        0x4A90E2   // Azul
#define COR_AUDIT_TITULO       0xFFFFFF   // Branco
#define COR_AUDIT_INFO         0x88CC88   // Verde
#define COR_AUDIT_AVISO        0xDDDD44   // Amarelo
#define COR_AUDIT_ALERTA       0xEE8844   // Laranja
#define COR_AUDIT_CRITICO      0xEE4444   // Vermelho
#define COR_AUDIT_TEXTO        0xC8C8C8   // Cinza claro
#define COR_AUDIT_CABECALHO    0x303030   // Cinza médio

/* ══════════════════════════════════════════════════════════════════════════
 *  ESTRUTURA DA JANELA
 * ════════════════════════════════════════════════════════════════════════ */

typedef struct {
    int           aberto;
    int           scroll_pos;
    int           selecionado;
    Audit_Registro cache[AUDITWIN_MAX_LINHAS];
    size_t        qtd_cache;
    char          filtro_nivel;
    uint32_t      filtro_desde;
    uint32_t      filtro_ate;
    uint32_t      filtro_uid;
    int           filtro_tipo;
} AuditViewer;

/* ══════════════════════════════════════════════════════════════════════════
 *  FUNÇÕES PÚBLICAS
 * ════════════════════════════════════════════════════════════════════════ */

// Criar e abrir janela
void auditviewer_abrir(void);

// Fechar janela
void auditviewer_fechar(void);

// Atualizar dados do log
void auditviewer_atualizar(void);

// Navegação
void auditviewer_scroll_cima(void);
void auditviewer_scroll_baixo(void);
void auditviewer_filtro_ciclo(void);

// Desenhar tudo — chamada pelo loop principal da GUI
void auditviewer_desenhar(void);

// Tratar entrada do teclado
void auditviewer_tratar_tecla(uint8_t tecla);
void auditviewer_definir_filtro(uint32_t desde,uint32_t ate,uint32_t uid,int tipo);
int auditviewer_exportar(const char*caminho);

#ifdef __cplusplus
}
#endif
#endif // AUDIT_VIEWER_H
