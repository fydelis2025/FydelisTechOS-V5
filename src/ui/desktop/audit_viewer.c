/* ============================================================================
 * FYDELIS GUI — Visualizador de Auditoria
 * Interface gráfica para o módulo fyd_audit
 * ============================================================================ */

extern void gui_texto_titulo(int,int,const char*,unsigned int);
extern void gui_texto_limite(int,int,const char*,unsigned int,int);
extern void gui_borda(int,int,int,int,unsigned int);
#include "ui/audit_viewer.h"
#include "core/exec.h"
#include "security/fyd_auth.h"

static AuditViewer av = {0};

/* ══════════════════════════════════════════════════════════════════════════
 *  FUNÇÕES AUXILIARES INTERNAS
 * ════════════════════════════════════════════════════════════════════════ */

static uint32_t auditviewer_cor_nivel(Audit_Nivel nivel) {
    switch (nivel) {
        case AUDIT_INFO:    return COR_AUDIT_INFO;
        case AUDIT_AVISO:   return COR_AUDIT_AVISO;
        case AUDIT_ALERTA:  return COR_AUDIT_ALERTA;
        case AUDIT_CRITICO: return COR_AUDIT_CRITICO;
        default:            return COR_AUDIT_TEXTO;
    }
}

static const char* auditviewer_texto_nivel(Audit_Nivel nivel) {
    switch (nivel) {
        case AUDIT_INFO:    return "INFO ";
        case AUDIT_AVISO:   return "AVISO";
        case AUDIT_ALERTA:  return "ALERT";
        case AUDIT_CRITICO: return "CRIT!";
        default:            return "????";
    }
}

static const char* auditviewer_texto_tipo(Audit_TipoEvento tipo) {
    switch (tipo) {
        case AUDIT_LOGIN_SUCESSO:    return "Login ok";
        case AUDIT_LOGIN_FALHA:      return "Falha login";
        case AUDIT_LOGOUT:           return "Saiu";
        case AUDIT_ARQUIVO_LEITURA:  return "Leitura";
        case AUDIT_ARQUIVO_ESCRITA:  return "Escrita";
        case AUDIT_ARQUIVO_CRIADO:   return "Criado";
        case AUDIT_ARQUIVO_EXCLUIDO: return "Excluído";
        case AUDIT_ACESSO_NEGADO:    return "Acesso negado";
        case AUDIT_CHAVE_USADA:      return "Chave usada";
        case AUDIT_CONFIG_ALTERADA: return "Config mudou";
        case AUDIT_SYS_INICIO:       return "Sistema ligou";
        case AUDIT_SYS_DESLIGADO:     return "Sistema desligou";
        case AUDIT_VERIFICACAO_INTEGRIDADE: return "Verificação";
        default:                     return "Outro";
    }
}

