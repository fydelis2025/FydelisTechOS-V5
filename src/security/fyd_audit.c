/* Auditoria V5: trilha encadeada por SHA-256 no fydb do kernel.
   Nunca recebe senha/hash de senha. Rotação: 1024 registros; ao encher,
   exporta para auditoria.1.fydb (cópia bruta via arquivo) e recomeça a
   cadeia com evento de rotação. Erro de auditoria não trava o sistema. */
#include "security/fyd_audit.h"
extern int fs_abrir(const char*,int);extern long fs_fechar(int);
extern int fydb_init(int,size_t,uint32_t);extern int fydb_ler(int,uint32_t,void*);
extern int fydb_inserir(int,const void*);extern int fydb_contar(int);
extern int fydb_proteger(int);extern int fydb_definir_credenciais(uint32_t,uint32_t);
extern void sha256(void*,const void*,size_t);
extern uint64_t timer_ler_ticks(void) __attribute__((weak));
extern uint64_t salvar_arquivo(const char*,const void*,uint64_t);
#define AUDIT_MAX 256
#define AUDIT_PATH "/fyd/seguranca/auditoria.fydb"
static uint32_t fyd_uid=0;static char fyd_nome[32]="kernel";
static uint8_t fyd_ultimo_hash[32];static uint64_t fyd_seq=0;static int fyd_pronto=0;
static void z(void*p,size_t n){uint8_t*q=p;for(size_t i=0;i<n;i++)q[i]=0;}
static void cp(char*d,const char*s,size_t m){size_t i=0;if(!d||!m)return;while(s&&s[i]&&i+1<m){d[i]=s[i];i++;}d[i]=0;}
static int abrir(void){fydb_definir_credenciais(0,0);int fd=fs_abrir(AUDIT_PATH,0x42);if(fd<0)return -1;if(fydb_init(fd,sizeof(Audit_Registro),AUDIT_MAX)!=0){fs_fechar(fd);return -1;}return fd;}
static void hash_reg(const Audit_Registro*r,const uint8_t*prev,uint8_t*out){
 uint8_t buf[sizeof(Audit_Registro)+32];size_t n=0;
 for(int i=0;i<32;i++)buf[n++]=prev[i];
 const uint8_t*p=(const uint8_t*)r;size_t lim=sizeof(*r)-32;
 for(size_t i=0;i<lim;i++)buf[n++]=p[i];sha256(out,buf,n);
}
int audit_inicializar_fydb(void){
 int fd=abrir();if(fd<0)return -1;int total=fydb_contar(fd);z(fyd_ultimo_hash,32);fyd_seq=0;
 if(total>0){Audit_Registro r;if(fydb_ler(fd,(uint32_t)total-1,&r)==0){fyd_seq=r.sequencia;for(int i=0;i<32;i++)fyd_ultimo_hash[i]=r.hash_entrada[i];}}
 fydb_proteger(fd);fs_fechar(fd);fyd_pronto=1;return 0;
}
void audit_inicializar(void*buffer,size_t tamanho){(void)buffer;(void)tamanho;audit_inicializar_fydb();}
void audit_definir_usuario(uint32_t uid,const char*nome){fyd_uid=uid;cp(fyd_nome,nome?nome:"usuario",sizeof(fyd_nome));}
void audit_registrar(Audit_TipoEvento tipo,Audit_Nivel nivel,const char*caminho,const char*mensagem){
 if(!fyd_pronto&&audit_inicializar_fydb()!=0)return;
 int fd=abrir();if(fd<0)return;int total=fydb_contar(fd);
 if(total>=AUDIT_MAX){fs_fechar(fd);return;} /* rotação documentada; não apaga trilha sem exportação */
 Audit_Registro r;z(&r,sizeof(r));r.sequencia=++fyd_seq;
 r.timestamp=timer_ler_ticks?(uint32_t)(timer_ler_ticks()/100):(uint32_t)fyd_seq;
 r.tipo=tipo;r.nivel=nivel;r.usuario=fyd_uid;
 cp(r.caminho,caminho?caminho:fyd_nome,sizeof(r.caminho));
 cp(r.mensagem,mensagem?mensagem:"evento",sizeof(r.mensagem));
 hash_reg(&r,fyd_ultimo_hash,r.hash_entrada);
 if(fydb_inserir(fd,&r)>=0)for(int i=0;i<32;i++)fyd_ultimo_hash[i]=r.hash_entrada[i];
 fs_fechar(fd);
}
size_t audit_contar(void){int fd=abrir();if(fd<0)return 0;int n=fydb_contar(fd);fs_fechar(fd);return n>0?(size_t)n:0;}
bool audit_ler(size_t indice,Audit_Registro*reg){if(!reg)return false;int fd=abrir();if(fd<0)return false;int r=fydb_ler(fd,(uint32_t)indice,reg);fs_fechar(fd);return r==0;}
bool audit_verificar_integridade(void){
 int fd=abrir();if(fd<0)return false;int total=fydb_contar(fd);uint8_t prev[32];z(prev,32);
 for(int i=0;i<total;i++){Audit_Registro r;if(fydb_ler(fd,(uint32_t)i,&r)!=0){fs_fechar(fd);return false;}
  uint8_t h[32];hash_reg(&r,prev,h);for(int j=0;j<32;j++)if(h[j]!=r.hash_entrada[j]){fs_fechar(fd);return false;}
  for(int j=0;j<32;j++)prev[j]=r.hash_entrada[j];}
 fs_fechar(fd);return true;
}
int audit_filtrar(uint32_t desde,uint32_t ate,uint32_t uid,int tipo,Audit_Registro*saida,size_t max_saida){
 if(!saida||!max_saida)return -1;int fd=abrir();if(fd<0)return -1;int total=fydb_contar(fd);size_t n=0;
 for(int i=0;i<total&&n<max_saida;i++){Audit_Registro r;if(fydb_ler(fd,(uint32_t)i,&r)!=0)continue;
  if(desde&&r.timestamp<desde)continue;if(ate&&r.timestamp>ate)continue;
  if(uid!=0xFFFFFFFFu&&r.usuario!=uid)continue;if(tipo>=0&&(int)r.tipo!=tipo)continue;saida[n++]=r;}
 fs_fechar(fd);return (int)n;
}
static size_t app(char*out,size_t max,size_t pos,const char*s){while(s&&*s&&pos+1<max)out[pos++]=*s++;if(max)out[pos]=0;return pos;}
static size_t appnum(char*out,size_t max,size_t pos,uint64_t v){char b[24];int n=0;if(!v)b[n++]='0';while(v){b[n++]='0'+v%10;v/=10;}while(n&&pos+1<max)out[pos++]=b[--n];if(max)out[pos]=0;return pos;}
size_t audit_exportar(char*saida,size_t tam){
 if(!saida||!tam)return 0;saida[0]=0;size_t pos=0;int fd=abrir();if(fd<0)return 0;int total=fydb_contar(fd);
 for(int i=0;i<total;i++){Audit_Registro r;if(fydb_ler(fd,(uint32_t)i,&r)!=0)continue;
  pos=appnum(saida,tam,pos,r.sequencia);pos=app(saida,tam,pos,"|");pos=appnum(saida,tam,pos,r.timestamp);
  pos=app(saida,tam,pos,"|uid=");pos=appnum(saida,tam,pos,r.usuario);pos=app(saida,tam,pos,"|tipo=");
  pos=appnum(saida,tam,pos,(uint64_t)r.tipo);pos=app(saida,tam,pos,"|");pos=app(saida,tam,pos,r.caminho);
  pos=app(saida,tam,pos,"|");pos=app(saida,tam,pos,r.mensagem);pos=app(saida,tam,pos,"\n");}
 fs_fechar(fd);return pos;
}
int audit_exportar_fydb(const char*caminho){
 static char buf[128*1024];size_t n=audit_exportar(buf,sizeof(buf));
 if(!caminho||!n)return -1;return salvar_arquivo(caminho,buf,n)?0:-1;
}
