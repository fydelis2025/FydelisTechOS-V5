/* Aplicativos do Adiel convertidos para C leve do FydelisTechOS (fyd_).
 * Origem: fyd_conversor (C/GTK), fydelis-asm-studio (C/GTK4),
 * FydelisCam/FydelisCapture/Fydelis-Paint (C++/Qt), fydelis-monitor (C/GTK).
 * O que depende de hardware/driver que o sistema ainda nao tem mostra
 * estado honesto, sem travar e sem fingir funcionamento. */
#include "apps.h"
#include "graphics/fyd_bmp.h"
#include "graphics/png_kernel.h"
#include "core/multimidia/include/fyd_mjpeg.h"
#include "fyd_amostras.h"
#include "drivers/fyd_uvc.h"
#include "core/fyd_internet.h"
#include "core/fyd_lixeira.h"

extern uint64_t fb_base; extern uint32_t fb_largura, fb_altura, fb_pitch;
extern int64_t fs_ler_arquivo(const char*, void*, uint64_t);
extern const char *rede_ler_ip(void);
extern const char *rede_ler_gateway(void);
extern const char *rede_ler_dns(void);
/* amostras p/ o fundo do desktop (fyd_fundo.c) */
const unsigned char *fyd_amostra_imagem(int tipo,int*tam){
    if(tipo==0){*tam=(int)sizeof(fyd_amostra_bmp);return fyd_amostra_bmp;}
    if(tipo==1){*tam=(int)sizeof(fyd_amostra_png);return fyd_amostra_png;}
    *tam=(int)sizeof(fyd_amostra_jpg);return fyd_amostra_jpg;
}

#define BG 0xFF140B29
#define TIT 0xFF2A1050
#define BORDA 0xFF9D4EDD
#define TXT 0xFFF0E6FF
#define SUAVE 0xFFCBD5E1
#define CIANO 0xFF00F5D4
#define VERDE 0xFF00FF9C
#define AMARELO 0xFFFFD166
#define VERMELHO 0xFFFF4D6D
#define BTN 0xFF5A189A

static int slen(const char*s){int n=0;while(s[n])n++;return n;}
static void scpy(char*d,const char*s,int tam){int i=0;while(s[i]&&i<tam-1){d[i]=s[i];i++;}d[i]=0;}
static void scat(char*d,const char*s,int tam){int n=slen(d);scpy(d+n,s,tam-n);}
static void scat_num(char*d,uint32_t v,int tam){char t[12];int i=0;if(!v)t[i++]='0';char r[12];int j=0;while(v){r[j++]=(char)('0'+v%10);v/=10;}while(j)t[i++]=r[--j];t[i]=0;scat(d,t,tam);}

static void moldura(FydelisApp*a,const char*titulo){
    gui_retangulo(a->x,a->y,a->w,a->h,BG); gui_borda(a->x,a->y,a->w,a->h,BORDA);
    gui_retangulo(a->x+1,a->y+1,a->w-2,26,TIT);
    gui_texto_limite(a->x+12,a->y+6,titulo,TXT,a->w-48);
    gui_retangulo(a->x+a->w-24,a->y+3,20,20,0xFF9D0208);
    gui_texto_titulo(a->x+a->w-19,a->y+6,"X",TXT);
}
static void linha(FydelisApp*a,int y,const char*s,uint32_t cor){
    gui_texto_limite(a->x+14,a->y+y,s,cor,a->w-28);
}
static void botao(FydelisApp*a,int x,int y,int w,const char*s){
    gui_retangulo(a->x+x,a->y+y,w,28,BTN); gui_borda(a->x+x,a->y+y,w,28,BORDA);
    int tw=gui_texto_largura(s); if(tw>w-8)tw=w-8;
    gui_texto_limite(a->x+x+(w-tw)/2,a->y+y+7,s,TXT,w-8);
}
static int clicou(int rx,int ry,int x,int y,int w,int h){
    return rx>=x&&rx<x+w&&ry>=y&&ry<y+h;
}