static int auditviewer_deve_mostrar(Audit_Nivel nivel) {
    if (av.filtro_nivel == 0) return 1;
    return (int)nivel >= av.filtro_nivel - 1;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  CARREGAR DADOS DO LOG
 * ════════════════════════════════════════════════════════════════════════ */

void auditviewer_atualizar(void) {
    av.qtd_cache = 0;
    Audit_Registro todos[128];
    int n=audit_filtrar(av.filtro_desde,av.filtro_ate,av.filtro_uid,av.filtro_tipo,todos,128);
    if(n<0)return;
    for(int i=av.scroll_pos;i<n&&(int)av.qtd_cache<AUDITWIN_MAX_LINHAS;i++)
        if(auditviewer_deve_mostrar(todos[i].nivel))av.cache[av.qtd_cache++]=todos[i];
}
void auditviewer_definir_filtro(uint32_t desde,uint32_t ate,uint32_t uid,int tipo){
 av.filtro_desde=desde;av.filtro_ate=ate;av.filtro_uid=uid;av.filtro_tipo=tipo;av.scroll_pos=0;auditviewer_atualizar();
}
int auditviewer_exportar(const char*caminho){
 const FydSessaoAtiva*s=auth_sessao_atual();
 if(!s||!s->autenticado||s->nivel<FYD_PERM_ADMIN)return -5;
 return audit_exportar_fydb(caminho);
}

/* ══════════════════════════════════════════════════════════════════════════
 *  ABRIR E FECHAR
 * ════════════════════════════════════════════════════════════════════════ */

void auditviewer_abrir(void) {
    const FydSessaoAtiva*s=auth_sessao_atual();
    if(!s||!s->autenticado||s->nivel<FYD_PERM_ADMIN){av.aberto=0;return;}
    if (av.aberto) return;

    av.aberto = 1;
    av.scroll_pos = 0;
    av.selecionado = -1;
    av.filtro_nivel = 0; av.filtro_uid=0xFFFFFFFFu; av.filtro_tipo=-1; av.filtro_desde=0; av.filtro_ate=0;

    auditviewer_atualizar();


}

void auditviewer_fechar(void) {
    av.aberto = 0;
    av.scroll_pos = 0;
    av.qtd_cache = 0;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  NAVEGAÇÃO
 * ════════════════════════════════════════════════════════════════════════ */

void auditviewer_scroll_cima(void) {
    if (av.scroll_pos > 0) {
        av.scroll_pos--;
        auditviewer_atualizar();
    }
}

void auditviewer_scroll_baixo(void) {
    av.scroll_pos++;
    auditviewer_atualizar();
}

void auditviewer_filtro_ciclo(void) {
    av.filtro_nivel = (av.filtro_nivel + 1) % 5;
    av.scroll_pos = 0;
    auditviewer_atualizar();
}

void auditviewer_tratar_tecla(uint8_t tecla) {
    if (!av.aberto) return;

    // Usar códigos de tecla do seu teclado PS/2
    #define TECLA_SETA_CIMA    0x48
    #define TECLA_SETA_BAIXO   0x50
    #define TECLA_ESC          0x01
    #define TECLA_F            0x21
    #define TECLA_R            0x13

    switch (tecla) {
        case TECLA_SETA_CIMA:  auditviewer_scroll_cima(); break;
        case TECLA_SETA_BAIXO: auditviewer_scroll_baixo(); break;
        case TECLA_ESC:        auditviewer_fechar(); break;
        case TECLA_F:          auditviewer_filtro_ciclo(); break;
        case TECLA_R:          auditviewer_atualizar(); break;
    }
}

/* ══════════════════════════════════════════════════════════════════════════
 *  DESENHO DA INTERFACE
 * ════════════════════════════════════════════════════════════════════════ */

void auditviewer_desenhar(void) {
    if (!av.aberto) return;
    const int x=100,y=60,w=AUDITWIN_LARGURA,h=AUDITWIN_ALTURA;
    gui_retangulo(x,y,w,h,0xFF1E0E3DU);gui_borda(x,y,w,h,0xFF9D4EDDU);
    gui_retangulo(x+2,y+2,w-4,28,0xFF281352U);
    gui_texto_titulo(x+12,y+7,"Auditoria do Sistema (admin)",0xFFFFFFFFU);
    gui_retangulo(x+w-26,y+5,20,20,0xFFFF4D6DU);
    gui_texto_titulo(x+w-21,y+6,"X",0xFFFFFFFFU);
    gui_texto(x+12,y+42,"Nivel",0xFFC77DFFU);
    gui_texto(x+80,y+42,"Tipo",0xFFC77DFFU);
    gui_texto(x+220,y+42,"Mensagem",0xFFC77DFFU);
    for(size_t i=0;i<av.qtd_cache;i++){const Audit_Registro*r=&av.cache[i];int ly=y+66+(int)i*AUDITWIN_LINHA_ALTURA;
        gui_texto(x+12,ly,auditviewer_texto_nivel(r->nivel),auditviewer_cor_nivel(r->nivel));
        gui_texto_limite(x+80,ly,auditviewer_texto_tipo(r->tipo),0xFFC8C8C8U,132);
        gui_texto_limite(x+220,ly,r->mensagem,0xFFC8C8C8U,w-232);}
    gui_retangulo(x,y+h-32,w,32,0xFF303030U);
    gui_texto_limite(x+12,y+h-24,audit_verificar_integridade()?"Integridade OK | F filtro | R atualizar | ESC fechar":"LOG ALTERADO!",audit_verificar_integridade()?0xFF88CC88U:0xFFEE4444U,w-24);
}
