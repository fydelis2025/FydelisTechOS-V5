/* Serviços V5: fydai, monitor, Neuralese nativa, gráficos seguros,
   instalador (estado/simulação) e apoio ao commandas.
   Autor: Adiel Santos Fontes. Erro de serviço não trava boot/login. */
#include <stdint.h>
#include <stddef.h>
#include "core/fyd_servicos_v5.h"
#include "core/fydai.h"
#include "core/fydai_monitor.h"
#include "security/fyd_audit.h"
#include "security/fyd_auth.h"
#include "graphics/fyd_bmp.h"
#include "graphics/png_kernel.h"
#include "graphics/jpg_kernel.h"
#include "core/fyd_json.h"
extern int fs_abrir(const char*,int);extern long fs_fechar(int);

extern int64_t fs_ler_arquivo(const char*,void*,uint64_t);
extern uint64_t obter_tamanho_disco(void);
extern uint64_t timer_ler_ticks(void) __attribute__((weak));
extern void sha256(void*,const void*,size_t);
extern uint32_t fydai_produto_vetorial(const float*,const float*,size_t);
extern void fyd_ycbcr_para_rgb32_sse2(const uint8_t*,const uint8_t*,const uint8_t*,uint32_t*,size_t);
extern uint64_t fb_base;extern uint32_t fb_largura,fb_altura,fb_pitch;
static void z(void*p,size_t n){uint8_t*q=p;for(size_t i=0;i<n;i++)q[i]=0;}
static size_t ln(const char*s){size_t n=0;while(s&&s[n])n++;return n;}
static void cp(char*d,const char*s,size_t m){size_t i=0;while(s&&s[i]&&i+1<m){d[i]=s[i];i++;}if(m)d[i]=0;}
static int eq(const char*a,const char*b){size_t i=0;if(!a||!b)return 0;while(a[i]&&b[i]){if(a[i]!=b[i])return 0;i++;}return a[i]==b[i];}
static int starts(const char*s,const char*p){size_t i=0;while(p[i]){if(s[i]!=p[i])return 0;i++;}return 1;}
static size_t app(char*o,size_t m,size_t p,const char*s){while(s&&*s&&p+1<m)o[p++]=*s++;if(m)o[p]=0;return p;}
static size_t appn(char*o,size_t m,size_t p,uint64_t v){char b[24];int n=0;if(!v)b[n++]='0';while(v){b[n++]='0'+v%10;v/=10;}while(n&&p+1<m)o[p++]=b[--n];if(m)o[p]=0;return p;}
static float bitsf(uint32_t u){union{uint32_t u;float f;}x;x.u=u;return x.f;}
/* ---------- monitor fydai (núcleo freestanding) ---------- */
static FydAI_Monitor fyd_monitor;
int fydai_monitor_iniciar(FydAI_Monitor*mon,const char*arq){(void)arq;if(!mon)return -1;z(mon,sizeof(*mon));mon->inicializado=1;mon->fd_relatorio=-1;return 0;}
int fydai_monitor_registrar_falha(FydAI_Monitor*mon,uint32_t cod,const char*msg,const char*arq,const char*fun,uint32_t linha,FydAI_Severidade sev){
 if(!mon||!mon->inicializado)return -1;mon->falhas_ocorridas++;
 for(int i=0;i<(int)FYDAI_MAX_FALHAS_REGISTROS;i++){FydAI_Falha*f=&mon->registro[i];
  if(f->ativo&&f->codigo_erro==cod&&eq(f->mensagem,msg?msg:"")){f->contagem_ocorrencias++;return 0;}}
 int idx=mon->contador_id%FYDAI_MAX_FALHAS_REGISTROS;FydAI_Falha*f=&mon->registro[idx];z(f,sizeof(*f));
 f->id_falha=++mon->contador_id;f->timestamp=timer_ler_ticks?timer_ler_ticks()/100:mon->contador_id;
 f->codigo_erro=cod;cp(f->mensagem,msg,sizeof(f->mensagem));cp(f->local,arq,sizeof(f->local));
 (void)fun;f->linha_codigo=linha;f->contagem_ocorrencias=1;f->severidade=sev;cp(f->modelo_usado,"fydelisbot-v5",sizeof(f->modelo_usado));f->ativo=1;
 sha256(f->hash_estado,f->mensagem,ln(f->mensagem));
 audit_registrar(AUDIT_FYDAI,sev>=FYDAI_SEV_ALTA?AUDIT_ALERTA:AUDIT_AVISO,"fydelisbot",msg?msg:"falha fydelisbot");return 0;
}
int fydai_monitor_verificar_rede(FydAI_Monitor*mon,FydAI_Rede*rede){
 if(!mon||!rede)return -1;mon->total_inferencias++;
 if(!fydai_validar_modelo(rede)==0)return fydai_monitor_registrar_falha(mon,(uint32_t)FYDAI_FALHA_MODELO_CORRUPTO,"modelo fydai invalido","fyd_servicos_v5.c","verificar",0,FYDAI_SEV_ALTA);
 return 0;
}
void fydai_monitor_relatorio_resumo(FydAI_Monitor*mon,char*buf,size_t tam){
 if(!buf||!tam)return;buf[0]=0;if(!mon){cp(buf,"fydelisbot monitor desligado",tam);return;}
 size_t p=app(buf,tam,0,"monitor ativo | inferencias=");p=appn(buf,tam,p,mon->total_inferencias);
 p=app(buf,tam,p," falhas=");p=appn(buf,tam,p,mon->falhas_ocorridas);p=app(buf,tam,p," resolvidas=");appn(buf,tam,p,mon->falhas_resolvidas);
}
int fydai_monitor_gerar_relatorio_cve(FydAI_Monitor*mon,uint32_t idx,char*saida,size_t tam){
 if(!mon||idx>=FYDAI_MAX_FALHAS_REGISTROS||!saida||!tam)return -1;FydAI_Falha*f=&mon->registro[idx];saida[0]=0;
 size_t p=app(saida,tam,0,"falha ");p=appn(saida,tam,p,f->id_falha);p=app(saida,tam,p,": ");app(saida,tam,p,f->mensagem);return 0;
}
int fydai_monitor_resolver_falha(FydAI_Monitor*mon,uint32_t id,const char*sol){
 if(!mon)return -1;for(int i=0;i<(int)FYDAI_MAX_FALHAS_REGISTROS;i++)if(mon->registro[i].id_falha==id&&mon->registro[i].ativo){
  mon->registro[i].ativo=0;cp(mon->registro[i].observacao,sol,sizeof(mon->registro[i].observacao));mon->falhas_resolvidas++;return 0;}return -2;
}
int fydai_monitor_salvar(FydAI_Monitor*mon){(void)mon;return 0;} /* eventos persistem na auditoria fydb */
int fydai_monitor_carregar(FydAI_Monitor*mon){return fydai_monitor_iniciar(mon,0);}
void fydai_monitor_limpar(FydAI_Monitor*mon){if(mon)fydai_monitor_iniciar(mon,0);}
/* ---------- fydai serviço ---------- */
static FydAI_Rede fyd_rede;static int fyd_ia_pronta=0;
int fydai_servico_teste_matematica(void){
 float a[4]={1,2,3,4},b[4]={5,6,7,8};float r=bitsf(fydai_produto_vetorial(a,b,4));
 return (r>69.999f&&r<70.001f)?0:-1;
}
int fyd_servicos_inicializar(void){
 audit_inicializar_fydb();
 if(fydai_iniciar(&fyd_rede,"fydelisbot-v5")==0&&fydai_adicionar_camada(&fyd_rede,"principal",8,8,FYDAI_ATIV_TANH)==0){
  static FydAI_Anomalia anom;fydai_anomalia_iniciar(&anom,32);fyd_ia_pronta=1;
 }
 fydai_monitor_iniciar(&fyd_monitor,0);
 if(fyd_ia_pronta)fydai_monitor_verificar_rede(&fyd_monitor,&fyd_rede);
 audit_registrar(AUDIT_SYS_INICIO,AUDIT_INFO,"fydelisbot",fyd_ia_pronta?"fydelisbot e monitor ativos":"fydelisbot indisponivel, sistema continua");
 return fyd_ia_pronta?0:-1;
}
int fydai_servico_estado(char*saida,size_t tam){
 if(!saida||!tam)return -1;saida[0]=0;size_t p=app(saida,tam,0,fyd_ia_pronta?"fydelisbot ativo":"fydelisbot indisponivel");
 p=app(saida,tam,p," | matematica Assembly ");p=app(saida,tam,p,fydai_servico_teste_matematica()==0?"OK":"FALHA");
 p=app(saida,tam,p," | ");char mon[160];fydai_monitor_relatorio_resumo(&fyd_monitor,mon,sizeof(mon));app(saida,tam,p,mon);return 0;
}
/* ---------- Neuralese nativa (subconjunto do kernel) ---------- */
typedef struct __attribute__((packed)){char chave[64];char valor[192];}FydMemoria;
static uint32_t fbits(float f){union{float f;uint32_t u;}x;x.f=f;return x.u;}
static void embed_texto(const char*s,float v[8]){for(int i=0;i<8;i++)v[i]=0;for(size_t i=0;s&&s[i];i++){v[i%8]+=(float)((uint8_t)s[i]%17)/17.0f;}float n=bitsf(fydai_produto_vetorial(v,v,8));if(n>0){float inv=bitsf(0x5f3759dfu-(fbits(n)>>1));inv=inv*(1.5f-0.5f*n*inv*inv);inv=inv*(1.5f-0.5f*n*inv*inv);for(int i=0;i<8;i++)v[i]*=inv;}}
static int memoria_gravar(const char*chave,const char*valor){
 int fd=fs_abrir("/fyd/dados/neuralese-memoria.fydb",0x42);if(fd<0)return -1;
 if(fydb_init(fd,sizeof(FydMemoria),128)!=0){fs_fechar(fd);return -1;}
 char k[64];z(k,64);cp(k,chave,64);int idx=fydb_buscar(fd,k,0,64);FydMemoria r;z(&r,sizeof(r));cp(r.chave,chave,64);cp(r.valor,valor,192);
 int rc=idx>=0?fydb_escrever(fd,(uint32_t)idx,&r):fydb_inserir(fd,&r);fs_fechar(fd);return rc<0?-1:0;
}
static int memoria_ler(const char*chave,char*saida,size_t tam){
 int fd=fs_abrir("/fyd/dados/neuralese-memoria.fydb",0x42);if(fd<0)return -1;
 if(fydb_init(fd,sizeof(FydMemoria),128)!=0){fs_fechar(fd);return -1;}
 char k[64];z(k,64);cp(k,chave,64);int idx=fydb_buscar(fd,k,0,64);FydMemoria r;int rc=idx>=0?fydb_ler(fd,(uint32_t)idx,&r):-1;fs_fechar(fd);
 if(rc==0)cp(saida,r.valor,tam);return rc;
}
int neuralese_executar_texto(const char*codigo,char*saida,size_t tam){
 if(!codigo||!saida||tam<32)return -1;saida[0]=0;
 /* JSON e o padrao de leitura: envelope validado, conteudo e dado.
    {"intent":"..."} executa a intencao; {"proposta":"...","ia":"..."}
    registra proposta p/ aprovacao do dono, nunca aplica sozinho. */
 {const char*c=codigo;while(*c==' '||*c=='\n'||*c=='\t'||*c=='\r')c++;
  if(*c=='{'){FydJsonErro erro;
   if(fyd_json_validar(codigo,ln(codigo),&erro)!=0){
    size_t q=app(saida,tam,0,"JSON invalido linha ");
    q=appn(saida,tam,q,(uint64_t)erro.linha);
    q=app(saida,tam,q," coluna ");q=appn(saida,tam,q,(uint64_t)erro.coluna);
    q=app(saida,tam,q,": ");app(saida,tam,q,erro.msg);return -2;}
   char campo[256];
   if(fyd_json_obter_texto(codigo,ln(codigo),"proposta",campo,sizeof(campo),0)==0){
    char ia[64];ia[0]=0;
    fyd_json_obter_texto(codigo,ln(codigo),"ia",ia,sizeof(ia),0);
    extern int fydelisbot_proposta_registrar(const char*,const char*,char*,size_t);
    return fydelisbot_proposta_registrar(ia[0]?ia:"ia-json",campo,saida,tam);
   }
   if(fyd_json_obter_texto(codigo,ln(codigo),"intent",campo,sizeof(campo),0)==0){
    size_t q=app(saida,tam,0,"intent JSON: ");app(saida,tam,q,campo);
    audit_registrar(AUDIT_NEURALESE,AUDIT_INFO,"neuralese","envelope JSON validado");
    return 0;
   }
   cp(saida,"JSON valido, sem campo intent/proposta conhecido",tam);
   return 0;
  }}
 size_t p=0;const char*linha=codigo;
 while(*linha){const char*fim=linha;while(*fim&&*fim!='\n')fim++;char buf[256];size_t n=(size_t)(fim-linha);if(n>=sizeof(buf))n=sizeof(buf)-1;
  for(size_t i=0;i<n;i++)buf[i]=linha[i];buf[n]=0;
  if(starts(buf,"intent "))p=app(saida,tam,p,buf+7),p=app(saida,tam,p,"\n");
  else if(starts(buf,"embed ")){float v[8];embed_texto(buf+6,v);p=app(saida,tam,p,"vetor Neuralese 8d pronto\n");}
  else if(starts(buf,"send_recv ")){float a[8],b[8];embed_texto(buf+10,a);embed_texto(buf+10,b);float al=bitsf(fydai_produto_vetorial(a,b,8));
   p=app(saida,tam,p,"IA_A -> IA_B alinhamento ");p=appn(saida,tam,p,(uint64_t)(al*10000));p=app(saida,tam,p,"/10000\n");}
  else if(starts(buf,"lembra ")){char*eqp=0;for(size_t i=7;buf[i];i++)if(buf[i]=='='){eqp=buf+i;break;}
   if(eqp){*eqp=0;p=app(saida,tam,p,memoria_gravar(buf+7,eqp+1)==0?"memoria gravada no fydb\n":"erro ao gravar memoria\n");}}
  else if(starts(buf,"recupera ")){char val[192];if(memoria_ler(buf+9,val,sizeof(val))==0){p=app(saida,tam,p,val);p=app(saida,tam,p,"\n");}else p=app(saida,tam,p,"memoria nao encontrada\n");}
  else if(buf[0])p=app(saida,tam,p,"comando Neuralese do kernel nao reconhecido; use interpretador completo em src/user/neuralese\n");
  linha=*fim?fim+1:fim;
 }
 audit_registrar(AUDIT_NEURALESE,AUDIT_INFO,"neuralese","programa .nrl executado no kernel");return 0;
}