/* ---------- 0: Fydelis Conversor (conversoes reais do fyd_calc.c) ---------- */
static char conv_entrada[16]="255";
static void fyd_decimal_para_binario(uint32_t n,char*s){int i=0;if(!n){s[0]='0';s[1]=0;return;}char r[33];int j=0;while(n){r[j++]=(char)('0'+(n&1));n>>=1;}while(j)s[i++]=r[--j];s[i]=0;}
static void fyd_decimal_para_hexa(uint32_t n,char*s){const char*d="0123456789ABCDEF";int i=0;if(!n){s[0]='0';s[1]=0;return;}char r[9];int j=0;while(n){r[j++]=d[n&15];n>>=4;}while(j)s[i++]=r[--j];s[i]=0;}
static uint32_t conv_valor(void){uint32_t v=0;for(int i=0;conv_entrada[i];i++){char c=conv_entrada[i];if(c>='0'&&c<='9')v=v*10+(uint32_t)(c-'0');}return v;}
static void conv_tecla(char c){
    int n=slen(conv_entrada);
    if(c=='\b'){if(n)conv_entrada[n-1]=0;}
    else if(c>='0'&&c<='9'&&n<10){conv_entrada[n]=c;conv_entrada[n+1]=0;}
}

/* ---------- 1: Fydelis ASM Studio (editor + conferencia de mnemonicos) ---------- */
static char asm_codigo[96]="mov rax, 1";
static char asm_msg[96]="Digite o codigo e clique Conferir";
static const char*asm_mn[]={"mov","add","sub","xor","inc","dec","cmp","jmp","je","jne","call","ret","push","pop","int","syscall","nop","hlt","lea","and","or","shl","shr",0};
static void asm_conferir(void){
    char palavra[16];int i=0;while(asm_codigo[i]&&asm_codigo[i]!=' '&&i<15){palavra[i]=asm_codigo[i];i++;}palavra[i]=0;
    for(int k=0;asm_mn[k];k++){int ig=1;for(int j=0;;j++){if(palavra[j]!=asm_mn[k][j]){ig=0;break;}if(!palavra[j])break;}
        if(ig){scpy(asm_msg,"OK: mnemonico reconhecido (",sizeof(asm_msg));scat(asm_msg,palavra,sizeof(asm_msg));scat(asm_msg,"). Montar/executar: fase userland.",sizeof(asm_msg));return;}}
    scpy(asm_msg,"Erro claro: mnemonico nao reconhecido: ",sizeof(asm_msg));scat(asm_msg,palavra,sizeof(asm_msg));
}
static void asm_tecla(char c){int n=slen(asm_codigo);
    if(c=='\b'){if(n)asm_codigo[n-1]=0;}
    else if(c>=32&&c<127&&n<90){asm_codigo[n]=c;asm_codigo[n+1]=0;}}

/* ---------- 2/3: Cam e Capture ---------- */
static char cam_msg[160]="Clique Procurar camera (nao liga nada)";
static uint32_t cap_thumb[120*68]; static int cap_ok=0;
static void cap_capturar(void){
    if(!fb_base||!fb_largura||!fb_altura)return;
    uint32_t pitch=fb_pitch?fb_pitch:fb_largura*4;
    for(int y=0;y<68;y++)for(int x=0;x<120;x++){
        uint32_t sx=(uint32_t)x*fb_largura/120, sy=(uint32_t)y*fb_altura/68;
        cap_thumb[y*120+x]=*(uint32_t*)(uintptr_t)(fb_base+(uint64_t)sy*pitch+sx*4);
    }
    cap_ok=1;
}

/* ---------- 4: Fydelis Monitor (rede real do sistema) ---------- */
static char mon_msg[96]="Clique Atualizar";

