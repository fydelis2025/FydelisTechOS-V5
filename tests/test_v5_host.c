#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <signal.h>
#include <execinfo.h>
#include <unistd.h>
static void segv(int sig){void*b[32];int n=backtrace(b,32);backtrace_symbols_fd(b,n,2);_exit(139);}
#include "security/fyd_auth.h"
#include "security/fyd_audit.h"
#include "core/fyd_servicos_v5.h"
#include "graphics/fyd_bmp.h"
#include "graphics/png_kernel.h"
/* FS em memória: prova persistência entre fechar/reabrir no mesmo processo. */
typedef struct{char path[128];uint8_t data[600000];uint64_t size;int used;}File;
static File files[16];
static File*findf(const char*p,int create){for(int i=0;i<16;i++)if(files[i].used&&!strcmp(files[i].path,p))return &files[i];if(!create)return 0;for(int i=0;i<16;i++)if(!files[i].used){files[i].used=1;strncpy(files[i].path,p,127);return &files[i];}return 0;}
uint64_t fs_existe(const char*p){return findf(p,0)!=0;}
uint64_t fs_criar_pasta(const char*p){(void)p;return 1;}
int64_t fs_ler_arquivo(const char*p,void*buf,uint64_t max){File*f=findf(p,0);if(!f)return -1;uint64_t n=f->size<max?f->size:max;memcpy(buf,f->data,n);return n;}
uint64_t salvar_arquivo(const char*p,const void*d,uint64_t n){File*f=findf(p,1);if(!f||n>sizeof(f->data))return 0;memcpy(f->data,d,n);f->size=n;return 1;}
long fs_listar_dir(const char*p,char*o,size_t n){(void)p;if(n)o[0]=0;return 0;}
uint64_t fb_base=0;uint32_t fb_largura=0,fb_altura=0,fb_pitch=0;
uint64_t obter_tamanho_disco(void){return 524288;}
uint64_t timer_ler_ticks(void){static uint64_t t=1000;return t+=100;}

