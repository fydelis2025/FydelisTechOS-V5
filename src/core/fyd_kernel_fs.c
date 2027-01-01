/* FydelisTechOS V5 — camada de arquivo do kernel para o fydb.
   Ponte segura entre fydb.asm (fd/lseek/read/write/fsync) e o FAT32 real
   (fs_ler_arquivo/salvar_arquivo). Limite explícito por arquivo; erro nunca
   vira escrita parcial silenciosa. Autor: Adiel Santos Fontes. */
#include <stdint.h>
#include <stddef.h>
#define FYD_KFS_SLOTS 4
#define FYD_KFS_MAX_BYTES (512u*1024u)
#define FYD_KFS_PATH_MAX 128
extern int64_t fs_ler_arquivo(const char*,void*,uint64_t);
extern uint64_t salvar_arquivo(const char*,const void*,uint64_t);
extern uint64_t fs_existe(const char*);
extern uint64_t fs_criar_pasta(const char*);
extern uint64_t fs_inicializar(void) __attribute__((weak)); 

typedef struct{uint8_t usado,sujo;uint32_t tamanho;uint64_t pos;char caminho[FYD_KFS_PATH_MAX];uint8_t dados[FYD_KFS_MAX_BYTES];}FydKfsSlot;
static FydKfsSlot fyd_slots[FYD_KFS_SLOTS];
static size_t fyd_len(const char*s){size_t n=0;while(s&&s[n])n++;return n;}
static int fyd_eq(const char*a,const char*b){size_t i=0;if(!a||!b)return 0;while(a[i]&&b[i]){if(a[i]!=b[i])return 0;i++;}return a[i]==b[i];}
static void fyd_copy(char*d,const char*s,size_t max){size_t i=0;if(!d||max==0)return;while(s&&s[i]&&i+1<max){d[i]=s[i];i++;}d[i]=0;}
static const char*fyd_canonico(const char*p){
 if(fyd_eq(p,"/sys/usuarios.fydb"))return "/fyd/seguranca/usuarios.fydb";
 return p;
}
static void fyd_garantir_pastas(const char*p){
 static int fyd_pastas_ok;
 if(!p||fyd_pastas_ok)return;
 if(fs_inicializar)fs_inicializar();
 /* Pastas conhecidas da estrutura /fyd; criar é idempotente no FS atual. */
 if(!fs_existe("/fyd"))fs_criar_pasta("/fyd");
 if(!fs_existe("/fyd/seguranca"))fs_criar_pasta("/fyd/seguranca");
 if(!fs_existe("/fyd/dados"))fs_criar_pasta("/fyd/dados");
 if(!fs_existe("/fyd/dados/logs"))fs_criar_pasta("/fyd/dados/logs");
 if(!fs_existe("/fyd/config"))fs_criar_pasta("/fyd/config");
 fyd_pastas_ok=1;
}
int fs_abrir(const char*caminho,int flags){
 const char*p=fyd_canonico(caminho);size_t n=fyd_len(p);
 if(!p||n==0||n>=FYD_KFS_PATH_MAX)return -1;
 for(int i=0;i<FYD_KFS_SLOTS;i++)if(fyd_slots[i].usado&&fyd_eq(fyd_slots[i].caminho,p)){fyd_slots[i].pos=0;return i;}
 int slot=-1;for(int i=0;i<FYD_KFS_SLOTS;i++)if(!fyd_slots[i].usado){slot=i;break;}
 if(slot<0)return -1;
 FydKfsSlot*s=&fyd_slots[slot];
 for(size_t i=0;i<sizeof(*s);i++)((uint8_t*)s)[i]=0;
 fyd_copy(s->caminho,p,sizeof(s->caminho));s->usado=1;
 fyd_garantir_pastas(p);
 int64_t lidos=fs_ler_arquivo(p,s->dados,FYD_KFS_MAX_BYTES);
 if(lidos<0){
   if(!(flags&0x40)){s->usado=0;return -1;}
   s->tamanho=0;s->sujo=1;
 }else{
   /* Se o arquivo real passar do limite, não truncamos em silêncio:
      a leitura cheia é tratada como erro para preservar o original. */
   if(lidos==(int64_t)FYD_KFS_MAX_BYTES){s->usado=0;return -1;}
   s->tamanho=(uint32_t)lidos;
 }
 return slot;
}
static FydKfsSlot*fyd_slot(int fd){if(fd<0||fd>=FYD_KFS_SLOTS||!fyd_slots[fd].usado)return 0;return &fyd_slots[fd];}
long fs_lseek(int fd,long offset,int origem){FydKfsSlot*s=fyd_slot(fd);if(!s)return -1;int64_t base=origem==0?0:origem==1?(int64_t)s->pos:origem==2?(int64_t)s->tamanho:-1;if(base<0)return -1;int64_t np=base+offset;if(np<0||np>(int64_t)FYD_KFS_MAX_BYTES)return -1;s->pos=(uint64_t)np;return (long)np;}
long fs_ler(int fd,void*buf,size_t tam){FydKfsSlot*s=fyd_slot(fd);if(!s||!buf)return -1;if(s->pos>=s->tamanho)return 0;uint64_t disp=s->tamanho-s->pos;if(tam>disp)tam=(size_t)disp;uint8_t*d=buf;for(size_t i=0;i<tam;i++)d[i]=s->dados[s->pos+i];s->pos+=tam;return (long)tam;}
long fs_escrever(int fd,const void*buf,size_t tam){FydKfsSlot*s=fyd_slot(fd);if(!s||(!buf&&tam))return -1;if(s->pos+tam>FYD_KFS_MAX_BYTES)return -1;const uint8_t*p=buf;for(size_t i=0;i<tam;i++)s->dados[s->pos+i]=p[i];s->pos+=tam;if(s->pos>s->tamanho)s->tamanho=(uint32_t)s->pos;s->sujo=1;return (long)tam;}
long fs_fsync(int fd){FydKfsSlot*s=fyd_slot(fd);if(!s)return -1;if(!s->sujo)return 0;fyd_garantir_pastas(s->caminho);uint64_t r=salvar_arquivo(s->caminho,s->dados,s->tamanho);if(!r)return -1;s->sujo=0;return 0;}
long fs_fechar(int fd){FydKfsSlot*s=fyd_slot(fd);if(!s)return -1;long r=fs_fsync(fd);s->usado=0;s->pos=0;return r;}
uint32_t fyd_kernel_fs_limite(void){return FYD_KFS_MAX_BYTES;}
extern long fs_listar_dir(const char*,char*,size_t);
long fs_listar(const char*caminho,char*saida,size_t tam){if(!caminho||!saida||!tam)return -1;return fs_listar_dir(caminho,saida,tam);}