/* ---------- 5: Visualizador de imagem BMP/PNG/JPG ---------- */
static uint32_t img_pixels[320*200];
static int img_w=0,img_h=0,img_zoom=0; /* 0=ajustar,1=100%,2=200% */
static char img_msg[96]="Clique BMP, PNG ou JPG";
static int img_decodificar(const unsigned char*dados,int tam,const char*nome){
    img_w=0;img_h=0;
    bmp_imagem_t bmp;
    if(fyd_bmp_analisar(dados,(size_t)tam,&bmp)==0){
        int w=bmp.largura>320?320:bmp.largura, h=bmp.altura>200?200:bmp.altura;
        int bytes=bmp.bpp/8;
        for(int y=0;y<h;y++){int sy=bmp.bottom_up?(bmp.altura-1-y):y;
            if(sy<0||sy>=bmp.altura)continue;
            for(int x=0;x<w;x++){const uint8_t*p=bmp.pixels+((size_t)sy*(size_t)bmp.largura+(size_t)x)*(size_t)bytes;
                img_pixels[y*320+x]=0xFF000000u|((uint32_t)p[2]<<16)|((uint32_t)p[1]<<8)|p[0];}}
        img_w=w;img_h=h;
    }else if(png_is_valid_signature(dados,(size_t)tam)){
        PngDecoded img; img.width=0;img.height=0;img.rgba=0;
        if(png_decode_rgba(dados,(size_t)tam,&img)!=0||!img.rgba){
            scpy(img_msg,"Erro claro: PNG invalido ou nao suportado",sizeof(img_msg));return -1;}
        int w=(int)img.width>320?320:(int)img.width, h=(int)img.height>200?200:(int)img.height;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){uint8_t*p=img.rgba+((size_t)y*img.width+(size_t)x)*4;
            img_pixels[y*320+x]=0xFF000000u|((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];}
        img_w=w;img_h=h; png_free(&img);
    }else if(tam>=3&&dados[0]==0xFF&&dados[1]==0xD8){
        fyd_imagem_buf_t buf; buf.pixels=img_pixels;buf.largura=320;buf.altura=200;buf.pitch_pixels=320;
        if(!fyd_mjpeg_decodificar(dados,(size_t)tam,&buf)){
            scpy(img_msg,"Erro claro: JPG invalido ou nao baseline",sizeof(img_msg));return -1;}
        img_w=buf.largura;img_h=buf.altura;
    }else{
        scpy(img_msg,"Erro claro: arquivo nao e BMP, PNG nem JPG",sizeof(img_msg));return -1;
    }
    scpy(img_msg,nome,sizeof(img_msg));scat(img_msg," aberto: ",sizeof(img_msg));
    scat_num(img_msg,(uint32_t)img_w,sizeof(img_msg));scat(img_msg,"x",sizeof(img_msg));
    scat_num(img_msg,(uint32_t)img_h,sizeof(img_msg));
    return 0;
}
static unsigned char img_arquivo[65536];
static void img_abrir_arquivo(void){
    const char*caminhos[]={"/fyd/imagem.bmp","/fyd/imagem.png","/fyd/imagem.jpg",0};
    for(int i=0;caminhos[i];i++){int64_t n=fs_ler_arquivo(caminhos[i],img_arquivo,sizeof(img_arquivo));
        if(n>0){img_decodificar(img_arquivo,(int)n,caminhos[i]);return;}}
    scpy(img_msg,"Sem /fyd/imagem.bmp|png|jpg - use as amostras",sizeof(img_msg));
}