/* Stubs hospedados: internet/UVC/lixeira reais provados no QEMU. */
#include "core/fyd_json.h"
#include "drivers/fyd_uvc.h"
static FydUvcEstado uvc_host;
const FydUvcEstado*fyd_uvc_estado(void){return &uvc_host;}
const char*fyd_uvc_msg(void){return "host";}
void fyd_uvc_escanear(void){}
const char*fyd_internet_estado(void){return "Internet: host";}
int fyd_internet_ok(void){return 0;}
void fyd_internet_testar(void){}
void fyd_internet_tick(void){}
void fyd_rede_diagnostico(char*s,size_t t){if(s&&t)s[0]=0;}
int fyd_userland_inicializar(void){return 0;}
void fyd_userland_definir_saida(void*f){(void)f;}
int fyd_userland_executar_elf(const unsigned char*b,unsigned long t,const char*n,int*c){(void)b;(void)t;(void)n;if(c)*c=42;return 0;}
int fyd_userland_executar_arquivo(const char*p,int*c){(void)p;if(c)*c=42;return 0;}
int fyd_lixeira_listar(void*a,int m){(void)a;(void)m;return 0;}
static int ok=0,fail=0;
#define CHECK(c,n) do{if(c){ok++;printf("OK %s\n",n),fflush(stdout);}else{fail++;printf("FALHA %s\n",n),fflush(stdout);}}while(0)
int main(void){signal(SIGSEGV,segv);
 CHECK(auth_sistema_inicializar()==0,"auth inicializa");
 CHECK(!auth_tem_usuarios_cadastrados(),"primeiro boot sem admin padrao");
 {int rc=auth_registrar_usuario("adiel","senha-forte-1",FYD_PERM_ADMIN);printf("rc cria=%d\n",rc);CHECK(rc==0,"cria admin primeiro boot");}
 CHECK(auth_login("adiel","errada")!=0,"login errado negado");
 CHECK(auth_login("adiel","senha-forte-1")==0,"login certo reconhece fydb");
 CHECK(auth_registrar_usuario("bia","senha-forte-2",FYD_PERM_USUARIO)==0,"admin cria usuario");
 CHECK(fyd_config_definir("papel","roxo")==0,"config grava");
 char v[64];CHECK(fyd_config_obter("papel",v,sizeof(v))==0&&!strcmp(v,"roxo"),"config rele");
 CHECK(fyd_perfil_pode_acessar(0,0),"admin acessa proprio perfil");
 CHECK(fyd_sessao_bloquear()==0&&fyd_sessao_bloqueada(),"bloqueia tela");
 CHECK(fyd_sessao_desbloquear("errada")!=0,"desbloqueio errado negado");
 CHECK(fyd_sessao_desbloquear("senha-forte-1")==0,"desbloqueio certo");
 CHECK(fyd_trocar_usuario("bia","senha-forte-2")==0,"troca rapida usuario");
 CHECK(!fyd_perfil_pode_acessar(0,0),"usuario comum nao acessa perfil admin");
 for(int i=0;i<5;i++)auth_login("bia","errada");
 CHECK(auth_login("bia","senha-forte-2")!=0,"bloqueio apos 5 tentativas");
 CHECK(fyd_servicos_inicializar()==0,"fydai monitor inicializa");
 char out[4096];CHECK(fydai_servico_estado(out,sizeof(out))==0&&strstr(out,"matematica Assembly OK"),"fydai estado e matematica");
 CHECK(fyd_python_leve_demo(out,sizeof(out))==0&&strstr(out,"FydelisTechOS")&&strstr(out,"42"),"python leve print/variavel/soma");
 CHECK(neuralese_executar_texto("intent ola\nsend_recv ola\nlembra cor=roxo\nrecupera cor\n",out,sizeof(out))==0&&strstr(out,"roxo"),"neuralese kernel e memoria fydb");
 CHECK(audit_contar()>0,"auditoria gravou eventos");
 CHECK(audit_verificar_integridade(),"auditoria cadeia integra");
 Audit_Registro regs[8];CHECK(audit_filtrar(0,0,0,-1,regs,8)>0,"auditoria filtro uid");
 CHECK(fyd_instalador_simular(524288,out,sizeof(out))==0&&strstr(out,"SIMULACAO"),"instalador simulacao");
 /* BMP 1x1 */
 uint8_t bmp[58]={0};bmp[0]='B';bmp[1]='M';*(uint32_t*)(bmp+10)=54;*(uint32_t*)(bmp+14)=40;*(int32_t*)(bmp+18)=1;*(int32_t*)(bmp+22)=1;*(uint16_t*)(bmp+26)=1;*(uint16_t*)(bmp+28)=24;bmp[54]=0;bmp[55]=0;bmp[56]=255;
 bmp_imagem_t img;uint32_t px=0;CHECK(fyd_bmp_analisar(bmp,sizeof(bmp),&img)==0,"bmp valido analisa");
 fyd_bmp_desenhar_buf(&img,&px,1,1,4,0,0);CHECK(px==0xFFFF0000u,"bmp desenha vermelho");
 bmp[0]='X';CHECK(fyd_bmp_analisar(bmp,sizeof(bmp),&img)!=0,"bmp corrompido fallback");
 /* PNG 1x1 RGBA gerado por zlib stored */
 uint8_t png[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,120,156,99,248,207,192,240,31,0,5,0,1,255,137,153,61,29,0,0,0,0,73,69,78,68,174,66,96,130};
 PngDecoded dec;{int rc=png_decode_rgba(png,sizeof(png),&dec);printf("png rc=%d\n",rc);CHECK(rc==0&&dec.width==1,"png valido decodifica");png_free(&dec);}
 png[20]^=1;CHECK(png_decode_rgba(png,sizeof(png),&dec)!=0,"png corrompido fallback");
 /* YCbCr SSE2 vs esperado neutro */
 uint8_t y[4]={128,128,128,128},cb[4]={128,128,128,128},cr[4]={128,128,128,128};uint32_t rgb[4]={0};
 extern void fyd_ycbcr_para_rgb32_sse2(const uint8_t*,const uint8_t*,const uint8_t*,uint32_t*,size_t);
 fyd_ycbcr_para_rgb32_sse2(y,cb,cr,rgb,4);CHECK(rgb[0]==0x00808080u&&rgb[3]==0x00808080u,"sse2 ycbcr neutro");
 /* commandas helpers */
 extern void fyd_commandas_registrar(const char*);extern int fyd_commandas_historico_texto(char*,size_t);
 extern int fyd_commandas_completar(char*,size_t);extern const char*fyd_commandas_sugerir(const char*);
 extern int fyd_commandas_ajuda_texto(const char*,char*,size_t);extern int fyd_commandas_total(void);
 fyd_commandas_registrar("versao");CHECK(fyd_commandas_historico_texto(out,sizeof(out))==0&&strstr(out,"versao"),"commandas historico");
 char linha[64]="neur";CHECK(fyd_commandas_completar(linha,sizeof(linha))&&!strcmp(linha,"neuralese"),"commandas completar");
 CHECK(fyd_commandas_sugerir("ajud")&&!strcmp(fyd_commandas_sugerir("ajud"),"ajuda"),"commandas sugestao");
 CHECK(fyd_commandas_total()==53,"commandas catalogo 53 comandos reais");
 CHECK(fyd_commandas_ajuda_texto(0,out,sizeof(out))==0&&strstr(out,"ajuda rede")&&strstr(out,"Essenciais"),"ajuda categorias sem poluir");
 CHECK(fyd_commandas_ajuda_texto("rede",out,sizeof(out))==0&&strstr(out,"internet")&&strstr(out,"status_rede"),"ajuda categoria rede");
 CHECK(fyd_commandas_ajuda_texto("internet",out,sizeof(out))==0&&strstr(out,"Uso: internet")&&strstr(out,"Exemplo:"),"ajuda comando internet");
 CHECK(fyd_commandas_ajuda_texto("ajudaa",out,sizeof(out))==1&&strstr(out,"Voce quis dizer: ajuda ajuda"),"ajuda topico errado sugere");
 {char l2[64]="stat";CHECK(fyd_commandas_completar(l2,sizeof(l2))&&!strcmp(l2,"status_rede"),"commandas Tab catalogo completo");}
 {FydJsonErro e;const char*j="{\"fundo\":\"/fyd/fundo.png\"}";char fv[64];
  CHECK(fyd_json_validar(j,strlen(j),&e)==0,"json valido padrao");
  CHECK(fyd_json_obter_texto(j,strlen(j),"fundo",fv,sizeof(fv),&e)==0&&!strcmp(fv,"/fyd/fundo.png"),"json campo fundo");
  CHECK(fyd_json_validar("{\"a\":[}]}",9,&e)!=0&&e.linha>=1,"json quebrado com posicao");}
 printf("RESULTADO %d OK %d FALHA\n",ok,fail);return fail!=0;
}
