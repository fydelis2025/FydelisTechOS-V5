// png_kernel.c
#include "graphics/png_kernel.h"

// Se incluir lodepng.h no seu projeto, habilite:
// #define LODEPNG_NO_COMPILE_ALLOCATORS
// #define LODEPNG_NO_COMPILE_DISK
// #include "lodepng.h"

static const uint8_t PNG_SIG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };

int png_is_valid_signature(const uint8_t* data, size_t size) {
    if (!data || size < 8) return 0;
    for (int i = 0; i < 8; i++) {
        if (data[i] != PNG_SIG[i]) return 0;
    }
    return 1;
}

void png_free(PngDecoded* img) {
    if (!img) return;
    if (img->rgba) {
        fyd_kfree(img->rgba);
        img->rgba = 0;
    }
    img->width = 0;
    img->height = 0;
}

void png_blit_alpha(const PngDecoded* img, uint32_t* fb, int fb_w, int fb_h, int dst_x, int dst_y) {
    if (!img || !img->rgba || !fb) return;

    for (unsigned y = 0; y < img->height; y++) {
        int py = dst_y + (int)y;
        if (py < 0 || py >= fb_h) continue;

        for (unsigned x = 0; x < img->width; x++) {
            int px = dst_x + (int)x;
            if (px < 0 || px >= fb_w) continue;

            size_t idx = ((size_t)y * img->width + x) * 4u;
            uint32_t r = img->rgba[idx + 0];
            uint32_t g = img->rgba[idx + 1];
            uint32_t b = img->rgba[idx + 2];
            uint32_t a = img->rgba[idx + 3];

            if (a == 0) continue;

            size_t fb_pos = (size_t)py * (size_t)fb_w + (size_t)px;
            if (a == 255) {
                fb[fb_pos] = (r << 16) | (g << 8) | b;
            } else {
                uint32_t dst = fb[fb_pos];
                uint32_t dr = (dst >> 16) & 0xFFu;
                uint32_t dg = (dst >> 8) & 0xFFu;
                uint32_t db = dst & 0xFFu;

                uint32_t nr = (r * a + dr * (255u - a) + 127u) / 255u;
                uint32_t ng = (g * a + dg * (255u - a) + 127u) / 255u;
                uint32_t nb = (b * a + db * (255u - a) + 127u) / 255u;

                fb[fb_pos] = (nr << 16) | (ng << 8) | nb;
            }
        }
    }
}/* Decodificador PNG V5: IHDR 8-bit cinza/RGB/RGBA, sem entrelaçamento,
   DEFLATE stored/fixed/dynamic, filtros PNG e CRC por chunk. Limite
   1024x1024 e arena estática; imagem inválida retorna erro, nunca trava. */