/* ---------- 6: Fydelis Paint ---------- */
#define PAINT_W 320
#define PAINT_H 200
static uint32_t paint_canvas[PAINT_W*PAINT_H];
static uint32_t paint_cor=0xFF9D4EDD; static int paint_borracha=0,paint_iniciado=0;
static char paint_msg[96]="Arraste o mouse na tela para desenhar";
static const uint32_t paint_cores[]={0xFF9D4EDD,0xFF00F5D4,0xFFFFD166,0xFFFF4D6D,0xFF00FF9C,0xFFF8FAFC,0xFF000000};
static void paint_limpar(void){for(int i=0;i<PAINT_W*PAINT_H;i++)paint_canvas[i]=0xFFF8FAFC;paint_iniciado=1;}
static void paint_pincel(int cx,int cy){
    uint32_t cor=paint_borracha?0xFFF8FAFC:paint_cor;
    for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++){
        int x=cx+dx,y=cy+dy; if(x>=0&&x<PAINT_W&&y>=0&&y<PAINT_H)paint_canvas[y*PAINT_W+x]=cor;}
}
static void paint_preencher(void){
    uint32_t alvo=paint_canvas[0]; if(alvo==paint_cor)return;
    static int fila[PAINT_W*PAINT_H]; int ini=0,fim=0; fila[fim++]=0;
    while(ini<fim){int p=fila[ini++]; if(paint_canvas[p]!=alvo)continue;
        paint_canvas[p]=paint_cor; int x=p%PAINT_W,y=p/PAINT_W;
        if(x>0)fila[fim++]=p-1; if(x<PAINT_W-1)fila[fim++]=p+1;
        if(y>0)fila[fim++]=p-PAINT_W; if(y<PAINT_H-1)fila[fim++]=p+PAINT_W;}
}
static unsigned char paint_bmp[54+PAINT_W*PAINT_H*3];
static int paint_gerar_bmp(void){
    int tam=54+PAINT_W*PAINT_H*3;
    for(int i=0;i<54;i++)paint_bmp[i]=0;
    paint_bmp[0]='B';paint_bmp[1]='M';
    paint_bmp[2]=(unsigned char)tam;paint_bmp[3]=(unsigned char)(tam>>8);paint_bmp[4]=(unsigned char)(tam>>16);
    paint_bmp[10]=54;paint_bmp[14]=40;
    paint_bmp[18]=(unsigned char)PAINT_W;paint_bmp[19]=(unsigned char)(PAINT_W>>8);
    paint_bmp[22]=(unsigned char)PAINT_H;paint_bmp[23]=(unsigned char)(PAINT_H>>8);
    paint_bmp[26]=1;paint_bmp[28]=24;
    int pos=54;
    for(int y=PAINT_H-1;y>=0;y--)for(int x=0;x<PAINT_W;x++){uint32_t c=paint_canvas[y*PAINT_W+x];
        paint_bmp[pos++]=(unsigned char)c;paint_bmp[pos++]=(unsigned char)(c>>8);paint_bmp[pos++]=(unsigned char)(c>>16);}
    return tam;
}

/* ---------- 7: Lixeira ---------- */
static FydLixeiraItem lix_itens[12];
static int lix_total=0,lix_sel=-1,lix_confirmar=0;
static char lix_msg[128]="Itens enviados aparecem aqui";
static void lix_atualizar(void){lix_total=fyd_lixeira_listar(lix_itens,12);
    if(lix_sel>=lix_total)lix_sel=lix_total-1;}

/* ---------- janelas ---------- */
FydelisApp app_conversor,app_asm_studio,app_cam,app_capture,app_monitor,app_imagem,app_paint,app_lixeira;
FydelisApp *fyd_apps_novos[8]={&app_conversor,&app_asm_studio,&app_cam,&app_capture,&app_monitor,&app_imagem,&app_paint,&app_lixeira};