/* ---------- Python leve (subconjunto) ----------
   Real, mas pequeno: print("texto"), nome = "texto", numero = 2 + 3,
   print(nome). Sem imports, sem arquivos, sem travar. CPython completo
   e Qt entram como runtimes da camada de sistema (ver PYTHON-QT.md). */
typedef struct{char nome[24];char texto[96];long numero;int eh_numero;}FydPyVar;
static long py_num(const char*s,int*ok){long v=0;int neg=0;*ok=0;while(*s==' ')s++;
 if(*s=='-'){neg=1;s++;}if(*s<'0'||*s>'9')return 0;
 while(*s>='0'&&*s<='9'){v=v*10+(*s-'0');s++;}while(*s==' ')s++;
 if(*s)return 0;*ok=1;return neg?-v:v;}
int fyd_python_leve_executar(const char*codigo,char*saida,size_t tam){
 if(!codigo||!saida||tam<32)return -1;saida[0]=0;size_t p=0;
 FydPyVar vars[16];z(vars,sizeof(vars));int nvars=0;const char*linha=codigo;int linhas=0;
 while(*linha&&linhas<64){const char*fim=linha;while(*fim&&*fim!='\n')fim++;
  char buf[192];size_t n=(size_t)(fim-linha);if(n>=sizeof(buf))n=sizeof(buf)-1;
  for(size_t i=0;i<n;i++)buf[i]=linha[i];buf[n]=0;linhas++;
  char*b=buf;while(*b==' '||*b=='\t')b++;
  if(b[0]&&b[0]!='#'){
   if(starts(b,"print(")){
    char*arg=b+6;size_t m=ln(arg);if(m&&arg[m-1]==')')arg[m-1]=0;
    while(*arg==' ')arg++;
    if(arg[0]=='"'||arg[0]=='\''){char q=arg[0];arg++;char*e=arg;while(*e&&*e!=q)e++;*e=0;
     p=app(saida,tam,p,arg);p=app(saida,tam,p,"\n");}
    else{int achou=0;for(int i=0;i<nvars;i++)if(eq(vars[i].nome,arg)){achou=1;
      if(vars[i].eh_numero){char nb[24];size_t q=0;long v=vars[i].numero;
       if(v<0){nb[q++]='-';v=-v;}q+=appn(nb,sizeof(nb),q,(uint64_t)v);nb[q]=0;
       p=app(saida,tam,p,nb);}
      else p=app(saida,tam,p,vars[i].texto);
      p=app(saida,tam,p,"\n");break;}
     if(!achou)p=app(saida,tam,p,"NameError: nome nao definido\n");}
   }else{
    char*igual=0;for(size_t i=0;b[i];i++)if(b[i]=='='){igual=b+i;break;}
    if(!igual){p=app(saida,tam,p,"SyntaxError: linha nao reconhecida no Python leve\n");}
    else{*igual=0;char*nome=b;size_t m=ln(nome);while(m&&nome[m-1]==' ')nome[--m]=0;
     char*valor=igual+1;while(*valor==' ')valor++;
     int idx=-1;for(int i=0;i<nvars;i++)if(eq(vars[i].nome,nome))idx=i;
     if(idx<0&&nvars<16)idx=nvars++;
     if(idx>=0){z(&vars[idx],sizeof(vars[idx]));cp(vars[idx].nome,nome,24);
      if(valor[0]=='"'||valor[0]=='\''){char q=valor[0];valor++;char*e=valor;
       while(*e&&*e!=q)e++;*e=0;cp(vars[idx].texto,valor,96);}
      else{char*mais=0;for(size_t i=0;valor[i];i++)if(valor[i]=='+'&&i>0){mais=valor+i;break;}
       if(mais){*mais=0;int ok1,ok2;long a=py_num(valor,&ok1),c=py_num(mais+1,&ok2);
        if(ok1&&ok2){vars[idx].numero=a+c;vars[idx].eh_numero=1;}
        else p=app(saida,tam,p,"TypeError: soma so de numeros no Python leve\n");}
       else{int ok;long v=py_num(valor,&ok);
        if(ok){vars[idx].numero=v;vars[idx].eh_numero=1;}
        else cp(vars[idx].texto,valor,96);}}}}
   }
  }
  linha=*fim?fim+1:fim;
 }
 return 0;
}
int fyd_python_leve_demo(char*saida,size_t tam){
 return fyd_python_leve_executar(
  "nome = \"FydelisTechOS\"\n"
  "print(nome)\n"
  "soma = 20 + 22\n"
  "print(soma)\n",saida,tam);
}
int neuralese_executar_arquivo(const char*caminho,char*saida,size_t tam){
 static char codigo[16384];int64_t n=fs_ler_arquivo(caminho,codigo,sizeof(codigo)-1);
 if(n<0){cp(saida,"arquivo .nrl nao encontrado",tam);return -1;}codigo[n]=0;return neuralese_executar_texto(codigo,saida,tam);
}
/* ---------- gráficos seguros ---------- */
int jpg_has_soi_marker(const uint8_t*d,size_t n){return d&&n>=4&&d[0]==0xFF&&d[1]==0xD8&&d[2]==0xFF;}
int fyd_grafico_desenhar_seguro(const uint8_t*dados,size_t tam,int x,int y){
 if(!dados||!tam||!fb_base||!fb_largura||!fb_altura||tam>8u*1024u*1024u)return -1;
 bmp_imagem_t bmp;if(fyd_bmp_analisar(dados,tam,&bmp)==0){fyd_bmp_desenhar(&bmp,x,y);return 0;}
 if(png_is_valid_signature(dados,tam)){PngDecoded img;z(&img,sizeof(img));
  if(png_decode_rgba(dados,tam,&img)==0&&img.rgba){png_blit_alpha(&img,(uint32_t*)(uintptr_t)fb_base,(int)fb_largura,(int)fb_altura,x,y);png_free(&img);return 0;}
  return -2;}
 if(jpg_has_soi_marker(dados,tam))return -3; /* JPEG validado; decodificador completo fica no caminho hospedado/fallback */
 return -4;
}
/* ---------- instalador estado/simulação ---------- */
int fyd_instalador_simular(uint64_t setores,char*saida,size_t tam){
 if(!saida||!tam)return -1;saida[0]=0;
 if(setores<131072){cp(saida,"disco pequeno demais: minimo 64 MiB para simulacao segura",tam);return -1;}
 size_t p=app(saida,tam,0,"SIMULACAO: nada foi apagado. Plano: ESP 4 MiB + dados FAT32 ");
 p=appn(saida,tam,p,(setores-16384)/2048);p=app(saida,tam,p," MiB, admin no primeiro boot, fydb+Neuralese+fydai+auditoria. Confirmacao real exige digitar APAGAR.");return 0;
}
int fyd_instalador_estado(char*saida,size_t tam){
 uint64_t setores=obter_tamanho_disco();char sim[256];int rc=fyd_instalador_simular(setores,sim,sizeof(sim));
 if(!saida||!tam)return -1;saida[0]=0;size_t p=app(saida,tam,0,"instalador guiado pronto; disco detectado setores=");p=appn(saida,tam,p,setores);p=app(saida,tam,p," | ");app(saida,tam,p,sim);return rc;
}
/* ---------- commandas: histórico, completar, permissão ---------- */
static char fyd_hist[32][128];static uint32_t fyd_hist_n=0;
static char fyd_ultimo[128]="boot";
void fyd_commandas_registrar(const char*linha){if(!linha||!linha[0])return;cp(fyd_hist[fyd_hist_n%32],linha,128);cp(fyd_ultimo,linha,sizeof(fyd_ultimo));fyd_hist_n++;}
const char*fyd_ultimo_comando(void){return fyd_ultimo;}
int fyd_commandas_historico_texto(char*saida,size_t tam){if(!saida||!tam)return -1;saida[0]=0;size_t p=0;uint32_t ini=fyd_hist_n>32?fyd_hist_n-32:0;
 for(uint32_t i=ini;i<fyd_hist_n;i++){p=appn(saida,tam,p,i+1);p=app(saida,tam,p," ");p=app(saida,tam,p,fyd_hist[i%32]);p=app(saida,tam,p,"\n");}return 0;}
