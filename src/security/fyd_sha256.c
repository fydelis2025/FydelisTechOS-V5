/* SHA-256/HMAC/PBKDF2 freestanding V5. Substitui caminho Assembly que
   corrompia contexto (buflen sobre buffer e W além do ctx declarado).
   Autor: Adiel Santos Fontes. */
#include <stdint.h>
#include <stddef.h>
#include "security/fycrypto.h"
typedef struct{uint32_t h[8];uint64_t bits;uint32_t buflen;uint8_t buf[64];}Ctx;
_Static_assert(sizeof(Ctx)<=sizeof(SHA256_CTX),"ctx sha");
static const uint32_t K[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static uint32_t rr(uint32_t x,int n){return (x>>n)|(x<<(32-n));}
static void compress(Ctx*c,const uint8_t*p){uint32_t w[64];for(int i=0;i<16;i++)w[i]=((uint32_t)p[i*4]<<24)|((uint32_t)p[i*4+1]<<16)|((uint32_t)p[i*4+2]<<8)|p[i*4+3];
 for(int i=16;i<64;i++){uint32_t s0=rr(w[i-15],7)^rr(w[i-15],18)^(w[i-15]>>3);uint32_t s1=rr(w[i-2],17)^rr(w[i-2],19)^(w[i-2]>>10);w[i]=w[i-16]+s0+w[i-7]+s1;}
 uint32_t a=c->h[0],b=c->h[1],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7],cc=c->h[2];
 for(int i=0;i<64;i++){uint32_t S1=rr(e,6)^rr(e,11)^rr(e,25);uint32_t ch=(e&f)^(~e&g);uint32_t t1=h+S1+ch+K[i]+w[i];uint32_t S0=rr(a,2)^rr(a,13)^rr(a,22);uint32_t maj=(a&b)^(a&cc)^(b&cc);uint32_t t2=S0+maj;h=g;g=f;f=e;e=d+t1;d=cc;cc=b;b=a;a=t1+t2;}
 c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;}
void sha256_inicia(SHA256_CTX*ctx){Ctx*c=(Ctx*)ctx;uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};for(int i=0;i<8;i++)c->h[i]=h[i];c->bits=0;c->buflen=0;}
void sha256_adiciona(SHA256_CTX*ctx,const void*dados,size_t tam){Ctx*c=(Ctx*)ctx;const uint8_t*p=dados;if(!p)return;c->bits+=(uint64_t)tam*8;while(tam){size_t take=64-c->buflen;if(take>tam)take=tam;for(size_t i=0;i<take;i++)c->buf[c->buflen+i]=p[i];c->buflen+=take;p+=take;tam-=take;if(c->buflen==64){compress(c,c->buf);c->buflen=0;}}}
void sha256_finaliza(SHA256_CTX*ctx,uint8_t out[32]){Ctx*c=(Ctx*)ctx;uint64_t bits=c->bits;c->buf[c->buflen++]=0x80;if(c->buflen>56){while(c->buflen<64)c->buf[c->buflen++]=0;compress(c,c->buf);c->buflen=0;}while(c->buflen<56)c->buf[c->buflen++]=0;for(int i=7;i>=0;i--)c->buf[c->buflen++]=(uint8_t)(bits>>(i*8));compress(c,c->buf);for(int i=0;i<8;i++){out[i*4]=c->h[i]>>24;out[i*4+1]=c->h[i]>>16;out[i*4+2]=c->h[i]>>8;out[i*4+3]=c->h[i];}}
void sha256(void*out,const void*dados,size_t tam){SHA256_CTX c;sha256_inicia(&c);sha256_adiciona(&c,dados,tam);sha256_finaliza(&c,out);}
typedef struct{SHA256_CTX inner;uint8_t opad[64];}HCtx;
_Static_assert(sizeof(HCtx)<=sizeof(HMAC_SHA256_CTX),"ctx hmac");
void hmac_sha256_inicia(HMAC_SHA256_CTX*ctx,const void*chave,size_t tam){HCtx*h=(HCtx*)ctx;uint8_t k[64]={0};if(tam>64)sha256(k,chave,tam);else{const uint8_t*p=chave;for(size_t i=0;i<tam;i++)k[i]=p[i];}uint8_t ipad[64];for(int i=0;i<64;i++){ipad[i]=k[i]^0x36;h->opad[i]=k[i]^0x5c;}sha256_inicia(&h->inner);sha256_adiciona(&h->inner,ipad,64);}
void hmac_sha256_adiciona(HMAC_SHA256_CTX*ctx,const void*d,size_t n){sha256_adiciona(&((HCtx*)ctx)->inner,d,n);}
void hmac_sha256_finaliza(HMAC_SHA256_CTX*ctx,uint8_t out[32]){HCtx*h=(HCtx*)ctx;uint8_t inner[32];sha256_finaliza(&h->inner,inner);SHA256_CTX c;sha256_inicia(&c);sha256_adiciona(&c,h->opad,64);sha256_adiciona(&c,inner,32);sha256_finaliza(&c,out);}
void hmac_sha256(uint8_t out[32],const void*chave,size_t tc,const void*d,size_t n){HMAC_SHA256_CTX h;hmac_sha256_inicia(&h,chave,tc);hmac_sha256_adiciona(&h,d,n);hmac_sha256_finaliza(&h,out);}
void pbkdf2_sha256(uint8_t*dk,const void*senha,size_t ts,const void*sal,size_t tsa,uint64_t iter,size_t dklen){
 uint32_t bloco=1;while(dklen){HMAC_SHA256_CTX h;hmac_sha256_inicia(&h,senha,ts);hmac_sha256_adiciona(&h,sal,tsa);uint8_t be[4]={(uint8_t)(bloco>>24),(uint8_t)(bloco>>16),(uint8_t)(bloco>>8),(uint8_t)bloco};hmac_sha256_adiciona(&h,be,4);uint8_t u[32],t[32];hmac_sha256_finaliza(&h,u);for(int i=0;i<32;i++)t[i]=u[i];
  for(uint64_t i=1;i<iter;i++){hmac_sha256(u,senha,ts,u,32);for(int j=0;j<32;j++)t[j]^=u[j];}
  size_t take=dklen<32?dklen:32;for(size_t i=0;i<take;i++)dk[i]=t[i];dk+=take;dklen-=take;bloco++;}
}