static void desenhar_app(int idx){
    FydelisApp*a=fyd_apps_novos[idx]; if(!a->aberta)return;
    if(idx==0){ moldura(a,"Fydelis Conversor");
        linha(a,44,"Conversao de numeros (fyd_)",CIANO);
        char buf[96]; scpy(buf,"Decimal digitado: ",sizeof(buf));scat(buf,conv_entrada[0]?conv_entrada:"0",sizeof(buf));
        linha(a,78,buf,TXT);
        char bin[40],hex[16]; fyd_decimal_para_binario(conv_valor(),bin); fyd_decimal_para_hexa(conv_valor(),hex);
        scpy(buf,"Binario: ",sizeof(buf));scat(buf,bin,sizeof(buf)); linha(a,112,buf,VERDE);
        scpy(buf,"Hexa: 0x",sizeof(buf));scat(buf,hex,sizeof(buf)); linha(a,140,buf,VERDE);
        linha(a,186,"Digite numeros; Backspace apaga",SUAVE);
    }else if(idx==1){ moldura(a,"Fydelis ASM Studio");
        linha(a,44,"Editor Assembly leve (fyd_)",CIANO);
        gui_retangulo(a->x+14,a->y+72,a->w-28,34,0xFF090611);gui_borda(a->x+14,a->y+72,a->w-28,34,BORDA);
        gui_texto_limite(a->x+22,a->y+82,asm_codigo,TXT,a->w-44);
        botao(a,14,122,130,"Conferir"); botao(a,156,122,130,"Exemplo");
        linha(a,176,asm_msg,AMARELO);
        linha(a,210,"Depurador GDB/executar: fase userland",SUAVE);
    }else if(idx==2){ moldura(a,"FydelisCam");
        const FydUvcEstado*uv=fyd_uvc_estado();
        linha(a,44,"Camera USB/UVC (original C++/Qt)",CIANO);
        if(uv->streaming)gui_retangulo(a->x+a->w-92,a->y+6,12,12,VERMELHO);
        if(uv->streaming)gui_texto_limite(a->x+a->w-76,a->y+6,"CAM ON",VERMELHO,60);
        gui_retangulo(a->x+14,a->y+72,a->w-28,120,0xFF090611);gui_borda(a->x+14,a->y+72,a->w-28,120,BORDA);
        gui_texto_limite(a->x+26,a->y+120,
            uv->streaming?"Imagem real da camera":"Sem imagem (nada fingido)",
            uv->streaming?VERDE:SUAVE,a->w-52);
        char buf[160];
        scpy(buf,"Controlador: ",sizeof(buf));scat(buf,uv->tipo,sizeof(buf));
        scat(buf,"  portas: ",sizeof(buf));scat_num(buf,(uint32_t)uv->portas,sizeof(buf));
        scat(buf,"  conectadas: ",sizeof(buf));scat_num(buf,(uint32_t)uv->portas_conectadas,sizeof(buf));
        linha(a,204,buf,TXT);
        linha(a,228,uv->formatos[0]?uv->formatos:"Formatos: nenhum anunciado ainda",SUAVE);
        botao(a,14,254,150,"Procurar camera");
        botao(a,174,254,180,"Permitir e iniciar");
        botao(a,364,254,120,"Desligar");
        linha(a,296,cam_msg,AMARELO);
        linha(a,324,"So liga com sua permissao; nada grava sem acao sua",SUAVE);
    }else if(idx==3){ moldura(a,"FydelisCapture");
        linha(a,44,"Captura da tela real (framebuffer)",CIANO);
        if(cap_ok){ for(int y=0;y<68;y++)for(int x=0;x<120;x++)
            gui_retangulo(a->x+14+x*3,a->y+72+y*3,3,3,cap_thumb[y*120+x]);
        }else linha(a,110,"Clique Capturar tela",SUAVE);
        botao(a,14,292,180,"Capturar tela");
        linha(a,336,cap_ok?"Captura real feita. Salvar BMP: fase fs escrita":"Nenhuma captura ainda",VERDE);
    }else if(idx==4){ moldura(a,"Fydelis Monitor");
        linha(a,44,"Monitor de rede (original C/GTK)",CIANO);
        char buf[160];const char*v;
        v=rede_ler_ip();scpy(buf,"IP: ",sizeof(buf));scat(buf,(v&&v[0])?v:"aguardando DHCP",sizeof(buf));linha(a,78,buf,TXT);
        v=rede_ler_gateway();scpy(buf,"Gateway: ",sizeof(buf));scat(buf,(v&&v[0])?v:"-",sizeof(buf));linha(a,104,buf,TXT);
        v=rede_ler_dns();scpy(buf,"DNS: ",sizeof(buf));scat(buf,(v&&v[0])?v:"-",sizeof(buf));linha(a,130,buf,TXT);
        linha(a,156,fyd_internet_estado(),fyd_internet_ok()?VERDE:AMARELO);
        botao(a,14,190,150,"Atualizar");botao(a,174,190,180,"Testar internet");
        linha(a,236,mon_msg,SUAVE);
        linha(a,262,"Conexoes por processo: fase userland (sem /proc)",SUAVE);
    }else if(idx==5){ moldura(a,"Visualizador de Imagem");
        botao(a,14,40,70,"BMP");botao(a,92,40,70,"PNG");botao(a,170,40,70,"JPG");
        botao(a,248,40,110,"Arquivo /fyd");
        botao(a,366,40,110,"Zoom/Ajuste");
        if(img_w>0){
            int area_w=a->w-28,area_h=a->h-140;
            int escala=1;
            if(img_zoom==0){ escala=area_w/img_w; int e2=area_h/img_h; if(e2<escala)escala=e2; if(escala<1)escala=1; }
            else if(img_zoom==2)escala=2;
            int dw=img_w*escala; if(dw>area_w)dw=area_w;
            int dh=img_h*escala; if(dh>area_h)dh=area_h;
            for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
                int sx=x/escala, sy=y/escala; if(sx>=img_w)sx=img_w-1; if(sy>=img_h)sy=img_h-1;
                gui_retangulo(a->x+14+x,a->y+84+y,1,1,img_pixels[sy*320+sx]);}
        }else linha(a,120,"Nenhuma imagem aberta",SUAVE);
        linha(a,a->h-40,img_msg,VERDE);
    }else if(idx==6){ moldura(a,"Fydelis Paint");
        if(!paint_iniciado)paint_limpar();
        for(int i=0;i<7;i++){gui_retangulo(a->x+14+i*34,a->y+38,28,24,paint_cores[i]);
            if(paint_cor==paint_cores[i]&&!paint_borracha)gui_borda(a->x+14+i*34,a->y+38,28,24,0xFFFFFFFF);}
        botao(a,262,36,90,"Borracha");botao(a,360,36,80,"Balde");
        botao(a,448,36,80,"Limpar");
        botao(a,14,a->h-42,150,"Salvar BMP");botao(a,172,a->h-42,170,"Abrir amostra");
        gui_texto_limite(a->x+352,a->y+a->h-34,paint_msg,VERDE,a->w-366);
        int cw=a->w-28; if(cw>PAINT_W*2)cw=PAINT_W*2;
        int ch=a->h-124; if(ch>PAINT_H*2)ch=PAINT_H*2;
        for(int y=0;y<ch;y++)for(int x=0;x<cw;x++){
            int sx=x*PAINT_W/cw, sy=y*PAINT_H/ch;
            gui_retangulo(a->x+14+x,a->y+72+y,1,1,paint_canvas[sy*PAINT_W+sx]);}
    }else if(idx==7){ moldura(a,"Lixeira");
        linha(a,44,"Enviar nao apaga: da para restaurar",CIANO);
        if(!lix_total)linha(a,84,"Lixeira vazia",SUAVE);
        for(int i=0;i<lix_total;i++){
            int y=76+i*24;
            if(i==lix_sel)gui_retangulo(a->x+10,a->y+y-3,a->w-20,22,0xFF3B1D75);
            char buf[200];scpy(buf,lix_itens[i].nome,sizeof(buf));
            scat(buf,"  <-  ",sizeof(buf));scat(buf,lix_itens[i].origem,sizeof(buf));
            gui_texto_limite(a->x+14,a->y+y,buf,TXT,a->w-28);
        }
        botao(a,14,a->h-86,130,"Atualizar");
        botao(a,154,a->h-86,130,"Restaurar");
        botao(a,294,a->h-86,180,lix_confirmar?"Confirmar esvaziar":"Esvaziar lixeira");
        linha(a,a->h-44,lix_msg,AMARELO);
    }
}
static void clique_app(int idx,int rx,int ry){
    FydelisApp*a=fyd_apps_novos[idx];
    if(idx==1){
        if(clicou(rx,ry,14,122,130,28))asm_conferir();
        else if(clicou(rx,ry,156,122,130,28)){scpy(asm_codigo,"xor rax, rax",sizeof(asm_codigo));asm_conferir();}
    }else if(idx==2){
        if(clicou(rx,ry,14,254,150,28)){fyd_uvc_escanear();
            scpy(cam_msg,fyd_uvc_msg(),sizeof(cam_msg));}
        else if(clicou(rx,ry,174,254,180,28)){fyd_uvc_pedir_permissao();
            fyd_uvc_iniciar();scpy(cam_msg,fyd_uvc_msg(),sizeof(cam_msg));}
        else if(clicou(rx,ry,364,254,120,28)){fyd_uvc_parar("dono desligou a camera");
            scpy(cam_msg,"Camera desligada e permissao retirada",sizeof(cam_msg));}
    }else if(idx==3){
        if(clicou(rx,ry,14,292,180,28))cap_capturar();
    }else if(idx==4){
        if(clicou(rx,ry,14,190,150,28))
            scpy(mon_msg,"Atualizado: IP/gateway/DNS do DHCP real",sizeof(mon_msg));
        else if(clicou(rx,ry,174,190,180,28)){fyd_internet_testar();
            scpy(mon_msg,"Testando DNS + HTTP (example.com)...",sizeof(mon_msg));}
    }else if(idx==5){
        if(clicou(rx,ry,14,40,70,28))img_decodificar(fyd_amostra_bmp,(int)sizeof(fyd_amostra_bmp),"amostra.bmp");
        else if(clicou(rx,ry,92,40,70,28))img_decodificar(fyd_amostra_png,(int)sizeof(fyd_amostra_png),"amostra.png");
        else if(clicou(rx,ry,170,40,70,28))img_decodificar(fyd_amostra_jpg,(int)sizeof(fyd_amostra_jpg),"amostra.jpg");
        else if(clicou(rx,ry,248,40,110,28))img_abrir_arquivo();
        else if(clicou(rx,ry,366,40,110,28)){img_zoom=(img_zoom+1)%3;
            scpy(img_msg,img_zoom==0?"Ajuste a janela":(img_zoom==1?"Zoom 100%":"Zoom 200%"),sizeof(img_msg));}
    }else if(idx==6){
        int cw=a->w-28; if(cw>PAINT_W*2)cw=PAINT_W*2;
        int ch=a->h-124; if(ch>PAINT_H*2)ch=PAINT_H*2;
        if(ry>=38&&ry<62&&rx>=14&&rx<14+7*34){paint_cor=paint_cores[(rx-14)/34];paint_borracha=0;}
        else if(clicou(rx,ry,262,36,90,28))paint_borracha=1;
        else if(clicou(rx,ry,360,36,80,28))paint_preencher();
        else if(clicou(rx,ry,448,36,80,28))paint_limpar();
        else if(clicou(rx,ry,14,a->h-42,150,28)){
            int tam=paint_gerar_bmp();
            if(img_decodificar(paint_bmp,tam,"paint.bmp")==0)
                scpy(paint_msg,"BMP gerado e relido OK (gravar: fase fs)",sizeof(paint_msg));
        }
        else if(clicou(rx,ry,172,a->h-42,170,28)){
            if(img_decodificar(fyd_amostra_bmp,(int)sizeof(fyd_amostra_bmp),"amostra.bmp")==0){
                paint_limpar();
                for(int y=0;y<img_h&&y<PAINT_H;y++)for(int x=0;x<img_w&&x<PAINT_W;x++)
                    paint_canvas[y*PAINT_W+x]=img_pixels[y*320+x];
                scpy(paint_msg,"Amostra BMP aberta no Paint",sizeof(paint_msg));
            }
        }
        else if(rx>=14&&rx<14+cw&&ry>=72&&ry<72+ch)
            paint_pincel((rx-14)*PAINT_W/cw,(ry-72)*PAINT_H/ch);
    }else if(idx==7){
        if(ry>=73&&ry<73+lix_total*24)lix_sel=(ry-73)/24;
        else if(clicou(rx,ry,14,a->h-86,130,28)){lix_atualizar();lix_confirmar=0;
            scpy(lix_msg,"Lista atualizada",sizeof(lix_msg));}
        else if(clicou(rx,ry,154,a->h-86,130,28)){
            fyd_lixeira_restaurar(lix_sel,lix_msg,sizeof(lix_msg));lix_atualizar();}
        else if(clicou(rx,ry,294,a->h-86,180,28)){
            if(!lix_confirmar){lix_confirmar=1;
                scpy(lix_msg,"Esvaziar apaga DEFINITIVO. Clique Confirmar.",sizeof(lix_msg));}
            else{fyd_lixeira_esvaziar(lix_msg,sizeof(lix_msg));
                lix_confirmar=0;lix_atualizar();}}
    }
}
#define APP_FUNCS(N,I) \
    static void N##_abrir(void){fyd_apps_novos[I]->aberta=1;} \
    static void N##_desenhar(void){desenhar_app(I);} \
    static void N##_clique(int rx,int ry){clique_app(I,rx,ry);}