/* ---------- commandas profissional: catalogo unico ----------
   A mesma tabela alimenta ajuda, Tab e sugestao de erro. Assim nao
   nasce comando fantasma: so entra aqui quem esta registrado em
   commands.asm, e o teste hospedado confere os dois lados. */
typedef struct{const char*fyd_nome,*fyd_categoria,*fyd_uso,*fyd_exemplo,*fyd_descricao,*fyd_nota;}FydComandoInfo;
static const FydComandoInfo fyd_catalogo[]={
 {"ajuda","ajuda","ajuda [categoria|comando]","ajuda rede","Mostra categorias ou explica um comando.","help"},
 {"help","ajuda","help [categoria|comando]","help internet","Alias antigo de ajuda.","ajuda"},
 {"historico","ajuda","historico","historico","Lista os ultimos comandos digitados.",""},
 {"dizer","ajuda","dizer <texto>","dizer Ola, Adiel","Mostra um texto na tela.",""},
 {"limpar","ajuda","limpar","limpar","Limpa a tela do terminal.","cls"},
 {"cls","ajuda","cls","cls","Alias antigo de limpar.","limpar"},
 {"versao","sistema","versao","versao","Mostra a versao do FydelisTechOS.",""},
 {"quem_sou","sistema","quem_sou","quem_sou","Mostra o usuario da sessao atual.",""},
 {"login","sistema","login <usuario> <senha>","login adiel <senha>","Autentica no fydb e abre o desktop.","Nunca compartilhe a senha."},
 {"desktop","sistema","desktop","desktop","Abre a area de trabalho grafica.",""},
 {"sair","sistema","sair","sair","Encerra a sessao e deixa o sistema em espera.",""},
 {"reiniciar","sistema","reiniciar confirmar","reiniciar confirmar","Reinicia o computador.","Admin + confirmar."},
 {"desligar","sistema","desligar confirmar","desligar confirmar","Desliga o computador.","Admin + confirmar."},
 {"instalar","sistema","instalar [APAGAR]","instalar","Detecta discos; APAGAR instala no alvo com backup.","Nunca no disco de boot."},
 {"executar","sistema","executar [arquivo.elf]","executar","Roda ELF em ring 3; sem arquivo roda hello.elf.",""},
 {"usb","sistema","usb","usb","Mostra controladores USB e portas.","Somente leitura."},
 {"listar","arquivos","listar [caminho]","listar /fyd/usuario","Lista arquivos e pastas do FAT32.","dir"},
 {"dir","arquivos","dir [caminho]","dir /fyd","Alias antigo de listar.","listar"},
 {"estrutura","arquivos","estrutura","estrutura","Confere a arvore de pastas /fyd criada no boot.",""},
 {"criar_pasta","arquivos","criar_pasta <caminho>","criar_pasta /fyd/usuario/projetos/teste","Cria uma pasta no FAT32.",""},
 {"remover","arquivos","remover <alvo> confirmar","remover /fyd/tmp/teste.txt confirmar","Remove arquivo ou pasta.","Admin + confirmar."},
 {"copiar","arquivos","copiar <origem> <destino>","copiar /fyd/usuario/documentos/a.txt /fyd/tmp/a.txt","Copia um arquivo no FAT32.",""},
 {"lixeira","arquivos","lixeira","lixeira","Lista os itens guardados na lixeira.",""},
 {"mkpart","arquivos","mkpart <letra:> <tamanho> confirmar","mkpart D: 50M confirmar","Cria uma particao/unidade.","Admin + confirmar."},
 {"rmpart","arquivos","rmpart <letra:> confirmar","rmpart D: confirmar","Remove uma particao/unidade.","Admin + confirmar."},
 {"format","arquivos","format <letra:> <sistema> confirmar","format D: FAT32 confirmar","Formata uma unidade.","Admin + confirmar; apaga dados."},
 {"fstype","arquivos","fstype <letra:>","fstype C:","Mostra o sistema de arquivos da unidade.",""},
 {"bootmode","arquivos","bootmode","bootmode","Mostra se o boot e MBR ou GPT.",""},
 {"blkid","arquivos","blkid","blkid","Lista unidades e particoes detectadas.",""},
 {"df","arquivos","df","df","Mostra espaco total e livre das unidades.",""},
 {"fsinfo","arquivos","fsinfo","fsinfo","Mostra informacoes detalhadas do disco.",""},
 {"internet","rede","internet","internet","Testa link, DHCP, gateway, DNS e HTTP por etapa.",""},
 {"ipconfig","rede","ipconfig [/renew]","ipconfig","Mostra IP, MAC e placa; /renew pede IP novo.",""},
 {"ping","rede","ping <ip>","ping 10.0.2.2","Testa resposta ICMP de um endereco IPv4.",""},
 {"traceroute","rede","traceroute <ip>","traceroute 10.0.2.2","Rastreia a rota ate um endereco IPv4.",""},
 {"dhcp","rede","dhcp","dhcp","Solicita IP automatico via DHCP.",""},
 {"status_rede","rede","status_rede","status_rede","Mostra interface, IP, gateway, DNS e trafego.",""},
 {"arp","rede","arp","arp","Mostra a tabela ARP conhecida.",""},
 {"netstat","rede","netstat","netstat","Mostra sockets e portas conhecidos.",""},
 {"wifi","rede","wifi","wifi","Mostra o estado da interface sem fio/Ethernet.",""},
 {"limpar_rede","rede","limpar_rede","limpar_rede","Zera os contadores de rede RX/TX.",""},
 {"dhcp_servidor","rede","dhcp_servidor <iniciar|parar|status>","dhcp_servidor status","Controla o servidor DHCP do sistema.",""},
 {"bt","rede","bt <scan|conectar|desconectar>","bt scan","Informa o estado do Bluetooth.","Sem adaptador, avisa sem fingir."},
 {"fydb","seguranca","fydb","fydb","Mostra o estado do banco do sistema.",""},
 {"auditoria","seguranca","auditoria","auditoria","Mostra quantos eventos de auditoria existem.","Somente admin."},
 {"cve","seguranca","cve <status|zerar>","cve status","Mostra ou zera alertas do CVE Guard.",""},
 {"fydlog","seguranca","fydlog","fydlog","Mostra os logs internos do sistema.",""},
 {"pentest","seguranca","pentest","pentest","Abre a suite de seguranca autorizada.","Uso somente com consentimento."},
 {"neuralese","aplicativos","neuralese <arquivo.nrl>","neuralese /fyd/usuario/projetos/hello.nrl","Executa um arquivo Neuralese nativo.",""},
 {"fydai","aplicativos","fydai","fydai","Mostra o estado do fydelisbot e do monitor.",""},
 {"json","aplicativos","json <texto>","json {\"fundo\":\"/fyd/fundo.png\"}","Valida JSON, padrao de leitura do sistema.","Erro mostra linha e coluna."},
 {"camera","aplicativos","camera","camera","Detecta webcam USB/UVC sem ligar a camera.",""},
 {"fydel","aplicativos","fydel [arquivo]","fydel /fyd/usuario/documentos/nota.txt","Abre o editor de texto.",""}
};
static const char*fyd_categorias[]={"sistema","arquivos","rede","seguranca","aplicativos","ajuda",0};
static const char*fyd_categoria_titulo(const char*c){
 if(eq(c,"sistema"))return "Sistema";if(eq(c,"arquivos"))return "Arquivos";
 if(eq(c,"rede"))return "Rede e internet";if(eq(c,"seguranca"))return "Seguranca";
 if(eq(c,"aplicativos"))return "Aplicativos";return "Ajuda";
}
static int fyd_eq_i(const char*a,const char*b){
 size_t i=0;if(!a||!b)return 0;
 while(a[i]&&b[i]){char x=a[i],y=b[i];if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;i++;}
 return a[i]==b[i];
}
static int fyd_distancia(const char*a,const char*b){
 int la=(int)ln(a),lb=(int)ln(b);if(la>31||lb>31)return 99;
 int ant[32],atu[32];for(int j=0;j<=lb;j++)ant[j]=j;
 for(int i=1;i<=la;i++){atu[0]=i;for(int j=1;j<=lb;j++){
  int custo=(a[i-1]==b[j-1])?0:1;int v=ant[j]+1;
  if(atu[j-1]+1<v)v=atu[j-1]+1;if(ant[j-1]+custo<v)v=ant[j-1]+custo;atu[j]=v;}
  for(int j=0;j<=lb;j++)ant[j]=atu[j];}
 return ant[lb];
}
int fyd_commandas_total(void){return (int)(sizeof(fyd_catalogo)/sizeof(fyd_catalogo[0]));}
const char*fyd_commandas_nome(int i){return i>=0&&i<fyd_commandas_total()?fyd_catalogo[i].fyd_nome:0;}
const char*fyd_commandas_sugerir(const char*cmd){
 if(!cmd||!cmd[0])return 0;const char*melhor=0;int nota=99;
 for(int i=0;i<fyd_commandas_total();i++){
  const char*n=fyd_catalogo[i].fyd_nome;size_t p=0;
  while(cmd[p]&&n[p]&&cmd[p]==n[p])p++;
  int d=fyd_distancia(cmd,n);if(p>=3&&d>2)d=2;
  if(d<nota){nota=d;melhor=n;}
 }
 for(int i=0;fyd_categorias[i];i++){int d=fyd_distancia(cmd,fyd_categorias[i]);if(d<nota){nota=d;melhor=fyd_categorias[i];}}
 return nota<=2?melhor:0;
}
int fyd_commandas_completar(char*linha,size_t tam){
 if(!linha||!tam||!linha[0])return 0;const char*achado=0;int qtd=0;
 for(int i=0;i<fyd_commandas_total();i++)if(starts(fyd_catalogo[i].fyd_nome,linha)){achado=fyd_catalogo[i].fyd_nome;qtd++;}
 if(qtd==1&&achado){cp(linha,achado,tam);return 1;}return 0;
}
static size_t fyd_ajuda_linha(char*o,size_t m,size_t p,const FydComandoInfo*c){
 p=app(o,m,p,"  ");p=app(o,m,p,c->fyd_nome);
 size_t n=ln(c->fyd_nome);while(n<15){p=app(o,m,p," ");n++;}
 p=app(o,m,p,c->fyd_descricao);return app(o,m,p,"\n");
}
int fyd_commandas_ajuda_texto(const char*topico,char*saida,size_t tam){
 if(!saida||!tam)return -1;saida[0]=0;size_t p=0;
 if(!topico||!topico[0]){
  p=app(saida,tam,p,"=== AJUDA DO FYDELTERM ===\n");
  p=app(saida,tam,p,"Digite: ajuda <categoria>  ou  ajuda <comando>\n\n");
  for(int i=0;fyd_categorias[i];i++){
   int q=0;for(int j=0;j<fyd_commandas_total();j++)if(eq(fyd_catalogo[j].fyd_categoria,fyd_categorias[i]))q++;
   p=app(saida,tam,p,"  ajuda ");p=app(saida,tam,p,fyd_categorias[i]);
   size_t n=ln(fyd_categorias[i]);while(n<12){p=app(saida,tam,p," ");n++;}
   p=app(saida,tam,p,fyd_categoria_titulo(fyd_categorias[i]));p=app(saida,tam,p," (");
   p=appn(saida,tam,p,(uint64_t)q);p=app(saida,tam,p," comandos)\n");
  }
  p=app(saida,tam,p,"\nEssenciais: ajuda  listar  estrutura  internet  versao\n");
  p=app(saida,tam,p,"Exemplo: ajuda internet\n");
  p=app(saida,tam,p,"Tab completa o comando. Erro de digitacao recebe sugestao.\n");
  return 0;
 }
 for(int i=0;fyd_categorias[i];i++)if(fyd_eq_i(topico,fyd_categorias[i])){
  p=app(saida,tam,p,"=== ");p=app(saida,tam,p,fyd_categoria_titulo(fyd_categorias[i]));p=app(saida,tam,p," ===\n");
  for(int j=0;j<fyd_commandas_total();j++)if(eq(fyd_catalogo[j].fyd_categoria,fyd_categorias[i]))
   p=fyd_ajuda_linha(saida,tam,p,&fyd_catalogo[j]);
  p=app(saida,tam,p,"Detalhe: ajuda <comando>  Exemplo: ajuda ");
  for(int j=0;j<fyd_commandas_total();j++)if(eq(fyd_catalogo[j].fyd_categoria,fyd_categorias[i])){p=app(saida,tam,p,fyd_catalogo[j].fyd_nome);break;}
  app(saida,tam,p,"\n");return 0;
 }
 for(int i=0;i<fyd_commandas_total();i++)if(fyd_eq_i(topico,fyd_catalogo[i].fyd_nome)){
  const FydComandoInfo*c=&fyd_catalogo[i];
  p=app(saida,tam,p,"Comando: ");p=app(saida,tam,p,c->fyd_nome);p=app(saida,tam,p,"\n");
  p=app(saida,tam,p,"Categoria: ");p=app(saida,tam,p,fyd_categoria_titulo(c->fyd_categoria));p=app(saida,tam,p,"\n");
  p=app(saida,tam,p,"O que faz: ");p=app(saida,tam,p,c->fyd_descricao);p=app(saida,tam,p,"\n");
  p=app(saida,tam,p,"Uso: ");p=app(saida,tam,p,c->fyd_uso);p=app(saida,tam,p,"\n");
  p=app(saida,tam,p,"Exemplo: ");p=app(saida,tam,p,c->fyd_exemplo);p=app(saida,tam,p,"\n");
  if(c->fyd_nota[0]){p=app(saida,tam,p,"Nota: ");p=app(saida,tam,p,c->fyd_nota);p=app(saida,tam,p,"\n");}
  return 0;
 }
 p=app(saida,tam,p,"Ajuda nao encontrou: ");p=app(saida,tam,p,topico);p=app(saida,tam,p,"\n");
 const char*s=fyd_commandas_sugerir(topico);
 if(s){p=app(saida,tam,p,"Voce quis dizer: ajuda ");p=app(saida,tam,p,s);p=app(saida,tam,p,"\n");}
 app(saida,tam,p,"Categorias: sistema arquivos rede seguranca aplicativos ajuda\n");
 return 1;
}
int fyd_commandas_eh_admin(void){const FydSessaoAtiva*s=auth_sessao_atual();return s&&s->autenticado&&s->nivel>=FYD_PERM_ADMIN;}

