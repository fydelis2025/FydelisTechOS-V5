/* ============================================================================
 * FYD_AUDIT — Módulo de Auditoria do Sistema
 * FydelisTechOS · Sem Libc · Freestanding
 * Versão: 1.0 · 23/11/2026 · Salvador, Bahia
 * ============================================================================ */

#ifndef FYD_AUDIT_H
#define FYD_AUDIT_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ══════════════════════════════════════════════════════════════════════════
 *  TIPOS DE EVENTO AUDITÁVEL
 * ════════════════════════════════════════════════════════════════════════ */

typedef enum {
    AUDIT_TIPO_NENHUM = 0,

    // 🔐 Autenticação
    AUDIT_LOGIN_SUCESSO,       // Login bem-sucedido
    AUDIT_LOGIN_FALHA,         // Tentativa de login falha
    AUDIT_LOGOUT,              // Saída do sistema

    // 📂 Arquivos
    AUDIT_ARQUIVO_LEITURA,     // Arquivo lido
    AUDIT_ARQUIVO_ESCRITA,     // Arquivo modificado
    AUDIT_ARQUIVO_CRIADO,      // Arquivo criado
    AUDIT_ARQUIVO_EXCLUIDO,    // Arquivo removido

    // 🔑 Segurança
    AUDIT_ACESSO_NEGADO,       // Tentativa de acesso sem permissão
    AUDIT_CHAVE_USADA,         // Operação com chave criptográfica
    AUDIT_CONFIG_ALTERADA,     // Configuração de segurança alterada

    // 🖥️ Sistema
    AUDIT_SYS_INICIO,          // Sistema inicializado
    AUDIT_SYS_DESLIGADO,       // Sistema desligado
    AUDIT_VERIFICACAO_INTEGRIDADE, // Verificação de hash/assinatura
    AUDIT_LOGIN_BLOQUEIO,
    AUDIT_USUARIO_CRIADO,
    AUDIT_ADMIN_CRIADO,
    AUDIT_SENHA_ALTERADA,
    AUDIT_INSTALACAO,
    AUDIT_FYDAI,
    AUDIT_NEURALESE,
    AUDIT_FYDB,
    AUDIT_CAMERA /* no fim: nao desloca valores ja gravados */
} Audit_TipoEvento;

/* ══════════════════════════════════════════════════════════════════════════
 *  NÍVEIS DE SEVERIDADE
 * ════════════════════════════════════════════════════════════════════════ */

typedef enum {
    AUDIT_INFO = 0,     // Rotina — sistema inicializado, arquivo lido
    AUDIT_AVISO,        // Atenção — configuração alterada
    AUDIT_ALERTA,       // Suspeito — falha de login, acesso negado
    AUDIT_CRITICO       // Emergência — múltiplas falhas, integridade comprometida
} Audit_Nivel;

/* ══════════════════════════════════════════════════════════════════════════
 *  ESTRUTURA DE UM REGISTRO DE AUDITORIA
 * ════════════════════════════════════════════════════════════════════════ */

#define AUDIT_MENSAGEM_MAX   96
#define AUDIT_CAMINHO_MAX    64
#define AUDIT_HASH_TAMANHO   32   // SHA-256 = 32 bytes

typedef struct {
    uint64_t         sequencia;                          // Número do registro
    uint32_t         timestamp;                          // Tempo (segundos)
    Audit_TipoEvento tipo;                               // Tipo de evento
    Audit_Nivel      nivel;                              // Severidade
    uint32_t         usuario;                            // ID do usuário (0=kernel)
    char             caminho[AUDIT_CAMINHO_MAX];        // Arquivo/recurso afetado
    char             mensagem[AUDIT_MENSAGEM_MAX];      // Descrição curta
    uint8_t          hash_entrada[AUDIT_HASH_TAMANHO];  // Hash de integridade
} Audit_Registro;

/* ══════════════════════════════════════════════════════════════════════════
 *  FUNÇÕES PÚBLICAS
 * ════════════════════════════════════════════════════════════════════════ */

// Inicializar sistema de auditoria
void     audit_inicializar(void *buffer, size_t tamanho_buffer);

// Registrar um evento
void     audit_registrar(Audit_TipoEvento tipo, Audit_Nivel nivel,
                         const char *caminho, const char *mensagem);

// Consulta
size_t   audit_contar(void);
bool     audit_ler(size_t indice, Audit_Registro *reg);

// Verificação de integridade do log
bool     audit_verificar_integridade(void);

// Despejar log para um buffer/arquivo
size_t   audit_exportar(char *saida, size_t tam_saida);
// V5 integrado: persistência encadeada no fydb e filtro do viewer.
int      audit_inicializar_fydb(void);
void     audit_definir_usuario(uint32_t uid,const char*nome);
int      audit_filtrar(uint32_t desde,uint32_t ate,uint32_t uid,int tipo,Audit_Registro*saida,size_t max_saida);
int      audit_exportar_fydb(const char*caminho);

#ifdef __cplusplus
}
#endif

// Códigos de retorno
#define AUDIT_OK               0
#define AUDIT_CHEIO           -1
#define AUDIT_INTEGRIDADE_ERR -2

#endif // FYD_AUDIT_H