APP_FUNCS(conv,0) APP_FUNCS(asmst,1) APP_FUNCS(cam,2) APP_FUNCS(capt,3)
APP_FUNCS(mon,4) APP_FUNCS(imgv,5) APP_FUNCS(paint,6) APP_FUNCS(lix,7)
static void sem_tecla(char c){(void)c;}

FydelisApp app_conversor={"Fydelis Conversor",CAT_ACESSORIOS,0,120,90,460,260,conv_abrir,conv_desenhar,conv_clique,conv_tecla};
FydelisApp app_asm_studio={"Fydelis ASM Studio",CAT_SISTEMA,0,140,100,520,280,asmst_abrir,asmst_desenhar,asmst_clique,asm_tecla};
FydelisApp app_cam={"FydelisCam",CAT_MULTIMIDIA,0,160,90,520,360,cam_abrir,cam_desenhar,cam_clique,sem_tecla};
FydelisApp app_capture={"FydelisCapture",CAT_MULTIMIDIA,0,180,80,440,400,capt_abrir,capt_desenhar,capt_clique,sem_tecla};
FydelisApp app_monitor={"Fydelis Monitor",CAT_REDE,0,200,110,520,300,mon_abrir,mon_desenhar,mon_clique,sem_tecla};
FydelisApp app_imagem={"Visualizador de Imagem",CAT_MULTIMIDIA,0,110,70,560,420,imgv_abrir,imgv_desenhar,imgv_clique,sem_tecla};
FydelisApp app_paint={"Fydelis Paint",CAT_MULTIMIDIA,0,90,60,700,520,paint_abrir,paint_desenhar,paint_clique,sem_tecla};
static void lix_abrir2(void){app_lixeira.aberta=1;lix_atualizar();}
FydelisApp app_lixeira={"Lixeira",CAT_SISTEMA,0,220,120,560,420,lix_abrir2,lix_desenhar,lix_clique,sem_tecla};

/* arrastar pincel com botao segurado (chamado pelo desktop) */
void fyd_paint_arrastar(int mx,int my,int botao){
    if(!app_paint.aberta||!botao)return;
    int rx=mx-app_paint.x, ry=my-app_paint.y;
    int cw=app_paint.w-28; if(cw>PAINT_W*2)cw=PAINT_W*2;
    int ch=app_paint.h-124; if(ch>PAINT_H*2)ch=PAINT_H*2;
    if(rx>=14&&rx<14+cw&&ry>=72&&ry<72+ch)
        paint_pincel((rx-14)*PAINT_W/cw,(ry-72)*PAINT_H/ch);
}