int fyd_commandas_pode_executar(const char*cmd,long argc,char**argv){
 const char*dest[]={"remover","mkpart","rmpart","format","reiniciar","desligar",0};
 for(int i=0;dest[i];i++)if(eq(cmd,dest[i])){
  if(!fyd_commandas_eh_admin())return 1;
  if(argc<2||!eq(argv[argc-1],"confirmar"))return 2;
 }
 return 0;
}

int jpg_dimensoes(const uint8_t*d,size_t n,int*largura,int*altura){
 if(!jpg_has_soi_marker(d,n)||!largura||!altura)return -1;size_t pos=2;
 while(pos+4<=n){if(d[pos]!=0xFF)return -2;uint8_t marker=d[pos+1];pos+=2;
  if(marker==0xD9||marker==0xDA)break;if(marker>=0xD0&&marker<=0xD7)continue;
  if(pos+2>n)return -3;size_t len=((size_t)d[pos]<<8)|d[pos+1];if(len<2||pos+len>n)return -4;
  if(marker==0xC0||marker==0xC1||marker==0xC2){if(len<7)return -5;*altura=(d[pos+3]<<8)|d[pos+4];*largura=(d[pos+5]<<8)|d[pos+6];
   return (*largura>0&&*altura>0&&*largura<=16384&&*altura<=16384)?0:-6;}
  pos+=len;}
 return -7;
}
/* ---------- perfil isolado, configuração e bloqueio ---------- */
typedef struct __attribute__((packed)){uint32_t uid;char chave[32];char valor[128];}FydConfig;
static int fyd_tela_bloqueada=0;static uint32_t fyd_bloqueio_min=10;static uint64_t fyd_ultima_atividade=0;
int fyd_perfil_pode_acessar(uint32_t uid_dono,int escrita){
 const FydSessaoAtiva*s=auth_sessao_atual();uint32_t uid=auth_uid_atual();
 if(!s||!s->autenticado||fyd_tela_bloqueada)return 0;
 if(uid==uid_dono)return 1;
 if(s->nivel>=FYD_PERM_ADMIN){audit_registrar(AUDIT_ACESSO_NEGADO,AUDIT_AVISO,s->usuario,escrita?"admin acessou perfil alheio para escrita":"admin acessou perfil alheio para leitura");return 1;}
 audit_registrar(AUDIT_ACESSO_NEGADO,AUDIT_ALERTA,s->usuario,"tentativa de acesso a perfil de outro usuario negada");
 return 0;
}
int fyd_config_definir(const char*chave,const char*valor){
 const FydSessaoAtiva*s=auth_sessao_atual();if(!s||!s->autenticado||fyd_tela_bloqueada||!chave||!valor)return -5;
 int fd=fs_abrir("/fyd/config/configuracao.fydb",0x42);if(fd<0)return -1;
 if(fydb_init(fd,sizeof(FydConfig),128)!=0){fs_fechar(fd);return -1;}
 FydConfig r;z(&r,sizeof(r));r.uid=auth_uid_atual();cp(r.chave,chave,32);cp(r.valor,valor,128);
 int idx=-1,total=(int)fydb_contar(fd);
 for(int i=0;i<total;i++){FydConfig x;if(fydb_ler(fd,(size_t)i,&x)==0&&x.uid==r.uid&&eq(x.chave,chave)){idx=i;break;}}
 int rc=idx>=0?fydb_escrever(fd,(size_t)idx,&r):(int)fydb_inserir(fd,&r);fs_fechar(fd);
 if(rc>=0)audit_registrar(AUDIT_CONFIG_ALTERADA,AUDIT_INFO,chave,"configuracao do perfil alterada");
 return rc<0?-1:0;
}
int fyd_config_obter(const char*chave,char*saida,size_t tam){
 const FydSessaoAtiva*s=auth_sessao_atual();if(!s||!s->autenticado||fyd_tela_bloqueada||!chave||!saida)return -5;
 int fd=fs_abrir("/fyd/config/configuracao.fydb",0x42);if(fd<0)return -1;
 if(fydb_init(fd,sizeof(FydConfig),128)!=0){fs_fechar(fd);return -1;}
 int total=(int)fydb_contar(fd),rc=-2;
 for(int i=0;i<total;i++){FydConfig x;if(fydb_ler(fd,(size_t)i,&x)==0&&x.uid==auth_uid_atual()&&eq(x.chave,chave)){cp(saida,x.valor,tam);rc=0;break;}}
 fs_fechar(fd);return rc;
}
void fyd_sessao_atividade(void){fyd_ultima_atividade=timer_ler_ticks?timer_ler_ticks():0;}
int fyd_sessao_bloquear(void){const FydSessaoAtiva*s=auth_sessao_atual();if(!s||!s->autenticado)return -5;fyd_tela_bloqueada=1;audit_registrar(AUDIT_CONFIG_ALTERADA,AUDIT_INFO,s->usuario,"tela bloqueada; recentes e notificacoes ocultos");return 0;}
int fyd_sessao_desbloquear(const char*senha){
 const FydSessaoAtiva*s=auth_sessao_atual();if(!fyd_tela_bloqueada)return 0;if(!s||!senha)return -5;
 char nome[24];cp(nome,s->usuario,sizeof(nome));int rc=auth_login(nome,senha);if(rc==0){fyd_tela_bloqueada=0;fyd_sessao_atividade();}return rc;
}
int fyd_sessao_bloqueada(void){
 if(!fyd_tela_bloqueada&&fyd_bloqueio_min&&timer_ler_ticks&&fyd_ultima_atividade){
  uint64_t limite=(uint64_t)fyd_bloqueio_min*60*100;
  if(timer_ler_ticks()-fyd_ultima_atividade>limite)fyd_sessao_bloquear();
 }
 return fyd_tela_bloqueada;
}
int fyd_bloqueio_definir_minutos(uint32_t minutos){
 if(minutos>240)return -4;fyd_bloqueio_min=minutos;char v[16];size_t p=appn(v,sizeof(v),0,minutos);(void)p;
 return fyd_config_definir("bloqueio_minutos",v);
}
int fyd_trocar_usuario(const char*usuario,const char*senha){
 auth_logout();fyd_tela_bloqueada=0;int rc=auth_login(usuario,senha);if(rc==0)fyd_sessao_atividade();return rc;
}

