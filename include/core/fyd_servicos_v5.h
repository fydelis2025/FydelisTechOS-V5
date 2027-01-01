#ifndef FYD_SERVICOS_V5_H
#define FYD_SERVICOS_V5_H
#include <stdint.h>
#include <stddef.h>
#define FYD_VERSAO "5.4-modulos"
int fyd_servicos_inicializar(void);
int fydai_servico_estado(char*saida,size_t tam);
/* fydelisbot: nome visivel da IA; canal Neuralese aberto a qualquer IA.
   Proposta de mudanca NUNCA aplica sozinha: proposta -> teste ->
   auditoria -> aprovacao do dono -> rollback. */
int fydelisbot_canal_teste(char*saida,size_t tam);
int fydelisbot_proposta_registrar(const char*ia,const char*proposta,char*saida,size_t tam);
int fydai_servico_teste_matematica(void);
int neuralese_executar_texto(const char*codigo,char*saida,size_t tam);
int neuralese_executar_arquivo(const char*caminho,char*saida,size_t tam);
/* Subconjunto leve estilo Python no kernel (print/variavel/soma).
   NAO e CPython: runtime completo entra na camada de sistema. */
int fyd_python_leve_executar(const char*codigo,char*saida,size_t tam);
int fyd_python_leve_demo(char*saida,size_t tam);
int fyd_grafico_desenhar_seguro(const uint8_t*dados,size_t tam,int x,int y);
int fyd_instalador_estado(char*saida,size_t tam);
int fyd_instalador_simular(uint64_t setores,char*saida,size_t tam);
int fyd_perfil_pode_acessar(uint32_t uid_dono,int escrita);
int fyd_config_definir(const char*chave,const char*valor);
int fyd_config_obter(const char*chave,char*saida,size_t tam);
void fyd_sessao_atividade(void);int fyd_sessao_bloquear(void);
int fyd_sessao_desbloquear(const char*senha);int fyd_sessao_bloqueada(void);
int fyd_bloqueio_definir_minutos(uint32_t minutos);
int fyd_trocar_usuario(const char*usuario,const char*senha);

uint64_t fyd_2fa_janela_atual(void);
uint32_t fyd_2fa_codigo(const char*segredo,uint64_t janela);
int fyd_2fa_ativo(void);
int fyd_2fa_ativar(const char*segredo,const char*recuperacao);
int fyd_2fa_desativar(void);
int fyd_2fa_conferir(const char*codigo);
#endif
