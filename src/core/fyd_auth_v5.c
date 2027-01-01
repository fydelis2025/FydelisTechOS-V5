/* Autenticação única V5: login, painel e terminal usam o mesmo fydb.
   Sem senha padrão. Primeiro boot cria admin pela tela; senha só PBKDF2.
   Autor: Adiel Santos Fontes. */
#include <stdint.h>
#include <stddef.h>
#include "security/fyd_auth.h"
#include "security/fyd_usuarios.h"
#include "security/fyd_audit.h"
#define AUTH_PATH "/fyd/seguranca/usuarios.fydb"
#define AUTH_MAX 128
extern int fs_abrir(const char*,int);extern long fs_fechar(int);
extern int64_t fs_ler_arquivo(const char*,void*,uint64_t);
extern uint64_t salvar_arquivo(const char*,const void*,uint64_t);
extern int fydb_contar(int);extern int fydb_proteger(int);
extern int fydb_definir_credenciais(uint32_t,uint32_t);
extern void fydperm_inicializar(uint32_t,uint32_t);
extern void sha256(void*,const void*,size_t);
extern int crypto_compara_constante_tempo(const void*,const void*,size_t);
extern void crypto_limpa_memoria(void*,size_t);
static FydSessaoAtiva fyd_sessao={0,"",FYD_PERM_CONVIDADO,0};
static uint32_t fyd_uid_sessao=0xffffffffu;
static void z(void*p,size_t n){uint8_t*q=p;for(size_t i=0;i<n;i++)q[i]=0;}
static size_t len(const char*s){size_t n=0;while(s&&s[n])n++;return n;}
static void cp(char*d,const char*s,size_t m){size_t i=0;while(s&&s[i]&&i+1<m){d[i]=s[i];i++;}d[i]=0;}
static int abrir(void){fydperm_inicializar(0,0);fydb_definir_credenciais(0,0);int fd=fs_abrir(AUTH_PATH,0x42);if(fd<0)return -1;int rc=usuarios_abrir_banco(fd,AUTH_MAX);if(rc!=0){fs_fechar(fd);return -1;}return fd;}
/* Migração do formato antigo de link_stubs.c: cabeçalho 64 + 16 registros
   de 64 bytes com SHA-256 sem salt. Preserva login, marca troca e, no
   primeiro login certo, regrava PBKDF2. Backup bruto antes de migrar. */