/* ---------- fydelisbot: canal Neuralese aberto a qualquer IA ---------- */
int fydelisbot_canal_teste(char*saida,size_t tam){
 if(!saida||tam<64)return -1;
 /* Exemplo executavel: IA de exemplo troca mensagem pelo canal. */
 int rc=neuralese_executar_texto(
   "intent ola fydelisbot, canal aberto\n"
   "embed fydelistechos seguro\n"
   "send_recv IA_EXEMPLO -> FYDELISBOT\n",saida,tam);
 if(rc==0){
  size_t p=ln(saida);
  p=app(saida,tam,p,"canal Neuralese: ABERTO para qualquer IA\n");
  p=app(saida,tam,p,"mudanca no sistema: proposta -> teste -> auditoria -> aprovacao do dono -> rollback\n");
  (void)p;
  audit_registrar(AUDIT_NEURALESE,AUDIT_INFO,"fydelisbot","canal Neuralese testado com IA de exemplo");
 }
 return rc;
}
int fydelisbot_proposta_registrar(const char*ia,const char*proposta,char*saida,size_t tam){
 if(!ia||!proposta||!saida||tam<64)return -1;
 /* Registra e audita; NAO aplica nada. Dono aprova depois. */
 char msg[96];size_t p=app(msg,sizeof(msg),0,"proposta de ");p=app(msg,sizeof(msg),p,ia);
 p=app(msg,sizeof(msg),p,": ");app(msg,sizeof(msg),p,proposta);
 audit_registrar(AUDIT_NEURALESE,AUDIT_AVISO,"fydelisbot",msg);
 saida[0]=0;p=app(saida,tam,0,"proposta registrada e auditada; aguardando teste e aprovacao do dono. Nada foi alterado.\n");
 (void)p;return 0;
}

