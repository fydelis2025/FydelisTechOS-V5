#ifndef FYDELIS_CORE_EXEC_EXTERNS_H
#define FYDELIS_CORE_EXEC_EXTERNS_H

#include <stdint.h>
#include <stddef.h>

/* ============================================================================
- SIMBOLOS EXTERNOS DO KERNEL, DRIVERS E MODULOS
- ============================================================================ */
extern uint32_t *fb_base;
extern uint32_t  fb_largura;
extern uint32_t  fb_altura;
extern uint32_t  fb_pitch;
extern char      diretorio_atual[];

extern uint64_t  ws_inicializar(void);
extern void      ws_atualizar_cursor(void);
extern void      cursor_restaurar_fundo(void);
extern void      cursor_desenhar_novo(void);
extern void      fb_sincronizar_vsync(void);
extern void      backbuffer_iniciar_frame(void);
extern void      backbuffer_apresentar_frame(int largura, int altura);

extern int       auth_sistema_inicializar(void);
extern uint64_t  mouse_inicializar(void);

extern uint64_t  timer_ler_ticks(void);
extern uint64_t  detectar_disco(uint64_t numero_disco);
extern uint64_t  rede_ler_status_link(void);
extern const char *rede_ler_ip(void);
extern uint64_t  bt_ler_status(void);
extern uint64_t  audio_ler_status(void);

extern uint32_t  dhcp_ler_status(void);
extern void      dhcp_cliente_resetar(void);
extern void      dhcp_cliente_iniciar(void);
extern void      dhcp_cliente_processar(void);

extern int       wifi_detectar_placa(void);
extern void      wifi_inicializar(void);
extern void      sys_wifi_scan(void);
extern int       sys_wifi_conectar(const char *ssid);
extern void      sys_wifi_desconectar(void);
extern RedeWifiItem wifi_scan_lista[MAX_REDES_WIFI];
extern void      wifi_definir_senha(const char *senha);
extern int       wifi_esta_conectado(void);
/* fydelisbot + auditoria (V5.3) */
extern int       fydai_servico_estado(char *saida, size_t tam);
extern int       fydelisbot_canal_teste(char *saida, size_t tam);
extern size_t    audit_contar(void);
extern void      audit_registrar(int tipo, int nivel, const char *caminho, const char *mensagem);

extern int       energia_reiniciar_agora(void);
extern int       energia_desligar_agora(void);
extern const char *energia_ultimo_erro(void);

extern const char *fs_ler_config_padrao(void);
extern int       fyd_cfg_ler_chave(const char *conteudo_cfg, const char *chave, char *valor_out, int max_len);
extern void      fydperm_obter_rotulo_sessao(char *out, size_t max_out, const char *prefixo);

/* Mesma estrutura dos aplicativos (user/apps/apps.h). Nao redefinir aqui:
   uma segunda definicao com campos a menos fez o kernel saltar para
   largura|altura da janela como se fosse funcao (panic V5.3). */
extern FydelisApp app_calculadora;
extern FydelisApp app_visualizador_logs;
extern FydelisApp app_explorer;
extern FydelisApp app_browser;
extern FydelisApp app_notepad;

extern int  explorer_esta_minimizado(void);
extern void explorer_alternar_minimizar(void);
extern int  browser_esta_minimizado(void);
extern void browser_alternar_minimizar(void);
extern int  notepad_esta_minimizado(void);
extern void notepad_alternar_minimizar(void);

//REDIMENSIONAR TELA
extern uint64_t fb_redimensionar(uint32_t largura, uint32_t altura);

#endif /* FYDELIS_CORE_EXEC_EXTERNS_H */