typedef struct __attribute__((packed)){uint32_t ativo;char usuario[24];uint8_t hash[32];uint32_t nivel;}Legado;
static void migrar_legado(int fd){
 if(fydb_contar(fd)>0)return;
 static uint8_t bruto[64+16*64];int64_t n=fs_ler_arquivo(AUTH_PATH,bruto,sizeof(bruto));
 if(n<(int64_t)sizeof(bruto))return;
 uint32_t sig;for(int i=0;i<4;i++)((uint8_t*)&sig)[i]=bruto[i];
 if(sig!=0x42445946u)return;
 uint16_t tam;for(int i=0;i<2;i++)((uint8_t*)&tam)[i]=bruto[5+i];
 if(tam!=64)return;
 salvar_arquivo("/fyd/seguranca/usuarios-legado.bak",bruto,sizeof(bruto));
 for(int i=0;i<16;i++){Legado*r=(Legado*)(bruto+64+i*64);
  if(r->ativo!=1||!r->usuario[0])continue;
  uint32_t uid=r->nivel>=100?0:(uint32_t)(1000+i);
  uint32_t flags=(r->nivel>=100?USUARIO_FLAG_ADMIN:0)|USUARIO_FLAG_TROCAR_SENHA|USUARIO_FLAG_LEGADO_SHA256;
  usuario_importar_legado(fd,uid,uid,r->usuario,r->hash,flags);
 }
 crypto_limpa_memoria(bruto,sizeof(bruto));
}
int auth_sistema_inicializar(void){int fd=abrir();if(fd<0)return -1;migrar_legado(fd);fydb_proteger(fd);fs_fechar(fd);audit_inicializar_fydb();return 0;}
int auth_tem_usuarios_cadastrados(void){int fd=abrir();if(fd<0)return 0;migrar_legado(fd);int n=fydb_contar(fd);fs_fechar(fd);return n>0;}
void auth_garantir_adm_padrao(void){auth_sistema_inicializar();} /* compat: não cria senha padrão */
int auth_registrar_usuario(const char*usuario,const char*senha,FydPermNivel nivel){
 if(!usuario||!senha||len(usuario)==0||len(usuario)>=32||len(senha)<8)return -4;
 int fd=abrir();if(fd<0)return -1;migrar_legado(fd);int total=fydb_contar(fd);
 if(total>0&&(!fyd_sessao.autenticado||fyd_sessao.nivel<FYD_PERM_ADMIN)){fs_fechar(fd);audit_registrar(AUDIT_ACESSO_NEGADO,AUDIT_ALERTA,usuario,"criacao de usuario negada");return -5;}
 uint32_t uid=total==0?0:(uint32_t)(1000+total);
 uint32_t flags=nivel>=FYD_PERM_ADMIN?USUARIO_FLAG_ADMIN:0;
 int rc=usuario_criar(fd,uid,uid,usuario,senha,flags);fydb_proteger(fd);int rcf=(int)fs_fechar(fd);
 if(rc==0&&rcf!=0)rc=-1;
 if(rc==0)audit_registrar(total==0?AUDIT_ADMIN_CRIADO:AUDIT_USUARIO_CRIADO,AUDIT_AVISO,usuario,total==0?"admin criado no primeiro boot":"usuario criado");
 return rc;
}
int auth_login(const char*usuario,const char*senha){
 if(!usuario||!senha||!usuario[0]||!senha[0])return -4;
 int fd=abrir();if(fd<0)return -1;migrar_legado(fd);
 UsuarioRegistro reg;z(&reg,sizeof(reg));
 int rc=usuario_ler_por_nome(fd,usuario,&reg);
 if(rc!=0){fs_fechar(fd);audit_definir_usuario(0xffffffffu,usuario);audit_registrar(AUDIT_LOGIN_FALHA,AUDIT_ALERTA,usuario,"usuario nao reconhecido");return -2;}
 if(!reg.ativo||reg.bloqueado){fs_fechar(fd);audit_definir_usuario(reg.uid,usuario);audit_registrar(AUDIT_LOGIN_BLOQUEIO,AUDIT_ALERTA,usuario,"conta bloqueada ou inativa");return -5;}
 int ok=0;
 if(reg.flags&USUARIO_FLAG_LEGADO_SHA256){
   uint8_t h[32];sha256(h,senha,len(senha));ok=crypto_compara_constante_tempo(h,reg.hash_senha,32);crypto_limpa_memoria(h,32);
   if(ok){usuario_alterar_senha(fd,usuario,senha);usuario_ler_por_nome(fd,usuario,&reg);reg.flags&=~USUARIO_FLAG_LEGADO_SHA256;usuario_atualizar_registro(fd,&reg);}
 }else{
   UsuarioRegistro out;rc=usuario_autenticar(fd,usuario,senha,&out);ok=rc==0;if(ok)reg=out;
 }
 if(!ok){
   reg.tentativas++;if(reg.tentativas>=5)reg.bloqueado=1;usuario_atualizar_registro(fd,&reg);fs_fechar(fd);
   audit_definir_usuario(reg.uid,usuario);
   audit_registrar(reg.bloqueado?AUDIT_LOGIN_BLOQUEIO:AUDIT_LOGIN_FALHA,AUDIT_ALERTA,usuario,reg.bloqueado?"bloqueio apos 5 tentativas":"senha invalida");
   return reg.bloqueado?-5:-7;
 }
 reg.tentativas=0;usuario_atualizar_registro(fd,&reg);fs_fechar(fd);
 z(&fyd_sessao,sizeof(fyd_sessao));fyd_sessao.autenticado=1;cp(fyd_sessao.usuario,reg.nome,sizeof(fyd_sessao.usuario));
 fyd_sessao.nivel=(reg.flags&USUARIO_FLAG_ADMIN)?FYD_PERM_ADMIN:FYD_PERM_USUARIO;
 fyd_sessao.token_sessao=0xF5D50000ULL|(uint64_t)(reg.uid+1);fyd_uid_sessao=reg.uid;
 fydperm_inicializar(0,0);fydb_definir_credenciais(reg.uid,reg.gid);
 audit_definir_usuario(reg.uid,reg.nome);audit_registrar(AUDIT_LOGIN_SUCESSO,AUDIT_INFO,reg.nome,"login reconhecido no fydb");
 crypto_limpa_memoria(&reg,sizeof(reg));
 extern int fyd_2fa_ativo(void) __attribute__((weak));
 if(fyd_2fa_ativo&&fyd_2fa_ativo())return -10; /* senha ok; falta 2a etapa */
 return 0;
}
int auth_desbloquear_usuario(const char*usuario){
 if(!fyd_sessao.autenticado||fyd_sessao.nivel<FYD_PERM_ADMIN)return -5;
 int fd=abrir();if(fd<0)return -1;UsuarioRegistro r;int rc=usuario_ler_por_nome(fd,usuario,&r);
 if(rc==0){r.tentativas=0;r.bloqueado=0;rc=usuario_atualizar_registro(fd,&r);}fs_fechar(fd);
 if(rc==0)audit_registrar(AUDIT_CONFIG_ALTERADA,AUDIT_AVISO,usuario,"usuario desbloqueado por admin");return rc;
}
int auth_trocar_senha(const char*atual,const char*nova){
 if(!fyd_sessao.autenticado||!nova||len(nova)<8)return -4;
 char nome[24];cp(nome,fyd_sessao.usuario,sizeof(nome));
 /* valida atual sem derrubar sessão em caso de erro de digitação */
 int fd=abrir();if(fd<0)return -1;UsuarioRegistro out;int rc=usuario_autenticar(fd,nome,atual,&out);
 if(rc==0)rc=usuario_alterar_senha(fd,nome,nova);fs_fechar(fd);
 if(rc==0)audit_registrar(AUDIT_SENHA_ALTERADA,AUDIT_AVISO,nome,"senha alterada");
 return rc;
}
const FydSessaoAtiva*auth_sessao_atual(void){return &fyd_sessao;}
uint32_t auth_uid_atual(void){return fyd_uid_sessao;}
void auth_logout(void){audit_registrar(AUDIT_LOGOUT,AUDIT_INFO,fyd_sessao.usuario,"logout");z(&fyd_sessao,sizeof(fyd_sessao));fyd_uid_sessao=0xffffffffu;fydb_definir_credenciais(0,0);audit_definir_usuario(0,"kernel");}
int fydperm_pode_cadastrar_usuario(void){return auth_tem_usuarios_cadastrados()==0||(fyd_sessao.autenticado&&fyd_sessao.nivel>=FYD_PERM_ADMIN);}
void fydperm_obter_rotulo_sessao(char*dst,size_t max,const char*prefixo){if(!dst||!max)return;cp(dst,prefixo?prefixo:"",max);size_t p=len(dst);if(p<max)cp(dst+p,fyd_sessao.autenticado?fyd_sessao.usuario:"convidado",max-p);}