/* ---- Verificacao em duas etapas (2FA local, opcional) ----
   Codigo temporario tipo TOTP (janela de 30s pelo RTC, SHA-256 truncado),
   funciona sem internet. Codigo de recuperacao guardado so com hash,
   uso unico, auditado. Ativar exige sessao; primeiro admin nunca e
   travado (2FA nasce desativado). */
static uint8_t fyd_cmos(uint8_t reg){
#if defined(__x86_64__)||defined(__i386__)
 __asm__ volatile("outb %0,$0x70"::"a"(reg));uint8_t v;__asm__ volatile("inb $0x71,%0":"=a"(v));return v;
#else
 (void)reg;return 0;
#endif
}
static uint32_t fyd_bcd(uint8_t v){return (v&0x0f)+((v>>4)*10);}
uint64_t fyd_2fa_janela_atual(void){
 uint32_t s=fyd_bcd(fyd_cmos(0)),mi=fyd_bcd(fyd_cmos(2)),h=fyd_bcd(fyd_cmos(4));
 uint32_t d=fyd_bcd(fyd_cmos(7)),mo=fyd_bcd(fyd_cmos(8)),y=2000+fyd_bcd(fyd_cmos(9));
 uint64_t dias=(uint64_t)(y-1970)*365+(y-1969)/4+ (mo-1)*30 + (d-1);
 return (dias*86400ULL+h*3600+mi*60+s)/30;
}
uint32_t fyd_2fa_codigo(const char*segredo,uint64_t janela){
 if(!segredo)return 0;char buf[96];size_t n=0;
 for(size_t i=0;segredo[i]&&n<80;i++)buf[n++]=segredo[i];buf[n++]=':';
 char num[24];int k=0;uint64_t j=janela;if(!j)num[k++]='0';
 while(j){num[k++]=(char)('0'+j%10);j/=10;}
 while(k&&n<95)buf[n++]=num[--k];
 uint8_t h[32];sha256(h,buf,n);
 uint32_t v=((uint32_t)h[0]<<24)|((uint32_t)h[1]<<16)|((uint32_t)h[2]<<8)|h[3];
 return v%1000000;
}
int fyd_2fa_ativo(void){char v[8];return fyd_config_obter("2fa_ativo",v,sizeof(v))==0&&v[0]=='1';}
int fyd_2fa_ativar(const char*segredo,const char*recuperacao){
 if(!segredo||!recuperacao||ln(segredo)<8||ln(recuperacao)<8)return -4;
 uint8_t h[32];sha256(h,recuperacao,ln(recuperacao));char hex[65];
 static const char*H="0123456789abcdef";
 for(int i=0;i<32;i++){hex[i*2]=H[h[i]>>4];hex[i*2+1]=H[h[i]&15];}hex[64]=0;
 if(fyd_config_definir("2fa_segredo",segredo))return -1;
 if(fyd_config_definir("2fa_recuperacao_hash",hex))return -1;
 if(fyd_config_definir("2fa_ativo","1"))return -1;
 audit_registrar(19,1,"2fa","verificacao em duas etapas ativada");return 0;
}
int fyd_2fa_desativar(void){
 if(fyd_config_definir("2fa_ativo","0"))return -1;
 audit_registrar(19,1,"2fa","verificacao em duas etapas desativada");return 0;
}
int fyd_2fa_conferir(const char*codigo){
 if(!codigo||!codigo[0])return -4;
 if(!fyd_2fa_ativo())return 0;
 char seg[64];if(fyd_config_obter("2fa_segredo",seg,sizeof(seg)))return -1;
 uint64_t j=fyd_2fa_janela_atual();uint32_t dig=0;int nd=0;
 for(size_t i=0;codigo[i];i++){if(codigo[i]<'0'||codigo[i]>'9'){nd=-1;break;}dig=dig*10+(uint32_t)(codigo[i]-'0');nd++;}
 if(nd==6&&(dig==fyd_2fa_codigo(seg,j)||dig==fyd_2fa_codigo(seg,j-1)||dig==fyd_2fa_codigo(seg,j+1))){
   audit_registrar(19,0,"2fa","segunda etapa aprovada");return 0;}
 /* recuperacao: hash, uso unico */
 char salvo[80];
 if(fyd_config_obter("2fa_recuperacao_hash",salvo,sizeof(salvo))==0&&salvo[0]){
   uint8_t h[32];sha256(h,codigo,ln(codigo));char hex[65];
   static const char*H="0123456789abcdef";
   for(int i=0;i<32;i++){hex[i*2]=H[h[i]>>4];hex[i*2+1]=H[h[i]&15];}hex[64]=0;
   int igual=1;for(int i=0;i<64;i++)if(hex[i]!=salvo[i])igual=0;
   if(igual){fyd_config_definir("2fa_recuperacao_hash","");
     audit_registrar(19,2,"2fa","codigo de recuperacao usado (uso unico)");return 0;}
 }
 audit_registrar(19,2,"2fa","segunda etapa recusada");return -7;
}