static uint8_t fyd_png_arena[4u*1024u*1024u];
static uint8_t fyd_png_raw[4u*1024u*1024u+4096u];
static int fyd_png_usado=0;
void*fyd_kalloc(size_t n){if(fyd_png_usado||n>sizeof(fyd_png_arena))return 0;fyd_png_usado=1;return fyd_png_arena;}
void fyd_kfree(void*p){if(p==fyd_png_arena)fyd_png_usado=0;}
static uint32_t be32(const uint8_t*p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static uint32_t crc32_png(const uint8_t*p,size_t n){uint32_t c=0xFFFFFFFFu;for(size_t i=0;i<n;i++){c^=p[i];for(int k=0;k<8;k++)c=(c>>1)^(0xEDB88320u&(0u-(c&1u)));}return c^0xFFFFFFFFu;}
typedef struct{const uint8_t*d;size_t n,pos;uint32_t bitbuf;int bitcnt;}Infl;
static int bits(Infl*z,int need){while(z->bitcnt<need){if(z->pos>=z->n)return -1;z->bitbuf|=((uint32_t)z->d[z->pos++])<<z->bitcnt;z->bitcnt+=8;}int v=z->bitbuf&((1u<<need)-1u);z->bitbuf>>=need;z->bitcnt-=need;return v;}
typedef struct{uint16_t counts[16];uint16_t symbols[320];}Huff;
static int huff_build(Huff*h,const uint8_t*len,int n){for(int i=0;i<16;i++)h->counts[i]=0;for(int i=0;i<n;i++){if(len[i]>15)return -1;h->counts[len[i]]++;}h->counts[0]=0;uint16_t offs[16]={0};for(int i=1;i<16;i++)offs[i]=offs[i-1]+h->counts[i-1];for(int i=0;i<n;i++)if(len[i])h->symbols[offs[len[i]]++]=(uint16_t)i;return 0;}
static int huff_decode(Infl*z,const Huff*h){int code=0,first=0,index=0;for(int len=1;len<16;len++){int b=bits(z,1);if(b<0)return -1;code|=b;int count=h->counts[len];if(code-first<count)return h->symbols[index+(code-first)];index+=count;first=(first+count)<<1;code<<=1;}return -1;}
static int inflate_data(const uint8_t*d,size_t n,uint8_t*out,size_t outcap,size_t*outlen){
 Infl z={d,n,0,0,0};size_t op=0;static const uint16_t lenbase[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
 static const uint8_t lenextra[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
 static const uint16_t distbase[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
 static const uint8_t distextra[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
 int final=0;while(!final){final=bits(&z,1);int type=bits(&z,2);if(final<0||type<0||type==3)return -1;
  if(type==0){z.bitbuf=0;z.bitcnt=0;if(z.pos+4>z.n)return -1;unsigned len=z.d[z.pos]|(z.d[z.pos+1]<<8);unsigned nlen=z.d[z.pos+2]|(z.d[z.pos+3]<<8);z.pos+=4;if(len!=(nlen^0xFFFFu)||z.pos+len>z.n||op+len>outcap)return -1;for(unsigned i=0;i<len;i++)out[op++]=z.d[z.pos++];continue;}
  Huff lh,dh;uint8_t lens[320];
  if(type==1){for(int i=0;i<144;i++)lens[i]=8;for(int i=144;i<256;i++)lens[i]=9;for(int i=256;i<280;i++)lens[i]=7;for(int i=280;i<288;i++)lens[i]=8;if(huff_build(&lh,lens,288))return -1;for(int i=0;i<32;i++)lens[i]=5;if(huff_build(&dh,lens,32))return -1;}
  else{int hlit=bits(&z,5)+257,hdist=bits(&z,5)+1,hclen=bits(&z,4)+4;if(hlit>288||hdist>32)return -1;
   static const uint8_t order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};uint8_t clen[19]={0};
   for(int i=0;i<hclen;i++){int v=bits(&z,3);if(v<0)return -1;clen[order[i]]=(uint8_t)v;}
   Huff ch;if(huff_build(&ch,clen,19))return -1;int total=hlit+hdist;
   for(int i=0;i<total;){int sym=huff_decode(&z,&ch);if(sym<0)return -1;
    if(sym<16)lens[i++]=(uint8_t)sym;
    else if(sym==16){if(!i)return -1;int rep=3+bits(&z,2);uint8_t prev=lens[i-1];while(rep--){if(i>=total)return -1;lens[i++]=prev;}}
    else if(sym==17){int rep=3+bits(&z,3);while(rep--){if(i>=total)return -1;lens[i++]=0;}}
    else{int rep=11+bits(&z,7);while(rep--){if(i>=total)return -1;lens[i++]=0;}}}
   if(huff_build(&lh,lens,hlit)||huff_build(&dh,lens+hlit,hdist))return -1;}
  for(;;){int sym=huff_decode(&z,&lh);if(sym<0)return -1;if(sym<256){if(op>=outcap)return -1;out[op++]=(uint8_t)sym;}
   else if(sym==256)break;
   else{int idx=sym-257;if(idx>=29)return -1;int len=lenbase[idx];if(lenextra[idx]){int e=bits(&z,lenextra[idx]);if(e<0)return -1;len+=e;}
    int dsym=huff_decode(&z,&dh);if(dsym<0||dsym>=30)return -1;int dist=distbase[dsym];if(distextra[dsym]){int e=bits(&z,distextra[dsym]);if(e<0)return -1;dist+=e;}
    if((size_t)dist>op||op+(size_t)len>outcap)return -1;for(int i=0;i<len;i++){out[op]=out[op-dist];op++;}}}
 }
 *outlen=op;return 0;
}
int png_decode_rgba(const uint8_t*d,size_t n,PngDecoded*out){
 if(!d||!out||!png_is_valid_signature(d,n))return -1;out->width=out->height=0;out->rgba=0;
 size_t pos=8;uint32_t w=0,h=0;int bitdepth=0,colortype=-1,interlace=1;size_t idat_total=0;int seen_iend=0;
 static uint8_t idat[2u*1024u*1024u];
 while(pos+12<=n){uint32_t len=be32(d+pos);const uint8_t*type=d+pos+4;if(pos+12+(size_t)len>n)return -2;
  if(crc32_png(type,4+(size_t)len)!=be32(d+pos+8+len))return -3;
  if(type[0]=='I'&&type[1]=='H'&&type[2]=='D'&&type[3]=='R'){if(len!=13)return -4;w=be32(d+pos+8);h=be32(d+pos+12);bitdepth=d[pos+16];colortype=d[pos+17];interlace=d[pos+20];}
  else if(type[0]=='I'&&type[1]=='D'&&type[2]=='A'&&type[3]=='T'){if(idat_total+len>sizeof(idat))return -5;for(uint32_t i=0;i<len;i++)idat[idat_total+i]=d[pos+8+i];idat_total+=len;}
  else if(type[0]=='I'&&type[1]=='E'&&type[2]=='N'&&type[3]=='D'){seen_iend=1;break;}
  pos+=12+(size_t)len;
 }
 if(!seen_iend||!w||!h||w>1024||h>1024||bitdepth!=8||interlace!=0||!(colortype==0||colortype==2||colortype==6))return -6;
 if(idat_total<6)return -7; /* zlib header + adler */
 size_t rawlen=0;int ch=colortype==0?1:colortype==2?3:4;size_t stride=(size_t)w*ch;
 if((stride+1)*(size_t)h>sizeof(fyd_png_raw))return -8;
 if(inflate_data(idat+2,idat_total-6,fyd_png_raw,sizeof(fyd_png_raw),&rawlen)!=0)return -9;
 if(rawlen!=(stride+1)*(size_t)h)return -10;
 uint8_t*rgba=fyd_kalloc((size_t)w*h*4);if(!rgba)return -11;
 for(uint32_t y=0;y<h;y++){uint8_t filter=fyd_png_raw[y*(stride+1)];uint8_t*row=fyd_png_raw+y*(stride+1)+1;
  uint8_t*prev=y?fyd_png_raw+(y-1)*(stride+1)+1:0;
  for(size_t i=0;i<stride;i++){int a=i>=(size_t)ch?row[i-ch]:0,b=prev?prev[i]:0,c=(prev&&i>=(size_t)ch)?prev[i-ch]:0,v=row[i];
   if(filter==1)v+=a;else if(filter==2)v+=b;else if(filter==3)v+=(a+b)/2;
   else if(filter==4){int p=a+b-c,pa=p>a?p-a:a-p,pb=p>b?p-b:b-p,pc=p>c?p-c:c-p;v+=(pa<=pb&&pa<=pc)?a:(pb<=pc?b:c);}
   else if(filter!=0){fyd_kfree(rgba);return -12;}
   row[i]=(uint8_t)v;}
  for(uint32_t x=0;x<w;x++){uint8_t*s=row+(size_t)x*ch;uint8_t*t=rgba+((size_t)y*w+x)*4;
   if(ch==1){t[0]=t[1]=t[2]=s[0];t[3]=255;}else{t[0]=s[0];t[1]=s[1];t[2]=s[2];t[3]=ch==4?s[3]:255;}}
 }
 out->width=w;out->height=h;out->rgba=rgba;return 0;
}