/* ---------- comandos novos: internet, json, camera, lixeira ---------- */
#include "core/fyd_json.h"
#include "core/fyd_internet.h"
#include "core/fyd_lixeira.h"
#include "core/fyd_instalador.h"
#include "drivers/fyd_uvc.h"
#include "core/fyd_userland.h"
#include "../user/elf_exemplo/hello_elf.h"
static void fyd_serial(const char*t){for(int i=0;t&&t[i];i++){unsigned char st;
 do{__asm__ volatile("inb %1,%0":"=a"(st):"Nd"((unsigned short)0x3FD));}while(!(st&0x20));
 __asm__ volatile("outb %0,%1"::"a"((unsigned char)t[i]),"Nd"((unsigned short)0x3F8));}}
static char fyd_user_saida[1024]; static size_t fyd_user_saida_len;
static void fyd_user_capturar(const char*t,uint64_t n){
 for(uint64_t i=0;i<n&&fyd_user_saida_len<sizeof(fyd_user_saida)-1;i++)
  fyd_user_saida[fyd_user_saida_len++]=t[i];
 fyd_user_saida[fyd_user_saida_len]=0;
}
int fyd_cmd_executar(long argc,char**argv,char*saida,size_t tam){
 if(!saida||!tam)return -1;
 fyd_userland_inicializar();
 fyd_user_saida_len=0;fyd_user_saida[0]=0;
 fyd_userland_definir_saida(fyd_user_capturar);
 int32_t cod=-1;int r;
 if(argc>=2)r=fyd_userland_executar_arquivo(argv[1],&cod);
 else r=fyd_userland_executar_elf(fyd_hello_elf,fyd_hello_elf_tam,"hello.elf",&cod);
 fyd_serial("EXECUTAR r=");{char b[4];b[0]=r<0?'-':'0';b[1]=(char)('0'+(r<0?-r:r)%10);b[2]='\n';b[3]=0;fyd_serial(b);}
 fyd_serial("EXECUTAR saida: ");fyd_serial(fyd_user_saida);
 size_t p=app(saida,tam,0,fyd_user_saida);
 if(r==0){p=app(saida,tam,p,"[userland] processo terminou, codigo ");
  p=appn(saida,tam,p,(uint64_t)(cod<0?0:cod));}
 else {p=app(saida,tam,p,"[userland] nao executou: erro ");
  p=appn(saida,tam,p,(uint64_t)(-r));
  p=app(saida,tam,p," (uso: executar [/fyd/apps/app.elf])");}
 return r;
}
int fyd_cmd_internet(char*saida,size_t tam){
 if(!saida||!tam)return -1;
 fyd_internet_testar();
 uint64_t ini=timer_ler_ticks?timer_ler_ticks():0;
 while(timer_ler_ticks&&timer_ler_ticks()-ini<2000){
  fyd_internet_tick();
  if(fyd_internet_ok())break;
  const char*e=fyd_internet_estado();
  if(e[10]=='D'||e[10]=='s')break; /* DNS ok HTTP falhou / sem IP */
 }
 fyd_rede_diagnostico(saida,tam);
 return fyd_internet_ok()?0:-1;
}
int fyd_cmd_json(long argc,char**argv,char*saida,size_t tam){
 if(!saida||!tam)return -1;
 if(argc<2){cp(saida,"Uso: json {\"fundo\":\"/fyd/fundo.png\"}  (valida, nao executa)",tam);return -1;}
 static char texto[1024];size_t p=0;texto[0]=0;
 for(long i=1;i<argc;i++){if(i>1)p=app(texto,sizeof(texto),p," ");
  p=app(texto,sizeof(texto),p,argv[i]);}
 FydJsonErro erro;
 if(fyd_json_validar(texto,ln(texto),&erro)!=0){
  size_t q=app(saida,tam,0,"JSON invalido na linha ");
  q=appn(saida,tam,q,(uint64_t)erro.linha);
  q=app(saida,tam,q,", coluna ");
  q=appn(saida,tam,q,(uint64_t)erro.coluna);
  q=app(saida,tam,q,": ");app(saida,tam,q,erro.msg);
  return -2;
 }
 char fundo[128];
 if(fyd_json_obter_texto(texto,ln(texto),"fundo",fundo,sizeof(fundo),0)==0){
  size_t q=app(saida,tam,0,"JSON valido. fundo = ");
  app(saida,tam,q,fundo);return 0;
 }
 cp(saida,"JSON valido (padrao de leitura do sistema)",tam);
 return 0;
}
int fyd_cmd_camera(char*saida,size_t tam){
 if(!saida||!tam)return -1;
 fyd_uvc_escanear();
 const FydUvcEstado*u=fyd_uvc_estado();
 size_t p=app(saida,tam,0,fyd_uvc_msg());
 p=app(saida,tam,p," | controlador ");p=app(saida,tam,p,u->tipo);
 p=app(saida,tam,p," portas ");p=appn(saida,tam,p,(uint64_t)u->portas);
 p=app(saida,tam,p," conectadas ");p=appn(saida,tam,p,(uint64_t)u->portas_conectadas);
 p=app(saida,tam,p," | camera so liga com permissao na FydelisCam");
 return 0;
}
int fyd_cmd_lixeira(char*saida,size_t tam){
 if(!saida||!tam)return -1;
 FydLixeiraItem itens[12];int n=fyd_lixeira_listar(itens,12);
 if(!n){cp(saida,"Lixeira vazia",tam);return 0;}
 size_t p=app(saida,tam,0,"Lixeira:\n");
 for(int i=0;i<n;i++){p=app(saida,tam,p,itens[i].nome);
  p=app(saida,tam,p," <- ");p=app(saida,tam,p,itens[i].origem);
  p=app(saida,tam,p,"\n");}
 return 0;
}
