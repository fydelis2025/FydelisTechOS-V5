/* Cliente TLS 1.3 do FydelisTechOS (fyd_).
   TLS_AES_128_GCM_SHA256 + X25519 + SNI + X.509 de verdade.
   Autor: Adiel Santos Fontes. */
#include "core/fyd_tls.h"
#include "security/fycrypto.h"
#include "fyd_raizes.h"

/* ---------------- utilidades ---------------- */
static size_t fln(const char *s){size_t n=0;while(s&&s[n])n++;return n;}
static void fcp(char*d,const char*s,size_t m){size_t i=0;while(s&&s[i]&&i+1<m){d[i]=s[i];i++;}if(m)d[i]=0;}
static void fcat(char*d,size_t m,const char*s){size_t p=fln(d);fcp(d+p,s,m-p);}
static int feq(const uint8_t*a,const uint8_t*b,int n){uint8_t d=0;for(int i=0;i<n;i++)d|=(uint8_t)(a[i]^b[i]);return d==0;}
static void fzero(void*p,size_t n){volatile uint8_t*q=(volatile uint8_t*)p;while(n--)*q++=0;}
static void fmemcpy(void*d,const void*s,size_t n){uint8_t*dd=d;const uint8_t*ss=s;for(size_t i=0;i<n;i++)dd[i]=ss[i];}
static uint16_t rd16(const uint8_t*p){return (uint16_t)((p[0]<<8)|p[1]);}
static uint32_t rd24(const uint8_t*p){return ((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];}

/* ---------------- SHA-384 (nucleo SHA-512) ---------------- */
typedef struct{uint64_t h[8];uint64_t bits;int buflen;uint8_t buf[128];}Sha512Ctx;
static const uint64_t K512[80]={
0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL};
static uint64_t rr64(uint64_t x,int n){return (x>>n)|(x<<(64-n));}
static void sha512_compress(Sha512Ctx*c,const uint8_t*p){
 uint64_t w[80];
 for(int i=0;i<16;i++){uint64_t v=0;for(int j=0;j<8;j++)v=(v<<8)|p[i*8+j];w[i]=v;}
 for(int i=16;i<80;i++){uint64_t s0=rr64(w[i-15],1)^rr64(w[i-15],8)^(w[i-15]>>7);
  uint64_t s1=rr64(w[i-2],19)^rr64(w[i-2],61)^(w[i-2]>>6);
  w[i]=w[i-16]+s0+w[i-7]+s1;}
 uint64_t a=c->h[0],b=c->h[1],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7],cc=c->h[2];
 for(int i=0;i<80;i++){
  uint64_t S1=rr64(e,14)^rr64(e,18)^rr64(e,41);
  uint64_t ch=(e&f)^(~e&g);
  uint64_t t1=h+S1+ch+K512[i]+w[i];
  uint64_t S0=rr64(a,28)^rr64(a,34)^rr64(a,39);
  uint64_t maj=(a&b)^(a&cc)^(b&cc);
  uint64_t t2=S0+maj;
  h=g;g=f;f=e;e=d+t1;d=cc;cc=b;b=a;a=t1+t2;}
 c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;}
static void sha384_init(Sha512Ctx*c){
 static const uint64_t h0[8]={0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,
 0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,0x67332667ffc00b31ULL,
 0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL};
 for(int i=0;i<8;i++)c->h[i]=h0[i];c->bits=0;c->buflen=0;}
static void sha512_add(Sha512Ctx*c,const void*dados,size_t tam){
 const uint8_t*p=dados;if(!p)return;c->bits+=(uint64_t)tam*8;
 while(tam){size_t take=128-(size_t)c->buflen;if(take>tam)take=tam;
  for(size_t i=0;i<take;i++)c->buf[c->buflen+i]=p[i];
  c->buflen+=(int)take;p+=take;tam-=take;
  if(c->buflen==128){sha512_compress(c,c->buf);c->buflen=0;}}}
static void sha384_final(Sha512Ctx*c,uint8_t out[48]){
 uint64_t bits=c->bits;
 c->buf[c->buflen++]=0x80;
 if(c->buflen>112){while(c->buflen<128)c->buf[c->buflen++]=0;sha512_compress(c,c->buf);c->buflen=0;}
 while(c->buflen<112)c->buf[c->buflen++]=0;
 for(int i=7;i>=0;i--)c->buf[c->buflen++]=0; /* parte alta do tamanho */
 for(int i=7;i>=0;i--)c->buf[c->buflen++]=(uint8_t)(bits>>(i*8));
 sha512_compress(c,c->buf);
 for(int i=0;i<6;i++)for(int j=0;j<8;j++)out[i*8+j]=(uint8_t)(c->h[i]>>(56-j*8));}
static void fyd_sha384(uint8_t out[48],const void*d,size_t n){
 Sha512Ctx c;sha384_init(&c);sha512_add(&c,d,n);sha384_final(&c,out);}

/* hash generico p/ assinaturas: 256 ou 384 */
static void hash_alg(int bits,uint8_t*out,const void*d,size_t n){
 if(bits==384)fyd_sha384(out,d,n);else sha256(out,d,n);}

/* ---------------- HKDF-SHA256 / TLS 1.3 key schedule ---------------- */
static void hkdf_extract(const uint8_t*salt,int salt_len,const uint8_t*ikm,int ikm_len,uint8_t out[32]){
 static const uint8_t zeros[32]={0};
 hmac_sha256(out,salt?salt:zeros,salt?(size_t)salt_len:32,ikm,(size_t)ikm_len);}
static void hkdf_expand(const uint8_t*prk,const uint8_t*info,int info_len,uint8_t*out,int out_len){
 uint8_t t[32];int feito=0;uint8_t contador=1;
 while(feito<out_len){
  HMAC_SHA256_CTX h;hmac_sha256_inicia(&h,prk,32);
  if(feito)hmac_sha256_adiciona(&h,t,32);
  hmac_sha256_adiciona(&h,info,(size_t)info_len);
  hmac_sha256_adiciona(&h,&contador,1);
  hmac_sha256_finaliza(&h,t);
  int take=out_len-feito;if(take>32)take=32;
  fmemcpy(out+feito,t,(size_t)take);feito+=take;contador++;}
 fzero(t,sizeof(t));}
static void hkdf_expand_label(const uint8_t*secret,const char*rotulo,
 const uint8_t*contexto,int contexto_len,uint8_t*out,int out_len){
 uint8_t info[64];int p=0;
 info[p++]=(uint8_t)(out_len>>8);info[p++]=(uint8_t)out_len;
 const char*prefixo="tls13 ";
 int rl=(int)(fln(prefixo)+fln(rotulo));
 info[p++]=(uint8_t)rl;
 for(int i=0;prefixo[i];i++)info[p++]=(uint8_t)prefixo[i];
 for(int i=0;rotulo[i];i++)info[p++]=(uint8_t)rotulo[i];
 info[p++]=(uint8_t)contexto_len;
 for(int i=0;i<contexto_len;i++)info[p++]=(uint8_t)contexto[i];
 hkdf_expand(secret,info,p,out,out_len);}
static void derive_secret(const uint8_t*secret,const char*rotulo,
 const uint8_t*transcript_hash,uint8_t out[32]){
 hkdf_expand_label(secret,rotulo,transcript_hash,32,out,32);}

/* ---------------- AES-128 + GCM ---------------- */
static const uint8_t AES_SBOX[256]={
0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};
static uint8_t xtime(uint8_t x){return (uint8_t)((x<<1)^((x&0x80)?0x1b:0));}
typedef struct{uint8_t rk[176];}Aes128;
static void aes128_chave(Aes128*a,const uint8_t chave[16]){
 fmemcpy(a->rk,chave,16);
 static const uint8_t rcon[10]={1,2,4,8,16,32,64,128,27,54};
 for(int i=4;i<44;i++){
  uint8_t t[4];fmemcpy(t,a->rk+(i-1)*4,4);
  if(i%4==0){uint8_t x=t[0];t[0]=(uint8_t)(AES_SBOX[t[1]]^rcon[i/4-1]);
   t[1]=AES_SBOX[t[2]];t[2]=AES_SBOX[t[3]];t[3]=AES_SBOX[x];}
  for(int j=0;j<4;j++)a->rk[i*4+j]=(uint8_t)(a->rk[(i-4)*4+j]^t[j]);}}
static void aes128_bloco(const Aes128*a,const uint8_t in[16],uint8_t out[16]){
 uint8_t s[16];
 for(int i=0;i<16;i++)s[i]=(uint8_t)(in[i]^a->rk[i]);
 for(int rodada=1;rodada<10;rodada++){
  uint8_t t[16];
  for(int i=0;i<16;i++)t[i]=AES_SBOX[s[i]];
  /* ShiftRows: estado coluna-major s[col*4+linha] */
  for(int l=0;l<4;l++)for(int c=0;c<4;c++)
   s[c*4+l]=t[((c+l)%4)*4+l];
  for(int c=0;c<4;c++){
   uint8_t*x=s+c*4;
   uint8_t x0=x[0],x1=x[1],x2=x[2],x3=x[3];
   x[0]=(uint8_t)(xtime(x0)^(xtime(x1)^x1)^x2^x3);
   x[1]=(uint8_t)(x0^xtime(x1)^(xtime(x2)^x2)^x3);
   x[2]=(uint8_t)(x0^x1^xtime(x2)^(xtime(x3)^x3));
   x[3]=(uint8_t)((xtime(x0)^x0)^x1^x2^xtime(x3));}
  for(int i=0;i<16;i++)s[i]^=a->rk[rodada*16+i];}
 uint8_t t[16];
 for(int i=0;i<16;i++)t[i]=AES_SBOX[s[i]];
 for(int l=0;l<4;l++)for(int c=0;c<4;c++)
  s[c*4+l]=t[((c+l)%4)*4+l];
 for(int i=0;i<16;i++)out[i]=(uint8_t)(s[i]^a->rk[160+i]);}
/* GHASH: multiplicacao em GF(2^128) */
static void ghash_mul(uint8_t x[16],const uint8_t h[16]){
 uint8_t z[16]={0},v[16];fmemcpy(v,h,16);
 for(int i=0;i<16;i++)for(int bit=7;bit>=0;bit--){
  if((x[i]>>bit)&1)for(int j=0;j<16;j++)z[j]^=v[j];
  uint8_t lsb=(uint8_t)(v[15]&1);
  for(int j=15;j>0;j--)v[j]=(uint8_t)((v[j]>>1)|(v[j-1]<<7));
  v[0]>>=1;
  if(lsb)v[0]^=0xe1;}
 fmemcpy(x,z,16);}
static void ghash(const uint8_t h[16],const uint8_t*aad,int aad_len,
 const uint8_t*ct,int ct_len,uint8_t tag[16]){
 uint8_t y[16]={0};
 const uint8_t*partes[2]={aad,ct};int lens[2]={aad_len,ct_len};
 for(int parte=0;parte<2;parte++){
  int p=0;
  while(p<lens[parte]){
   int take=lens[parte]-p;if(take>16)take=16;
   for(int i=0;i<take;i++)y[i]^=partes[parte][p+i];
   ghash_mul(y,h);p+=take;}}
 uint8_t bloco[16]={0};
 uint64_t ab=(uint64_t)aad_len*8,cb=(uint64_t)ct_len*8;
 for(int i=0;i<8;i++){bloco[i]=(uint8_t)(ab>>(56-i*8));bloco[8+i]=(uint8_t)(cb>>(56-i*8));}
 for(int i=0;i<16;i++)y[i]^=bloco[i];
 ghash_mul(y,h);
 fmemcpy(tag,y,16);}
/* GCM: cifrando=1 cifra e gera tag; cifrando=0 decifra e gera tag
   esperada (chamador compara com a tag recebida). */
static void aes128_gcm(const uint8_t chave[16],const uint8_t nonce[12],
 const uint8_t*aad,int aad_len,const uint8_t*entrada,int len,
 uint8_t*saida,uint8_t tag[16],int cifrando){
 Aes128 a;aes128_chave(&a,chave);
 uint8_t h[16]={0};aes128_bloco(&a,h,h);
 uint8_t j0[16];fmemcpy(j0,nonce,12);j0[12]=0;j0[13]=0;j0[14]=0;j0[15]=1;
 uint8_t contador[16];fmemcpy(contador,j0,16);
 int p=0;
 while(p<len){
  /* inc32 */
  uint32_t c=((uint32_t)contador[12]<<24)|((uint32_t)contador[13]<<16)|
             ((uint32_t)contador[14]<<8)|contador[15];
  c++;
  contador[12]=(uint8_t)(c>>24);contador[13]=(uint8_t)(c>>16);
  contador[14]=(uint8_t)(c>>8);contador[15]=(uint8_t)c;
  uint8_t fluxo[16];aes128_bloco(&a,contador,fluxo);
  int take=len-p;if(take>16)take=16;
  for(int i=0;i<take;i++)saida[p+i]=(uint8_t)(entrada[p+i]^fluxo[i]);
  p+=take;}
 uint8_t s[16];
 ghash(h,aad,aad_len,cifrando?saida:entrada,len,s);
 uint8_t ej0[16];aes128_bloco(&a,j0,ej0);
 for(int i=0;i<16;i++)tag[i]=(uint8_t)(s[i]^ej0[i]);
 fzero(&a,sizeof(a));fzero(s,sizeof(s));}

/* ---------------- X25519 (RFC 7748, campo 2^255-19) ---------------- */
/* Limbs de 51 bits x5, multiplicacao 64x64->128 (instrucao unica). */
typedef uint64_t fe[5];
#define M51 ((1ULL<<51)-1)
static void fe_carry(fe h){
 for(int i=0;i<4;i++){uint64_t c=h[i]>>51;h[i]&=M51;h[i+1]+=c;}
 uint64_t c=h[4]>>51;h[4]&=M51;h[0]+=c*19;
 c=h[0]>>51;h[0]&=M51;h[1]+=c;}
static void fe_add(fe out,const fe a,const fe b){for(int i=0;i<5;i++)out[i]=a[i]+b[i];}
static void fe_sub(fe out,const fe a,const fe b){
 /* soma 2p para nao ficar negativo: 2p em limbs 51 */
 static const uint64_t dois_p[5]={0xFFFFFFFFFFFDAULL,0xFFFFFFFFFFFFEULL,
  0xFFFFFFFFFFFFEULL,0xFFFFFFFFFFFFEULL,0xFFFFFFFFFFFFEULL};
 for(int i=0;i<5;i++)out[i]=a[i]+dois_p[i]-b[i];fe_carry(out);}
static void fe_mul(fe out,const fe a,const fe b){
 __uint128_t s[5]={0,0,0,0,0};
 for(int i=0;i<5;i++)for(int j=0;j<5;j++){
  __uint128_t prod=(__uint128_t)a[i]*b[j];
  if(i+j<5)s[i+j]+=prod;else s[i+j-5]+=prod*19;}
 fe r;
 __uint128_t extra=0;
 for(int i=0;i<5;i++){r[i]=(uint64_t)s[i]&M51;
  if(i<4)s[i+1]+=s[i]>>51;else extra=(s[i]>>51)*19;}
 r[0]+=(uint64_t)extra;
 fe_carry(r);
 fe_carry(r);fe_carry(r);
 for(int i=0;i<5;i++)out[i]=r[i];}
static void fe_sq(fe out,const fe a){fe_mul(out,a,a);}
static void fe_cswap(fe a,fe b,int swap){
 uint64_t mask=(uint64_t)(-(int64_t)swap);
 for(int i=0;i<5;i++){uint64_t d=mask&(a[i]^b[i]);a[i]^=d;b[i]^=d;}}
static void fe_invert(fe out,const fe a){
 /* a^(p-2), p-2 = 2^255-21: cadeia de quadrados/multiplicacoes */
 fe r;for(int i=0;i<5;i++)r[i]=0;r[0]=1;
 fe base;for(int i=0;i<5;i++)base[i]=a[i];
 /* expoente bits: processa de cima (254) para baixo */
 for(int bit=254;bit>=0;bit--){
  fe_sq(r,r);
  int b;
  if(bit>=5)b=1;                       /* bits 254..5 todos 1 */
  else b=(int)((0xFFFFFFEBULL>>bit)&1ULL); /* ...11101011 */
  if(b){fe t;fe_mul(t,r,base);for(int i=0;i<5;i++)r[i]=t[i];}}
 for(int i=0;i<5;i++)out[i]=r[i];}
static void fe_from_bytes(fe h,const uint8_t s[32]){
 uint64_t t[4];
 for(int i=0;i<4;i++){uint64_t v=0;for(int j=7;j>=0;j--)v=(v<<8)|s[i*8+j];t[i]=v;}
 h[0]=t[0]&M51;
 h[1]=((t[0]>>51)|(t[1]<<13))&M51;
 h[2]=((t[1]>>38)|(t[2]<<26))&M51;
 h[3]=((t[2]>>25)|(t[3]<<39))&M51;
 h[4]=(t[3]>>12)&M51;}
static void fe_to_bytes(uint8_t s[32],fe h){
 fe_carry(h);fe_carry(h);fe_carry(h);
 /* subtrai p se >= p: calcula h-p e escolhe */
 static const uint64_t p[5]={0x7FFFFFFFFFFEDULL,0x7FFFFFFFFFFFFULL,
  0x7FFFFFFFFFFFFULL,0x7FFFFFFFFFFFFULL,0x7FFFFFFFFFFFFULL};
 fe q;int64_t empresta=0;
 for(int i=0;i<5;i++){
  int64_t d=(int64_t)h[i]-(int64_t)p[i]-empresta;
  if(d<0){d+=(int64_t)1<<51;empresta=1;}else empresta=0;
  q[i]=(uint64_t)d;}
 /* empresta=1 => h<p, mantem h; senao usa q */
 fe_cswap(h,q,empresta^1);
 uint64_t t[4];
 t[0]=h[0]|(h[1]<<51);
 t[1]=(h[1]>>13)|(h[2]<<38);
 t[2]=(h[2]>>26)|(h[3]<<25);
 t[3]=(h[3]>>39)|(h[4]<<12);
 for(int i=0;i<4;i++)for(int j=0;j<8;j++)s[i*8+j]=(uint8_t)(t[i]>>(j*8));}
static void x25519(uint8_t out[32],const uint8_t escalar[32],const uint8_t u_bytes[32]){
 uint8_t k[32];fmemcpy(k,escalar,32);
 k[0]&=248;k[31]&=127;k[31]|=64;
 fe x1;fe_from_bytes(x1,u_bytes);
 fe x2={1,0,0,0,0},z2={0,0,0,0,0},x3,z3={1,0,0,0,0};
 for(int i=0;i<5;i++)x3[i]=x1[i];
 int swap=0;
 for(int bit=254;bit>=0;bit--){
  int kt=(k[bit/8]>>(bit%8))&1;
  swap^=kt;
  fe_cswap(x2,x3,swap);fe_cswap(z2,z3,swap);
  swap=kt;
  fe A,B,C,D,E,AA,BB,DA,CB;
  fe_add(A,x2,z2);fe_sq(AA,A);
  fe_sub(B,x2,z2);fe_sq(BB,B);
  fe_sub(E,AA,BB);
  fe_add(C,x3,z3);fe_sub(D,x3,z3);
  fe_mul(DA,D,A);fe_mul(CB,C,B);
  fe_add(x3,DA,CB);fe_sq(x3,x3);
  fe_sub(z3,DA,CB);fe_sq(z3,z3);fe_mul(z3,z3,x1);
  fe_mul(x2,AA,BB);
  fe_mul(z2,E,AA); /* z2 = E*(AA + a24*E), a24=121665 */
  {fe t;__uint128_t carry=0;
   for(int i=0;i<5;i++){__uint128_t cur=(__uint128_t)E[i]*121665ULL+carry;
    t[i]=(uint64_t)cur&M51;carry=cur>>51;}
   t[0]+=(uint64_t)carry*19;fe_carry(t);fe_carry(t);
   fe_add(t,t,AA);fe_mul(z2,E,t);}
 }
 fe_cswap(x2,x3,swap);fe_cswap(z2,z3,swap);
 fe zi;fe_invert(zi,z2);
 fe r;fe_mul(r,x2,zi);
 fe_to_bytes(out,r);
 fzero(k,sizeof(k));}
static const uint8_t X25519_BASE[32]={9};

/* ---------------- bignum generico (limbs 32 bits) ---------------- */
#define BN_MAX 128 /* 4096 bits */
typedef struct{uint32_t w[BN_MAX];int n;}Bn; /* little-endian, n limbs usados */
static void bn_zero(Bn*a){for(int i=0;i<BN_MAX;i++)a->w[i]=0;a->n=1;}
static void bn_norm(Bn*a){while(a->n>1&&a->w[a->n-1]==0)a->n--;}
static int bn_cmp(const Bn*a,const Bn*b){
 int na=a->n,nb=b->n;
 while(na>1&&a->w[na-1]==0)na--;
 while(nb>1&&b->w[nb-1]==0)nb--;
 if(na!=nb)return na>nb?1:-1;
 for(int i=na-1;i>=0;i--)if(a->w[i]!=b->w[i])return a->w[i]>b->w[i]?1:-1;
 return 0;}
static int bn_is_zero(const Bn*a){for(int i=0;i<a->n;i++)if(a->w[i])return 0;return 1;}
static void bn_from_bytes(Bn*a,const uint8_t*p,int len){
 bn_zero(a);
 for(int i=0;i<len;i++){
  int bitpos=(len-1-i)*8;
  int limb=bitpos/32,desl=bitpos%32;
  if(limb>=BN_MAX)continue;
  a->w[limb]|=(uint32_t)p[i]<<desl;
  if(desl&&limb+1<BN_MAX)a->w[limb+1]|=(uint32_t)p[i]>>(32-desl);}
 a->n=BN_MAX;bn_norm(a);}
static int bn_bitlen(const Bn*a){
 int n=a->n;while(n>1&&a->w[n-1]==0)n--;
 uint32_t topo=a->w[n-1];int bits=(n-1)*32;
 while(topo){bits++;topo>>=1;}
 return bits;}
static int bn_bit(const Bn*a,int bit){
 int limb=bit/32;if(limb>=a->n)return 0;
 return (int)((a->w[limb]>>(bit%32))&1);}
static void bn_sub(Bn*r,const Bn*a,const Bn*b){ /* a>=b */
 uint64_t empresta=0;
 for(int i=0;i<BN_MAX;i++){
  uint64_t av=i<a->n?a->w[i]:0,bv=i<b->n?b->w[i]:0;
  uint64_t d=av-bv-empresta;
  r->w[i]=(uint32_t)d;
  empresta=(d>>63)&1;}
 r->n=BN_MAX;bn_norm(r);}
static void bn_add(Bn*r,const Bn*a,const Bn*b){
 uint64_t carry=0;
 for(int i=0;i<BN_MAX;i++){
  uint64_t s=(uint64_t)(i<a->n?a->w[i]:0)+(i<b->n?b->w[i]:0)+carry;
  r->w[i]=(uint32_t)s;carry=s>>32;}
 r->n=BN_MAX;bn_norm(r);}
/* resto de a modulo m (divisao binaria, simples e suficiente) */
static void bn_mod(Bn*r,const Bn*a,const Bn*m){
 Bn resto;bn_zero(&resto);
 int bits=bn_bitlen(a);
 for(int i=bits-1;i>=0;i--){
  /* resto <<= 1; resto |= bit i de a */
  uint32_t carry=0;
  for(int j=0;j<BN_MAX;j++){
   uint32_t novo=(resto.w[j]<<1)|carry;
   carry=resto.w[j]>>31;resto.w[j]=novo;}
  resto.w[0]|=(uint32_t)bn_bit(a,i);
  resto.n=BN_MAX;bn_norm(&resto);
  if(bn_cmp(&resto,m)>=0){Bn t;bn_sub(&t,&resto,m);resto=t;}}
 *r=resto;bn_norm(r);}
static void bn_mulmod(Bn*r,const Bn*a,const Bn*b,const Bn*m){
 /* produto completo depois modulo */
 static uint32_t prod[BN_MAX*2];
 for(int i=0;i<BN_MAX*2;i++)prod[i]=0;
 for(int i=0;i<a->n;i++){
  uint64_t carry=0;
  for(int j=0;j<b->n&&i+j<BN_MAX*2;j++){
   uint64_t cur=prod[i+j]+(uint64_t)a->w[i]*b->w[j]+carry;
   prod[i+j]=(uint32_t)cur;carry=cur>>32;}
  int k=i+b->n;
  while(carry&&k<BN_MAX*2){
   uint64_t cur=(uint64_t)prod[k]+carry;
   prod[k]=(uint32_t)cur;carry=cur>>32;k++;}}
 /* reduz prod (ate 8192 bits) modulo m, bit a bit */
 Bn resto;bn_zero(&resto);
 int bits=BN_MAX*64;
 while(bits>0&&((prod[(bits-1)/32]>>((bits-1)%32))&1)==0)bits--;
 for(int i=bits-1;i>=0;i--){
  uint32_t carry=0;
  for(int j=0;j<BN_MAX;j++){
   uint32_t novo=(resto.w[j]<<1)|carry;
   carry=resto.w[j]>>31;resto.w[j]=novo;}
  resto.w[0]|=(prod[i/32]>>(i%32))&1;
  resto.n=BN_MAX;bn_norm(&resto);
  if(bn_cmp(&resto,m)>=0){Bn t;bn_sub(&t,&resto,m);resto=t;}}
 *r=resto;bn_norm(r);}
static void bn_powmod(Bn*r,const Bn*base,const Bn*exp,const Bn*m){
 Bn resultado;bn_zero(&resultado);resultado.w[0]=1;
 Bn b;bn_mod(&b,base,m);
 int bits=bn_bitlen(exp);
 for(int i=bits-1;i>=0;i--){
  Bn t;bn_mulmod(&t,&resultado,&resultado,m);resultado=t;
  if(bn_bit(exp,i)){bn_mulmod(&t,&resultado,&b,m);resultado=t;}}
 *r=resultado;}
static void bn_to_bytes(const Bn*a,uint8_t*out,int len){
 for(int i=0;i<len;i++){
  int bitpos=(len-1-i)*8;
  int limb=bitpos/32,desl=bitpos%32;
  uint32_t v=0;
  if(limb<BN_MAX)v=a->w[limb]>>desl;
  if(desl&&limb+1<BN_MAX)v|=a->w[limb+1]<<(32-desl);
  out[i]=(uint8_t)v;}}
/* inverso modular via Fermat (m primo): a^(m-2) mod m */
static void bn_invmod_primo(Bn*r,const Bn*a,const Bn*m){
 Bn exp=*m;
 /* exp -= 2 */
 uint64_t empresta=2;
 for(int i=0;i<BN_MAX&&empresta;i++){
  uint64_t d=(uint64_t)exp.w[i]-empresta;
  exp.w[i]=(uint32_t)d;empresta=(d>>63)&1;}
 bn_norm(&exp);
 bn_powmod(r,a,&exp,m);}

/* ---------------- ECDSA P-256 / P-384 (verificacao) ---------------- */
typedef struct{Bn p,a,b,gx,gy,n;int tam;}Curva;
static void bn_hex(Bn*r,const char*hex){
 bn_zero(r);
 int len=(int)fln(hex);
 for(int i=0;i<len;i++){
  char c=hex[i];int v=(c>='0'&&c<='9')?c-'0':(c>='a'&&c<='f')?c-'a'+10:c-'A'+10;
  uint32_t carry=(uint32_t)v;
  for(int j=0;j<BN_MAX;j++){
   uint64_t cur=((uint64_t)r->w[j]<<4)|carry;
   r->w[j]=(uint32_t)cur;carry=(uint32_t)(cur>>32);}}
 r->n=BN_MAX;bn_norm(r);}
static void curva_p256(Curva*c){
 bn_hex(&c->p,"ffffffff00000001000000000000000000000000ffffffffffffffffffffffff");
 bn_hex(&c->a,"ffffffff00000001000000000000000000000000fffffffffffffffffffffffc");
 bn_hex(&c->b,"5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b");
 bn_hex(&c->gx,"6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296");
 bn_hex(&c->gy,"4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5");
 bn_hex(&c->n,"ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551");
 c->tam=32;}
static void curva_p384(Curva*c){
 bn_hex(&c->p,"fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff");
 bn_hex(&c->a,"fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000fffffffc");
 bn_hex(&c->b,"b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef");
 bn_hex(&c->gx,"aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7");
 bn_hex(&c->gy,"3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f");
 bn_hex(&c->n,"ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973");
 c->tam=48;}
typedef struct{Bn x,y,z;int infinito;}Ponto;
static void fp_add(Bn*r,const Bn*a,const Bn*b,const Bn*p){
 Bn t;bn_add(&t,a,b);
 if(bn_cmp(&t,p)>=0){Bn u;bn_sub(&u,&t,p);t=u;}
 *r=t;}
static void fp_sub(Bn*r,const Bn*a,const Bn*b,const Bn*p){
 if(bn_cmp(a,b)>=0){bn_sub(r,a,b);}
 else{Bn t;bn_add(&t,a,p);bn_sub(r,&t,b);}}
static void fp_mul(Bn*r,const Bn*a,const Bn*b,const Bn*p){bn_mulmod(r,a,b,p);}
static void ponto_dobrar(Ponto*r,const Ponto*pt,const Curva*c){
 if(pt->infinito||bn_is_zero(&pt->y)){r->infinito=1;return;}
 Bn xx,yy,yyyy,zz,s,m,t;
 fp_mul(&xx,&pt->x,&pt->x,&c->p);
 fp_mul(&yy,&pt->y,&pt->y,&c->p);
 fp_mul(&yyyy,&yy,&yy,&c->p);
 fp_mul(&zz,&pt->z,&pt->z,&c->p);
 /* S = 4*x*yy */
 fp_mul(&s,&pt->x,&yy,&c->p);
 Bn dois;bn_zero(&dois);dois.w[0]=2;
 Bn quatro;bn_zero(&quatro);quatro.w[0]=4;
 Bn oito;bn_zero(&oito);oito.w[0]=8;
 Bn tres;bn_zero(&tres);tres.w[0]=3;
 fp_mul(&s,&s,&quatro,&c->p);
 /* M = 3*xx + a*zz^2 */
 Bn zz2;fp_mul(&zz2,&zz,&zz,&c->p);
 Bn azz;fp_mul(&azz,&c->a,&zz2,&c->p);
 fp_mul(&m,&xx,&tres,&c->p);
 fp_add(&m,&m,&azz,&c->p);
 /* x' = M^2 - 2S */
 fp_mul(&t,&m,&m,&c->p);
 Bn dois_s;fp_mul(&dois_s,&s,&dois,&c->p);
 fp_sub(&r->x,&t,&dois_s,&c->p);
 /* y' = M*(S-x') - 8*yyyy */
 Bn dif;fp_sub(&dif,&s,&r->x,&c->p);
 fp_mul(&t,&m,&dif,&c->p);
 Bn oito_yyyy;fp_mul(&oito_yyyy,&yyyy,&oito,&c->p);
 fp_sub(&r->y,&t,&oito_yyyy,&c->p);
 /* z' = 2*y*z */
 fp_mul(&r->z,&pt->y,&pt->z,&c->p);
 fp_mul(&r->z,&r->z,&dois,&c->p);
 r->infinito=0;}
static void ponto_somar(Ponto*r,const Ponto*p1,const Ponto*p2,const Curva*c){
 if(p1->infinito){*r=*p2;return;}
 if(p2->infinito){*r=*p1;return;}
 Bn z1z1,z2z2,u1,u2,s1,s2;
 fp_mul(&z1z1,&p1->z,&p1->z,&c->p);
 fp_mul(&z2z2,&p2->z,&p2->z,&c->p);
 fp_mul(&u1,&p1->x,&z2z2,&c->p);
 fp_mul(&u2,&p2->x,&z1z1,&c->p);
 Bn t1,t2;
 fp_mul(&t1,&p2->z,&z2z2,&c->p);fp_mul(&s1,&p1->y,&t1,&c->p);
 fp_mul(&t2,&p1->z,&z1z1,&c->p);fp_mul(&s2,&p2->y,&t2,&c->p);
 if(bn_cmp(&u1,&u2)==0){
  if(bn_cmp(&s1,&s2)!=0){r->infinito=1;return;}
  ponto_dobrar(r,p1,c);return;}
 Bn h,rr;
 fp_sub(&h,&u2,&u1,&c->p);
 fp_sub(&rr,&s2,&s1,&c->p);
 Bn dois;bn_zero(&dois);dois.w[0]=2;
 Bn h2,h3;
 fp_mul(&h2,&h,&h,&c->p);
 fp_mul(&h3,&h2,&h,&c->p);
 /* x3 = rr^2 - h3 - 2*u1*h2 */
 Bn v;fp_mul(&v,&u1,&h2,&c->p);
 fp_mul(&t1,&rr,&rr,&c->p);
 fp_sub(&t1,&t1,&h3,&c->p);
 fp_mul(&t2,&v,&dois,&c->p);
 fp_sub(&r->x,&t1,&t2,&c->p);
 /* y3 = rr*(v-x3) - s1*h3 */
 fp_sub(&t1,&v,&r->x,&c->p);
 fp_mul(&t1,&rr,&t1,&c->p);
 fp_mul(&t2,&s1,&h3,&c->p);
 fp_sub(&r->y,&t1,&t2,&c->p);
 /* z3 = h*z1*z2 */
 fp_mul(&r->z,&h,&p1->z,&c->p);
 fp_mul(&r->z,&r->z,&p2->z,&c->p);
 r->infinito=0;}
static void ponto_escalar(Ponto*r,const Bn*k,const Ponto*pt,const Curva*c){
 Ponto resultado;resultado.infinito=1;bn_zero(&resultado.x);bn_zero(&resultado.y);bn_zero(&resultado.z);
 int bits=bn_bitlen(k);
 for(int i=bits-1;i>=0;i--){
  Ponto t;ponto_dobrar(&t,&resultado,c);resultado=t;
  if(bn_bit(k,i)){ponto_somar(&t,&resultado,pt,c);resultado=t;}}
 *r=resultado;}
/* Verifica ECDSA: chave publica ponto nao comprimido 04|X|Y,
   assinatura DER SEQ(r,s), hash ja calculado (bits 256/384). */
static int ecdsa_verificar(const Curva*c,const uint8_t*pub,int pub_len,
 const uint8_t*hash,int hash_len,const uint8_t*sig,int sig_len);
static int der_ler(const uint8_t*p,int len,int*pos,int*tag,const uint8_t**conteudo,int*conteudo_len);

/* ---------------- RSA (PKCS#1 v1.5 e PSS) ---------------- */
static void mgf1(int hash_bits,const uint8_t*semente,int semente_len,
 uint8_t*saida,int saida_len){
 int hlen=hash_bits/8,feito=0;
 uint32_t contador=0;
 while(feito<saida_len){
  uint8_t buf[512+4];
  if(semente_len>512)return;
  fmemcpy(buf,semente,(size_t)semente_len);
  buf[semente_len]=(uint8_t)(contador>>24);
  buf[semente_len+1]=(uint8_t)(contador>>16);
  buf[semente_len+2]=(uint8_t)(contador>>8);
  buf[semente_len+3]=(uint8_t)contador;
  uint8_t h[48];hash_alg(hash_bits,h,buf,(size_t)semente_len+4);
  int take=saida_len-feito;if(take>hlen)take=hlen;
  fmemcpy(saida+feito,h,(size_t)take);
  feito+=take;contador++;}}
/* chave RSA: modulo/expoente em bytes big-endian */
static int rsa_verificar(const uint8_t*mod,int mod_len,const uint8_t*exp,int exp_len,
 int hash_bits,const uint8_t*hash,const uint8_t*sig,int sig_len,int pss){
 if(sig_len!=mod_len||mod_len<128||mod_len>512)return 0;
 Bn n,e,s,m;
 bn_from_bytes(&n,mod,mod_len);
 bn_from_bytes(&e,exp,exp_len);
 bn_from_bytes(&s,sig,sig_len);
 if(bn_cmp(&s,&n)>=0)return 0;
 bn_powmod(&m,&s,&e,&n);
 uint8_t em[512];bn_to_bytes(&m,em,mod_len);
 int hlen=hash_bits/8;
 if(!pss){
  /* EM = 00 01 FF...FF 00 DigestInfo */
  static const uint8_t prefixo256[]={0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,
   0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
  static const uint8_t prefixo384[]={0x30,0x41,0x30,0x0d,0x06,0x09,0x60,0x86,
   0x48,0x01,0x65,0x03,0x04,0x02,0x02,0x05,0x00,0x04,0x30};
  const uint8_t*prefixo=hash_bits==384?prefixo384:prefixo256;
  int plen=19;
  if(mod_len<plen+hlen+11)return 0;
  if(em[0]!=0||em[1]!=1)return 0;
  int i=2;
  while(i<mod_len&&em[i]==0xFF)i++;
  if(i<10||i>=mod_len||em[i]!=0)return 0;
  i++;
  if(mod_len-i!=plen+hlen)return 0;
  if(!feq(em+i,prefixo,plen))return 0;
  return feq(em+i+plen,hash,hlen);
 }
 /* PSS: EM = maskedDB || H || 0xbc, salt = hlen */
 if(mod_len<hlen*2+2)return 0;
 if(em[mod_len-1]!=0xBC)return 0;
 const uint8_t*h_em=em+mod_len-hlen-1;
 int db_len=mod_len-hlen-1;
 uint8_t mascara[512],db[512];
 mgf1(hash_bits,h_em,hlen,mascara,db_len);
 for(int i=0;i<db_len;i++)db[i]=(uint8_t)(em[i]^mascara[i]);
 int bits_mod=bn_bitlen(&n);
 int bits_limpar=8*mod_len-(bits_mod-1);
 if(bits_limpar>0){
  uint8_t mascara_topo=(uint8_t)(0xFF>>bits_limpar);
  if(db[0]&~mascara_topo)return 0;
  db[0]&=mascara_topo;}
 int i=0;
 while(i<db_len&&db[i]==0)i++;
 if(i>=db_len||db[i]!=1)return 0;
 i++;
 int salt_len=db_len-i;
 if(salt_len!=hlen)return 0;
 uint8_t buf[8+48+48];
 fzero(buf,8);
 fmemcpy(buf+8,hash,(size_t)hlen);
 fmemcpy(buf+8+hlen,db+i,(size_t)salt_len);
 uint8_t h2[48];hash_alg(hash_bits,h2,buf,(size_t)8+hlen+salt_len);
 return feq(h2,h_em,hlen);}

/* ---------------- DER / X.509 ---------------- */
static int der_ler(const uint8_t*p,int len,int*pos,int*tag,
 const uint8_t**conteudo,int*conteudo_len){
 int i=*pos;
 if(i+2>len)return -1;
 *tag=p[i++];
 if((*tag&0x1F)==0x1F)return -1; /* tag multi-byte: fora do uso aqui */
 int l=p[i++];
 if(l&0x80){
  int nb=l&0x7F;
  if(nb<1||nb>3||i+nb>len)return -1;
  l=0;for(int j=0;j<nb;j++)l=(l<<8)|p[i++];
 }
 if(l<0||i+l>len)return -1;
 *conteudo=p+i;*conteudo_len=l;
 *pos=i+l;
 return 0;}
static int oid_igual(const uint8_t*oid,int oid_len,const uint8_t*esperado,int esp_len){
 return oid_len==esp_len&&feq(oid,esperado,oid_len);}
/* OIDs */
static const uint8_t OID_RSA[]={0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x01};
static const uint8_t OID_EC[]={0x2A,0x86,0x48,0xCE,0x3D,0x02,0x01};
static const uint8_t OID_P256[]={0x2A,0x86,0x48,0xCE,0x3D,0x03,0x01,0x07};
static const uint8_t OID_P384[]={0x2B,0x81,0x04,0x00,0x22};
static const uint8_t OID_SHA256_RSA[]={0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0B};
static const uint8_t OID_SHA384_RSA[]={0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0C};
static const uint8_t OID_SHA512_RSA[]={0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0D};
static const uint8_t OID_ECDSA_SHA256[]={0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x02};
static const uint8_t OID_ECDSA_SHA384[]={0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x03};
static const uint8_t OID_ECDSA_SHA512[]={0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x04};
static const uint8_t OID_RSA_PSS[]={0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0A};
static const uint8_t OID_SAN[]={0x55,0x1D,0x11};
static const uint8_t OID_BASIC_CONSTRAINTS[]={0x55,0x1D,0x13};
static const uint8_t OID_EKU[]={0x55,0x1D,0x25};
static const uint8_t OID_SERVER_AUTH[]={0x2B,0x06,0x01,0x05,0x05,0x07,0x03,0x01};
static const uint8_t OID_CN[]={0x55,0x04,0x03};

typedef struct{
 const uint8_t*der;int der_len;
 const uint8_t*tbs;int tbs_len;          /* com cabecalho DER */
 const uint8_t*emissor;int emissor_len;  /* Name com cabecalho */
 const uint8_t*assunto;int assunto_len;
 uint64_t nao_antes,nao_depois;
 int chave_tipo; /* 1=RSA 2=EC P-256 3=EC P-384 */
 const uint8_t*rsa_mod;int rsa_mod_len;
 const uint8_t*rsa_exp;int rsa_exp_len;
 const uint8_t*ec_pub;int ec_pub_len;
 const uint8_t*sig_alg;int sig_alg_len;
 const uint8_t*assinatura;int assinatura_len;
 const uint8_t*extensoes;int extensoes_len; /* conteudo do [3] */
 char cn[64];
}Cert;
static uint64_t dias_desde_civil(int ano,int mes,int dia){
 int y=mes<=2?ano-1:ano;
 int era=(y>=0?y:y-399)/400;
 int yoe=y-era*400;
 int mp=(mes+9)%12;
 int doy=(153*mp+2)/5+dia-1;
 int doe=yoe*365+yoe/4-yoe/100+doy;
 return (uint64_t)(era*146097+doe-719468);}
static int parse_tempo(const uint8_t*p,int len,int tag,uint64_t*epoch){
 /* UTCTime YYMMDDHHMMSSZ / GeneralizedTime YYYYMMDDHHMMSSZ */
 int i=0,ano;
 if(tag==0x17){ /* UTCTime */
  if(len<13)return -1;
  ano=(p[0]-'0')*10+(p[1]-'0');
  ano+=ano<50?2000:1900;i=2;
 }else if(tag==0x18){
  if(len<15)return -1;
  ano=(p[0]-'0')*1000+(p[1]-'0')*100+(p[2]-'0')*10+(p[3]-'0');i=4;
 }else return -1;
 int v[5];
 for(int k=0;k<5;k++){
  if(i+1>=len)return -1;
  v[k]=(p[i]-'0')*10+(p[i+1]-'0');i+=2;}
 /* fuso: Z ou +HHMM/-HHMM */
 int64_t ajuste=0;
 if(i<len&&(p[i]=='+'||p[i]=='-')){
  if(i+4>=len)return -1;
  int fh=(p[i+1]-'0')*10+(p[i+2]-'0');
  int fm=(p[i+3]-'0')*10+(p[i+4]-'0');
  ajuste=(fh*3600+fm*60)*(p[i]=='+'?1:-1);
 }
 if(v[0]<1||v[0]>12||v[1]<1||v[1]>31||v[2]>23||v[3]>59||v[4]>60)return -1;
 uint64_t dias=dias_desde_civil(ano,v[0],v[1]);
 int64_t e=(int64_t)(dias*86400ULL+(uint64_t)v[2]*3600+(uint64_t)v[3]*60+(uint64_t)v[4])-ajuste;
 if(e<0)return -1;
 *epoch=(uint64_t)e;
 return 0;}
static void extrair_cn(const uint8_t*name,int name_len,char*saida,int tam){
 saida[0]=0;
 int pos=0,tag,cl;const uint8_t*c;
 if(der_ler(name,name_len,&pos,&tag,&c,&cl)!=0||tag!=0x30)return;
 int p=0;
 while(p<cl){
  int inicio=p;
  if(der_ler(c,cl,&p,&tag,&c,&cl)!=0)break;
  (void)inicio;
  if(tag!=0x31)continue;
  int q=0;
  while(q<cl){
   const uint8_t*atv;int atvl;
   if(der_ler(c,cl,&q,&tag,&atv,&atvl)!=0)break;
   if(tag!=0x30)continue;
   int r=0;const uint8_t*oid;int oidl;
   if(der_ler(atv,atvl,&r,&tag,&oid,&oidl)!=0)continue;
   const uint8_t*valor;int valorl;
   if(der_ler(atv,atvl,&r,&tag,&valor,&valorl)!=0)continue;
   if(oid_igual(oid,oidl,OID_CN,(int)sizeof(OID_CN))){
    int n=valorl<tam-1?valorl:tam-1;
    for(int i=0;i<n;i++)saida[i]=(char)valor[i];
    saida[n]=0;return;}
  }
 }
}
static int cert_parse(const uint8_t*der,int der_len,Cert*cert){
 fzero(cert,sizeof(*cert));
 cert->der=der;cert->der_len=der_len;
 int pos=0,tag,cl;const uint8_t*c;
 if(der_ler(der,der_len,&pos,&tag,&c,&cl)!=0||tag!=0x30)return -1;
 int p=0;
 /* TBSCertificate */
 int tbs_inicio=p;
 const uint8_t*tbs;int tbsl;
 if(der_ler(c,cl,&p,&tag,&tbs,&tbsl)!=0||tag!=0x30)return -1;
 cert->tbs=c+tbs_inicio;cert->tbs_len=p-tbs_inicio;
 /* signatureAlgorithm */
 const uint8_t*alg;int algl;
 if(der_ler(c,cl,&p,&tag,&alg,&algl)!=0||tag!=0x30)return -1;
 {int q=0;if(der_ler(alg,algl,&q,&tag,&cert->sig_alg,&cert->sig_alg_len)!=0||tag!=0x06)return -1;}
 /* signatureValue BIT STRING */
 const uint8_t*sig;int sigl;
 if(der_ler(c,cl,&p,&tag,&sig,&sigl)!=0||tag!=0x03||sigl<2||sig[0]!=0)return -1;
 cert->assinatura=sig+1;cert->assinatura_len=sigl-1;
 /* dentro do TBS */
 int q=0;
 const uint8_t*x;int xl;
 /* [0] versao opcional */
 int salva=q;
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)==0&&tag==0xA0){/* versao */}
 else q=salva;
 /* serial */
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)!=0||tag!=0x02)return -1;
 /* signature (alg dentro do tbs) */
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)!=0||tag!=0x30)return -1;
 /* issuer */
 int ini=q;
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)!=0||tag!=0x30)return -1;
 cert->emissor=tbs+ini;cert->emissor_len=q-ini;
 /* validity */
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)!=0||tag!=0x30)return -1;
 {int r=0;const uint8_t*t;int tl;
  if(der_ler(x,xl,&r,&tag,&t,&tl)!=0)return -1;
  if(parse_tempo(t,tl,tag,&cert->nao_antes)!=0)return -1;
  if(der_ler(x,xl,&r,&tag,&t,&tl)!=0)return -1;
  if(parse_tempo(t,tl,tag,&cert->nao_depois)!=0)return -1;}
 /* subject */
 ini=q;
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)!=0||tag!=0x30)return -1;
 cert->assunto=tbs+ini;cert->assunto_len=q-ini;
 extrair_cn(cert->assunto,cert->assunto_len,cert->cn,(int)sizeof(cert->cn));
 /* subjectPublicKeyInfo */
 if(der_ler(tbs,tbsl,&q,&tag,&x,&xl)!=0||tag!=0x30)return -1;
 {int r=0;const uint8_t*spki_alg;int spki_algl;
  if(der_ler(x,xl,&r,&tag,&spki_alg,&spki_algl)!=0||tag!=0x30)return -1;
  const uint8_t*bits;int bitsl;
  if(der_ler(x,xl,&r,&tag,&bits,&bitsl)!=0||tag!=0x03||bitsl<2||bits[0]!=0)return -1;
  int s=0;const uint8_t*oid;int oidl;
  if(der_ler(spki_alg,spki_algl,&s,&tag,&oid,&oidl)!=0||tag!=0x06)return -1;
  if(oid_igual(oid,oidl,OID_RSA,(int)sizeof(OID_RSA))){
   cert->chave_tipo=1;
   int t=0;const uint8_t*seq;int seql;
   if(der_ler(bits+1,bitsl-1,&t,&tag,&seq,&seql)!=0||tag!=0x30)return -1;
   int u=0;const uint8_t*mod;int modl;
   if(der_ler(seq,seql,&u,&tag,&mod,&modl)!=0||tag!=0x02)return -1;
   while(modl>1&&mod[0]==0){mod++;modl--;}
   cert->rsa_mod=mod;cert->rsa_mod_len=modl;
   const uint8_t*exp;int expl;
   if(der_ler(seq,seql,&u,&tag,&exp,&expl)!=0||tag!=0x02)return -1;
   while(expl>1&&exp[0]==0){exp++;expl--;}
   cert->rsa_exp=exp;cert->rsa_exp_len=expl;
  }else if(oid_igual(oid,oidl,OID_EC,(int)sizeof(OID_EC))){
   const uint8_t*curva;int curval;
   if(der_ler(spki_alg,spki_algl,&s,&tag,&curva,&curval)!=0||tag!=0x06)return -1;
   if(oid_igual(curva,curval,OID_P256,(int)sizeof(OID_P256)))cert->chave_tipo=2;
   else if(oid_igual(curva,curval,OID_P384,(int)sizeof(OID_P384)))cert->chave_tipo=3;
   else return -1;
   cert->ec_pub=bits+1;cert->ec_pub_len=bitsl-1;
  }else return -1;
 }
 /* opcionais: [1] issuerUniqueID, [2] subjectUniqueID, [3] extensions */
 while(q<tbsl){
  const uint8_t*opt;int optl;
  if(der_ler(tbs,tbsl,&q,&tag,&opt,&optl)!=0)break;
  if(tag==0xA3){cert->extensoes=opt;cert->extensoes_len=optl;}
 }
 return 0;}
/* procura extensao; devolve conteudo do OCTET STRING ou NULL */
static const uint8_t* cert_extensao(const Cert*cert,const uint8_t*oid,int oid_len,int*out_len){
 if(!cert->extensoes)return 0;
 int pos=0,tag,cl;const uint8_t*c;
 if(der_ler(cert->extensoes,cert->extensoes_len,&pos,&tag,&c,&cl)!=0||tag!=0x30)return 0;
 int p=0;
 while(p<cl){
  const uint8_t*ext;int extl;
  if(der_ler(c,cl,&p,&tag,&ext,&extl)!=0)break;
  if(tag!=0x30)continue;
  int q=0;const uint8_t*o;int ol;
  if(der_ler(ext,extl,&q,&tag,&o,&ol)!=0||tag!=0x06)continue;
  /* critical BOOLEAN opcional */
  int salva=q;const uint8_t*v;int vl;
  if(der_ler(ext,extl,&q,&tag,&v,&vl)!=0)continue;
  if(tag==0x01){
   if(der_ler(ext,extl,&q,&tag,&v,&vl)!=0)continue;
  }
  (void)salva;
  if(tag!=0x04)continue;
  if(oid_igual(o,ol,oid,oid_len)){*out_len=vl;return v;}
 }
 return 0;}
static int cert_eh_ca(const Cert*cert){
 int len=0;const uint8_t*bc=cert_extensao(cert,OID_BASIC_CONSTRAINTS,
  (int)sizeof(OID_BASIC_CONSTRAINTS),&len);
 if(!bc)return 0;
 int pos=0,tag,cl;const uint8_t*c;
 if(der_ler(bc,len,&pos,&tag,&c,&cl)!=0||tag!=0x30)return 0;
 int p=0;const uint8_t*v;int vl;
 if(der_ler(c,cl,&p,&tag,&v,&vl)!=0)return 0;
 return tag==0x01&&vl>=1&&v[0]!=0;}
static int cert_tem_server_auth(const Cert*cert){
 int len=0;const uint8_t*eku=cert_extensao(cert,OID_EKU,(int)sizeof(OID_EKU),&len);
 if(!eku)return 1; /* sem EKU: vale para tudo */
 int pos=0,tag,cl;const uint8_t*c;
 if(der_ler(eku,len,&pos,&tag,&c,&cl)!=0||tag!=0x30)return 0;
 int p=0;
 while(p<cl){
  const uint8_t*o;int ol;
  if(der_ler(c,cl,&p,&tag,&o,&ol)!=0)break;
  if(tag==0x06&&oid_igual(o,ol,OID_SERVER_AUTH,(int)sizeof(OID_SERVER_AUTH)))return 1;}
 return 0;}
static int nome_casa(const char*padrao,int padrao_len,const char*host){
 int host_len=(int)fln(host);
 if(padrao_len>2&&padrao[0]=='*'&&padrao[1]=='.'){
  /* *.dominio casa um rotulo */
  const char*sufixo=padrao+1;int sufixo_len=padrao_len-1;
  if(host_len<=sufixo_len)return 0;
  const char*host_sufixo=host+host_len-sufixo_len;
  for(int i=0;i<sufixo_len;i++){
   char a=sufixo[i],b=host_sufixo[i];
   if(a>='A'&&a<='Z')a=(char)(a+32);
   if(b>='A'&&b<='Z')b=(char)(b+32);
   if(a!=b)return 0;}
  /* rotulo a esquerda sem ponto */
  for(int i=0;i<host_len-sufixo_len;i++)if(host[i]=='.')return 0;
  return 1;}
 if(padrao_len!=host_len)return 0;
 for(int i=0;i<host_len;i++){
  char a=padrao[i],b=host[i];
  if(a>='A'&&a<='Z')a=(char)(a+32);
  if(b>='A'&&b<='Z')b=(char)(b+32);
  if(a!=b)return 0;}
 return 1;}
static int cert_nome_confere(const Cert*cert,const char*host){
 int len=0;const uint8_t*san=cert_extensao(cert,OID_SAN,(int)sizeof(OID_SAN),&len);
 if(!san)return 0; /* SAN obrigatorio */
 int pos=0,tag,cl;const uint8_t*c;
 if(der_ler(san,len,&pos,&tag,&c,&cl)!=0||tag!=0x30)return 0;
 int p=0;
 while(p<cl){
  const uint8_t*nome;int nomel;
  if(der_ler(c,cl,&p,&tag,&nome,&nomel)!=0)break;
  if(tag==0x82){ /* dNSName IA5String */
   char buf[128];
   if(nomel>=(int)sizeof(buf))continue;
   for(int i=0;i<nomel;i++)buf[i]=(char)nome[i];
   buf[nomel]=0;
   if(nome_casa(buf,nomel,host))return 1;
  }else if(tag==0x87&&nomel==4){ /* iPAddress */
   char buf[16];int n=0;
   for(int i=0;i<4;i++){
    int v=nome[i];
    if(v>=100)buf[n++]=(char)('0'+v/100);
    if(v>=10)buf[n++]=(char)('0'+(v/10)%10);
    buf[n++]=(char)('0'+v%10);
    if(i<3)buf[n++]='.';}
   buf[n]=0;
   if(nome_casa(buf,n,host))return 1;
  }
 }
 return 0;}
static int ecdsa_verificar(const Curva*c,const uint8_t*pub,int pub_len,
 const uint8_t*hash,int hash_len,const uint8_t*sig,int sig_len){
 if(pub_len!=1+2*c->tam||pub[0]!=4)return 0;
 int pos=0,tag,cl;const uint8_t*seq;
 if(der_ler(sig,sig_len,&pos,&tag,&seq,&cl)!=0||tag!=0x30)return 0;
 int p=0;const uint8_t*rb;int rbl;const uint8_t*sb;int sbl;
 if(der_ler(seq,cl,&p,&tag,&rb,&rbl)!=0||tag!=0x02)return 0;
 if(der_ler(seq,cl,&p,&tag,&sb,&sbl)!=0||tag!=0x02)return 0;
 Bn r,s;
 bn_from_bytes(&r,rb,rbl);
 bn_from_bytes(&s,sb,sbl);
 if(bn_is_zero(&r)||bn_is_zero(&s))return 0;
 if(bn_cmp(&r,&c->n)>=0||bn_cmp(&s,&c->n)>=0)return 0;
 /* z = hash truncado ao tamanho da ordem */
 Bn z;bn_from_bytes(&z,hash,hash_len);
 int excesso=hash_len*8-bn_bitlen(&c->n);
 if(excesso>0){
  /* desloca z para a direita */
  for(int i=0;i<excesso;i++){
   uint32_t carry=0;
   for(int j=BN_MAX-1;j>=0;j--){
    uint32_t novo=(z.w[j]>>1)|(carry<<31);
    carry=z.w[j]&1;z.w[j]=novo;}}
  bn_norm(&z);}
 Bn w;bn_invmod_primo(&w,&s,&c->n);
 Bn u1,u2;
 bn_mulmod(&u1,&z,&w,&c->n);
 bn_mulmod(&u2,&r,&w,&c->n);
 Ponto g;g.x=c->gx;g.y=c->gy;bn_zero(&g.z);g.z.w[0]=1;g.infinito=0;
 Ponto q;bn_from_bytes(&q.x,pub+1,c->tam);bn_from_bytes(&q.y,pub+1+c->tam,c->tam);
 bn_zero(&q.z);q.z.w[0]=1;q.infinito=0;
 Ponto p1,p2,resultado;
 ponto_escalar(&p1,&u1,&g,c);
 ponto_escalar(&p2,&u2,&q,c);
 ponto_somar(&resultado,&p1,&p2,c);
 if(resultado.infinito)return 0;
 Bn zi;bn_invmod_primo(&zi,&resultado.z,&c->p);
 Bn zi2;fp_mul(&zi2,&zi,&zi,&c->p);
 Bn x;fp_mul(&x,&resultado.x,&zi2,&c->p);
 Bn xmod;bn_mod(&xmod,&x,&c->n);
 return bn_cmp(&xmod,&r)==0;}
/* verifica assinatura do certificado filho com a chave do pai */
static int cert_assinatura_valida(const Cert*filho,const Cert*pai){
 uint8_t hash[48];
 if(oid_igual(filho->sig_alg,filho->sig_alg_len,OID_SHA256_RSA,(int)sizeof(OID_SHA256_RSA))||
    oid_igual(filho->sig_alg,filho->sig_alg_len,OID_SHA384_RSA,(int)sizeof(OID_SHA384_RSA))){
  if(pai->chave_tipo!=1)return 0;
  int bits=oid_igual(filho->sig_alg,filho->sig_alg_len,OID_SHA384_RSA,(int)sizeof(OID_SHA384_RSA))?384:256;
  hash_alg(bits,hash,filho->tbs,(size_t)filho->tbs_len);
  return rsa_verificar(pai->rsa_mod,pai->rsa_mod_len,pai->rsa_exp,pai->rsa_exp_len,
   bits,hash,filho->assinatura,filho->assinatura_len,0);
 }
 if(oid_igual(filho->sig_alg,filho->sig_alg_len,OID_ECDSA_SHA256,(int)sizeof(OID_ECDSA_SHA256))||
    oid_igual(filho->sig_alg,filho->sig_alg_len,OID_ECDSA_SHA384,(int)sizeof(OID_ECDSA_SHA384))){
  if(pai->chave_tipo!=2&&pai->chave_tipo!=3)return 0;
  int bits=oid_igual(filho->sig_alg,filho->sig_alg_len,OID_ECDSA_SHA384,(int)sizeof(OID_ECDSA_SHA384))?384:256;
  hash_alg(bits,hash,filho->tbs,(size_t)filho->tbs_len);
  Curva curva;
  if(pai->chave_tipo==2)curva_p256(&curva);else curva_p384(&curva);
  return ecdsa_verificar(&curva,pai->ec_pub,pai->ec_pub_len,
   hash,bits/8,filho->assinatura,filho->assinatura_len);
 }
 return 0; /* algoritmo de assinatura de cadeia nao suportado */
}

/* ---------------- maquina TLS 1.3 ---------------- */
#define TLS_REC_MAX 16645
static struct{
 int estado; /* 0 parado 1 handshake 2 ok 3 fechado -1 erro */
 FydTlsConfig cfg;
 char host[128];
 char erro[128];
 char info[192];
 uint8_t priv[32],pub[32];
 SHA256_CTX transcript;
 uint8_t segredo_early[32],segredo_handshake[32],segredo_master[32];
 uint8_t chave_rx[16],iv_rx[12],chave_tx[16],iv_tx[12];
 uint64_t seq_rx,seq_tx;
 int cifrado_rx,cifrado_tx;
 int viu_server_hello,viu_cert,viu_cert_verify,viu_finished;
 uint8_t buf_rx[TLS_REC_MAX+64];int buf_rx_len;
 uint8_t buf_hs[32768];int buf_hs_len; /* handshake decifrado acumulado */
 Cert folha;int folha_ok;
 char emissor[64];
}tls;
static int tls_falhar(const char*msg){
 tls.estado=-1;fcp(tls.erro,msg,sizeof(tls.erro));
 return -1;}
int fyd_tls_estado(void){return tls.estado;}
const char*fyd_tls_erro(void){return tls.erro[0]?tls.erro:"erro TLS";}
const char*fyd_tls_info(void){return tls.info;}
static void transcript_add(const uint8_t*msg,int len){
 sha256_adiciona(&tls.transcript,msg,(size_t)len);}
static void transcript_hash(uint8_t out[32]){
 SHA256_CTX copia=tls.transcript;
 sha256_finaliza(&copia,out);}
static int tls_enviar_registro(int tipo,const uint8_t*dados,int len){
 uint8_t cab[5];
 cab[0]=(uint8_t)tipo;cab[1]=0x03;cab[2]=0x03;
 cab[3]=(uint8_t)(len>>8);cab[4]=(uint8_t)len;
 if(tls.cfg.enviar(tls.cfg.ctx,cab,5)!=0)return -1;
 if(len&&tls.cfg.enviar(tls.cfg.ctx,dados,len)!=0)return -1;
 return 0;}
static int tls_enviar_cifrado(int tipo_interno,const uint8_t*dados,int len){
 /* registro application_data com tipo interno no fim */
 static uint8_t claro[TLS_REC_MAX];
 static uint8_t cifrado[TLS_REC_MAX+16];
 if(len+1>16384+1)return -1;
 fmemcpy(claro,dados,(size_t)len);
 claro[len]=(uint8_t)tipo_interno;
 int claro_len=len+1;
 int total=claro_len+16;
 uint8_t cab[5]={23,0x03,0x03,(uint8_t)(total>>8),(uint8_t)total};
 uint8_t nonce[12];fmemcpy(nonce,tls.iv_tx,12);
 for(int i=0;i<8;i++)nonce[4+i]^=(uint8_t)(tls.seq_tx>>(56-i*8));
 uint8_t tag[16];
 aes128_gcm(tls.chave_tx,nonce,cab,5,claro,claro_len,cifrado,tag,1);
 fmemcpy(cifrado+claro_len,tag,16);
 tls.seq_tx++;
 if(tls.cfg.enviar(tls.cfg.ctx,cab,5)!=0)return -1;
 if(tls.cfg.enviar(tls.cfg.ctx,cifrado,total)!=0)return -1;
 return 0;}
static void chaves_do_segredo(const uint8_t*segredo,
 uint8_t chave[16],uint8_t iv[12]){
 hkdf_expand_label(segredo,"key",0,0,chave,16);
 hkdf_expand_label(segredo,"iv",0,0,iv,12);}
static int montar_client_hello(uint8_t*out,int cap,const uint8_t*cookie,int cookie_len){
 /* corpo do ClientHello */
 uint8_t corpo[512];int p=0;
 corpo[p++]=0x03;corpo[p++]=0x03; /* legacy_version */
 uint8_t aleatorio[32];tls.cfg.aleatorio(aleatorio,32);
 fmemcpy(corpo+p,aleatorio,32);p+=32;
 corpo[p++]=32; /* legacy_session_id */
 tls.cfg.aleatorio(corpo+p,32);p+=32;
 corpo[p++]=0;corpo[p++]=2; /* cipher_suites len */
 corpo[p++]=0x13;corpo[p++]=0x01; /* TLS_AES_128_GCM_SHA256 */
 corpo[p++]=1;corpo[p++]=0; /* compression null */
 int ext_inicio=p;p+=2;
 /* SNI (omitido para IP literal) */
 int eh_ip=1;
 for(int i=0;tls.host[i];i++)
  if(!((tls.host[i]>='0'&&tls.host[i]<='9')||tls.host[i]=='.'))eh_ip=0;
 if(!eh_ip){
  int hl=(int)fln(tls.host);
  corpo[p++]=0;corpo[p++]=0;
  int ll=2+1+2+hl;
  corpo[p++]=(uint8_t)(ll>>8);corpo[p++]=(uint8_t)ll;
  corpo[p++]=(uint8_t)((ll-2)>>8);corpo[p++]=(uint8_t)(ll-2);
  corpo[p++]=0;
  corpo[p++]=(uint8_t)(hl>>8);corpo[p++]=(uint8_t)hl;
  fmemcpy(corpo+p,tls.host,(size_t)hl);p+=hl;}
 /* supported_versions */
 corpo[p++]=0;corpo[p++]=43;corpo[p++]=0;corpo[p++]=3;
 corpo[p++]=2;corpo[p++]=0x03;corpo[p++]=0x04;
 /* supported_groups: x25519 */
 corpo[p++]=0;corpo[p++]=10;corpo[p++]=0;corpo[p++]=4;
 corpo[p++]=0;corpo[p++]=2;corpo[p++]=0;corpo[p++]=29;
 /* signature_algorithms */
 corpo[p++]=0;corpo[p++]=13;corpo[p++]=0;corpo[p++]=10;
 corpo[p++]=0;corpo[p++]=8;
 corpo[p++]=0x04;corpo[p++]=0x03; /* ecdsa_secp256r1_sha256 */
 corpo[p++]=0x08;corpo[p++]=0x04; /* rsa_pss_rsae_sha256 */
 corpo[p++]=0x05;corpo[p++]=0x03; /* ecdsa_secp384r1_sha384 */
 corpo[p++]=0x08;corpo[p++]=0x05; /* rsa_pss_rsae_sha384 */
 /* ALPN http/1.1 */
 corpo[p++]=0;corpo[p++]=16;corpo[p++]=0;corpo[p++]=11;
 corpo[p++]=0;corpo[p++]=9;corpo[p++]=8;
 fmemcpy(corpo+p,"http/1.1",8);p+=8;
 /* key_share x25519 */
 corpo[p++]=0;corpo[p++]=51;corpo[p++]=0;corpo[p++]=38;
 corpo[p++]=0;corpo[p++]=36;
 corpo[p++]=0;corpo[p++]=29;
 corpo[p++]=0;corpo[p++]=32;
 fmemcpy(corpo+p,tls.pub,32);p+=32;
 if(cookie&&cookie_len>0){
  corpo[p++]=0;corpo[p++]=44;
  corpo[p++]=(uint8_t)((cookie_len+2)>>8);corpo[p++]=(uint8_t)(cookie_len+2);
  corpo[p++]=(uint8_t)(cookie_len>>8);corpo[p++]=(uint8_t)cookie_len;
  fmemcpy(corpo+p,cookie,(size_t)cookie_len);p+=cookie_len;}
 int ext_len=p-ext_inicio-2;
 corpo[ext_inicio]=(uint8_t)(ext_len>>8);
 corpo[ext_inicio+1]=(uint8_t)ext_len;
 if(p+4>cap)return -1;
 out[0]=1;
 out[1]=(uint8_t)(p>>16);out[2]=(uint8_t)(p>>8);out[3]=(uint8_t)p;
 fmemcpy(out+4,corpo,(size_t)p);
 return p+4;}
int fyd_tls_iniciar(const FydTlsConfig*cfg){
 fzero(&tls,sizeof(tls));
 tls.cfg=*cfg;
 fcp(tls.host,cfg->host,sizeof(tls.host));
 tls.estado=1;
 fcp(tls.info,"TLS: negociando...",sizeof(tls.info));
 tls.cfg.aleatorio(tls.priv,32);
 x25519(tls.pub,tls.priv,X25519_BASE);
 sha256_inicia(&tls.transcript);
 uint8_t hello[600];
 int n=montar_client_hello(hello,(int)sizeof(hello),0,0);
 if(n<0)return tls_falhar("TLS: falha ao montar ClientHello");
 transcript_add(hello,n);
 if(tls_enviar_registro(22,hello,n)!=0)
  return tls_falhar("TLS: falha ao enviar ClientHello (TCP)");
 return 0;}
static const uint8_t*buscar_extensao(const uint8_t*p,int len,int tipo,int*ext_len){
 int i=0;
 while(i+4<=len){
  int t=rd16(p+i),l=rd16(p+i+2);
  if(i+4+l>len)return 0;
  if(t==tipo){*ext_len=l;return p+i+4;}
  i+=4+l;}
 return 0;}
static int processar_server_hello(const uint8_t*msg,int len,int eh_hrr);
static int validar_cadeia(const uint8_t*certs[],const int cert_lens[],int ncerts);
static int processar_handshake(const uint8_t*msg,int len);
static int processar_server_hello(const uint8_t*msg,int len,int eh_hrr){
 /* msg inclui cabecalho de handshake (4 bytes) */
 if(len<4+2+32+1)return tls_falhar("TLS: ServerHello curto");
 const uint8_t*p=msg+4;int resto=len-4;
 if(p[0]!=0x03||p[1]!=0x03)return tls_falhar("TLS: versao legada inesperada");
 p+=2;resto-=2;
 p+=32;resto-=32; /* random */
 if(resto<1)return tls_falhar("TLS: ServerHello truncado");
 int sid_len=p[0];p+=1+sid_len;resto-=1+sid_len;
 if(resto<2+1+2)return tls_falhar("TLS: ServerHello truncado");
 int cipher=rd16(p);p+=2;resto-=2;
 if(cipher!=0x1301)
  return tls_falhar("TLS: servidor escolheu cifra nao suportada (so AES-128-GCM-SHA256)");
 p+=1;resto-=1; /* compression */
 int ext_len=rd16(p);p+=2;resto-=2;
 if(ext_len>resto)return tls_falhar("TLS: extensoes truncadas");
 int l=0;
 const uint8_t*versao=buscar_extensao(p,ext_len,43,&l);
 if(!versao||l!=2||versao[0]!=0x03||versao[1]!=0x04)
  return tls_falhar("TLS: servidor nao suporta TLS 1.3");
 if(eh_hrr){
  const uint8_t*cookie=buscar_extensao(p,ext_len,44,&l);
  /* transcript sintetico: message_hash com hash do ClientHello 1 */
  uint8_t hash_ch[32];transcript_hash(hash_ch);
  sha256_inicia(&tls.transcript);
  uint8_t sintetico[4]={254,0,0,32};
  transcript_add(sintetico,4);
  transcript_add(hash_ch,32);
  transcript_add(msg,len);
  uint8_t hello[700];
  int n=montar_client_hello(hello,(int)sizeof(hello),cookie,cookie?l:0);
  if(n<0)return tls_falhar("TLS: falha ao remontar ClientHello (HRR)");
  transcript_add(hello,n);
  if(tls_enviar_registro(22,hello,n)!=0)
   return tls_falhar("TLS: falha ao enviar ClientHello (HRR)");
  return 0;}
 const uint8_t*ks=buscar_extensao(p,ext_len,51,&l);
 if(!ks||l<4||rd16(ks)!=29||rd16(ks+2)!=32)
  return tls_falhar("TLS: servidor nao aceitou X25519");
 uint8_t compartilhado[32];
 x25519(compartilhado,tls.priv,ks+4);
 int tudo_zero=1;
 for(int i=0;i<32;i++)if(compartilhado[i])tudo_zero=0;
 if(tudo_zero)return tls_falhar("TLS: segredo compartilhado invalido");
 transcript_add(msg,len);
 /* key schedule */
 uint8_t zeros[32]={0};
 uint8_t hash_vazio[32];sha256(hash_vazio,"",0);
 hkdf_extract(0,0,zeros,32,tls.segredo_early);
 uint8_t derivado[32];
 derive_secret(tls.segredo_early,"derived",hash_vazio,derivado);
 hkdf_extract(derivado,32,compartilhado,32,tls.segredo_handshake);
 fzero(compartilhado,sizeof(compartilhado));
 uint8_t th[32];transcript_hash(th);
 uint8_t segredo_servidor[32],segredo_cliente[32];
 derive_secret(tls.segredo_handshake,"s hs traffic",th,segredo_servidor);
 derive_secret(tls.segredo_handshake,"c hs traffic",th,segredo_cliente);
 chaves_do_segredo(segredo_servidor,tls.chave_rx,tls.iv_rx);
 chaves_do_segredo(segredo_cliente,tls.chave_tx,tls.iv_tx);
 tls.seq_rx=0;tls.seq_tx=0;
 tls.cifrado_rx=1;tls.cifrado_tx=1;
 fzero(segredo_servidor,32);fzero(segredo_cliente,32);fzero(derivado,32);
 tls.viu_server_hello=1;
 return 0;}
static int validar_cadeia(const uint8_t*certs[],const int cert_lens[],int ncerts){
 if(ncerts<1)return tls_falhar("certificado: servidor nao enviou certificado");
 static Cert cadeia[6];
 if(ncerts>6)ncerts=6;
 for(int i=0;i<ncerts;i++)
  if(cert_parse(certs[i],cert_lens[i],&cadeia[i])!=0)
   return tls_falhar("certificado: formato invalido (DER)");
 tls.folha=cadeia[0];tls.folha_ok=1;
 /* copia a chave da folha: os ponteiros DER apontam para o buffer de
    handshake, que a proxima mensagem sobrescreve */
 {static uint8_t folha_mod[512],folha_exp[8],folha_ec[133];
  if(cadeia[0].chave_tipo==1){
   int ml=cadeia[0].rsa_mod_len>512?512:cadeia[0].rsa_mod_len;
   fmemcpy(folha_mod,cadeia[0].rsa_mod,(size_t)ml);
   tls.folha.rsa_mod=folha_mod;tls.folha.rsa_mod_len=ml;
   int el=cadeia[0].rsa_exp_len>8?8:cadeia[0].rsa_exp_len;
   fmemcpy(folha_exp,cadeia[0].rsa_exp,(size_t)el);
   tls.folha.rsa_exp=folha_exp;tls.folha.rsa_exp_len=el;
  }else{
   int el=cadeia[0].ec_pub_len>133?133:cadeia[0].ec_pub_len;
   fmemcpy(folha_ec,cadeia[0].ec_pub,(size_t)el);
   tls.folha.ec_pub=folha_ec;tls.folha.ec_pub_len=el;
  }}
 uint64_t agora=tls.cfg.tempo?tls.cfg.tempo():0;
 if(agora<1577836800ULL) /* antes de 2020: relogio errado */
  return tls_falhar("relogio do sistema incorreto: confira data/hora p/ validar certificado");
 for(int i=0;i<ncerts;i++){
  if(agora<cadeia[i].nao_antes||agora>cadeia[i].nao_depois)
   return tls_falhar("certificado expirado ou ainda nao valido");}
 if(!cert_nome_confere(&cadeia[0],tls.host))
  return tls_falhar("certificado nao e para este endereco (nome nao confere)");
 if(!cert_tem_server_auth(&cadeia[0]))
  return tls_falhar("certificado sem permissao para servidor web (serverAuth)");
 /* sobe a cadeia ate uma raiz embutida ou raiz do dono */
 int atual=0;
 for(int passo=0;passo<8;passo++){
  /* pai entre os apresentados? */
  int pai=-1;
  for(int i=0;i<ncerts;i++){
   if(i==atual)continue;
   if(cadeia[i].assunto_len==cadeia[atual].emissor_len&&
      feq(cadeia[i].assunto,cadeia[atual].emissor,cadeia[i].assunto_len)){
    pai=i;break;}}
  if(pai>=0){
   if(!cert_eh_ca(&cadeia[pai]))
    return tls_falhar("certificado: intermediario nao e autoridade (CA)");
   if(!cert_assinatura_valida(&cadeia[atual],&cadeia[pai]))
    return tls_falhar("assinatura do certificado invalida");
   atual=pai;
   continue;}
  /* procura raiz de confianca */
  const uint8_t*raiz_der=0;int raiz_len=0;const char*raiz_nome=0;
  static Cert raiz;
  for(int i=0;i<FYD_RAIZES_N;i++){
   if(cert_parse(fyd_raizes[i].der,fyd_raizes[i].tam,&raiz)!=0)continue;
   if(raiz.assunto_len==cadeia[atual].emissor_len&&
      feq(raiz.assunto,cadeia[atual].emissor,raiz.assunto_len)){
    raiz_der=fyd_raizes[i].der;raiz_len=fyd_raizes[i].tam;
    raiz_nome=fyd_raizes[i].nome;break;}}
  if(!raiz_der&&tls.cfg.raiz_extra_der&&tls.cfg.raiz_extra_tam>0){
   if(cert_parse(tls.cfg.raiz_extra_der,tls.cfg.raiz_extra_tam,&raiz)==0&&
      raiz.assunto_len==cadeia[atual].emissor_len&&
      feq(raiz.assunto,cadeia[atual].emissor,raiz.assunto_len)){
    raiz_der=tls.cfg.raiz_extra_der;raiz_len=tls.cfg.raiz_extra_tam;
    raiz_nome="raiz do dono (/fyd/seguranca/raiz.der)";}}
  if(!raiz_der){
   /* autoassinado apresentado como folha? */
   return tls_falhar("cadeia de certificados nao confiavel (raiz desconhecida)");}
  (void)raiz_len;
  if(agora<raiz.nao_antes||agora>raiz.nao_depois)
   return tls_falhar("certificado: raiz de confianca fora da validade");
  if(!cert_assinatura_valida(&cadeia[atual],&raiz))
   return tls_falhar("assinatura do certificado invalida (raiz)");
  fcp(tls.emissor,cadeia[0].cn,sizeof(tls.emissor));
  fcp(tls.info,"TLS 1.3 AES-128-GCM, certificado de ",sizeof(tls.info));
  fcat(tls.info,sizeof(tls.info),tls.host);
  fcat(tls.info,sizeof(tls.info)," validado (raiz: ");
  fcat(tls.info,sizeof(tls.info),raiz_nome);
  fcat(tls.info,sizeof(tls.info),")");
  return 0;
 }
 return tls_falhar("cadeia de certificados longa demais");}
static int processar_certificate(const uint8_t*msg,int len){
 if(len<4+1+3)return tls_falhar("certificado: mensagem curta");
 const uint8_t*p=msg+4;int resto=len-4;
 int ctx_len=p[0];p+=1+ctx_len;resto-=1+ctx_len;
 if(resto<3)return tls_falhar("certificado: lista truncada");
 int lista_len=(int)rd24(p);p+=3;resto-=3;
 if(lista_len>resto)lista_len=resto;
 const uint8_t*certs[6];int cert_lens[6];int n=0;
 int i=0;
 while(i+3<=lista_len&&n<6){
  int cl=(int)rd24(p+i);i+=3;
  if(i+cl>lista_len)break;
  certs[n]=p+i;cert_lens[n]=cl;n++;
  i+=cl;
  if(i+2>lista_len)break;
  int ext_len=rd16(p+i);i+=2+ext_len;}
 if(validar_cadeia(certs,cert_lens,n)!=0)return -1;
 tls.viu_cert=1;
 return 0;}
static int processar_cert_verify(const uint8_t*msg,int len){
 if(!tls.viu_cert||!tls.folha_ok)
  return tls_falhar("TLS: CertificateVerify sem certificado");
 if(len<4+2+2)return tls_falhar("TLS: CertificateVerify curto");
 const uint8_t*p=msg+4;
 int alg=rd16(p);
 int sig_len=rd16(p+2);
 if(4+4+sig_len>len)return tls_falhar("TLS: CertificateVerify truncado");
 const uint8_t*sig=p+4;
 /* conteudo assinado: 64 espacos + contexto + 0x00 + transcript hash */
 uint8_t conteudo[64+34+1+32];int n=0;
 for(int i=0;i<64;i++)conteudo[n++]=0x20;
 const char*ctx="TLS 1.3, server CertificateVerify";
 for(int i=0;ctx[i];i++)conteudo[n++]=(uint8_t)ctx[i];
 conteudo[n++]=0;
 uint8_t th[32];transcript_hash(th);
 fmemcpy(conteudo+n,th,32);n+=32;
 uint8_t hash[48];
 int ok=0;
 if(alg==0x0403){ /* ecdsa_secp256r1_sha256 */
  if(tls.folha.chave_tipo!=2)
   return tls_falhar("certificado: assinatura ECDSA P-256 com chave de outro tipo");
  sha256(hash,conteudo,(size_t)n);
  Curva curva;curva_p256(&curva);
  ok=ecdsa_verificar(&curva,tls.folha.ec_pub,tls.folha.ec_pub_len,hash,32,sig,sig_len);
 }else if(alg==0x0503){ /* ecdsa_secp384r1_sha384 */
  if(tls.folha.chave_tipo!=3)
   return tls_falhar("certificado: assinatura ECDSA P-384 com chave de outro tipo");
  fyd_sha384(hash,conteudo,(size_t)n);
  Curva curva;curva_p384(&curva);
  ok=ecdsa_verificar(&curva,tls.folha.ec_pub,tls.folha.ec_pub_len,hash,48,sig,sig_len);
 }else if(alg==0x0804||alg==0x0805){ /* rsa_pss_rsae_sha256/384 */
  if(tls.folha.chave_tipo!=1)
   return tls_falhar("certificado: assinatura RSA-PSS com chave de outro tipo");
  int bits=alg==0x0805?384:256;
  hash_alg(bits,hash,conteudo,(size_t)n);
  ok=rsa_verificar(tls.folha.rsa_mod,tls.folha.rsa_mod_len,
   tls.folha.rsa_exp,tls.folha.rsa_exp_len,bits,hash,sig,sig_len,1);
 }else{
  return tls_falhar("TLS: algoritmo de assinatura do servidor nao suportado");}
 if(!ok)return tls_falhar("assinatura do servidor invalida (CertificateVerify)");
 tls.viu_cert_verify=1;
 return 0;}
static int processar_finished_servidor(const uint8_t*msg,int len){
 if(len<4+32)return tls_falhar("TLS: Finished curto");
 if(!tls.viu_cert_verify)
  return tls_falhar("TLS: Finished sem CertificateVerify");
 uint8_t th[32];transcript_hash(th);
 uint8_t segredo_servidor[32];
 /* recalcula a partir do segredo handshake + transcript ate ServerHello?
    Nao: guardamos derivado no segredo_handshake; o verify usa
    s hs traffic derivado com transcript do ServerHello. Como o
    transcript avancou, recalculamos via finished_key guardada abaixo. */
 (void)segredo_servidor;
 /* finished_key do servidor foi derivada e guardada em segredo_early
    (reuso apos o uso inicial) - ver processar_handshake. */
 uint8_t esperado[32];
 hmac_sha256(esperado,tls.segredo_early,32,th,32);
 if(!feq(esperado,msg+4,32))
  return tls_falhar("TLS: Finished do servidor invalido");
 transcript_add(msg,len);
 tls.viu_finished=1;
 /* segredos de aplicacao: transcript ate Finished do servidor */
 uint8_t th2[32];transcript_hash(th2);
 uint8_t hash_vazio[32];sha256(hash_vazio,"",0);
 uint8_t derivado[32];
 derive_secret(tls.segredo_handshake,"derived",hash_vazio,derivado);
 uint8_t zeros[32]={0};
 hkdf_extract(derivado,32,zeros,32,tls.segredo_master);
 uint8_t seg_rx[32],seg_tx[32];
 derive_secret(tls.segredo_master,"s ap traffic",th2,seg_rx);
 derive_secret(tls.segredo_master,"c ap traffic",th2,seg_tx);
 /* CCS de compatibilidade + Finished cifrado com chaves handshake */
 static const uint8_t ccs[1]={1};
 tls_enviar_registro(20,ccs,1);
 /* verify_data do cliente: HMAC(finished_key_cliente, transcript
    ate Finished do servidor). A finished_key do cliente foi guardada
    em tls.priv apos o ServerHello (reuso). */
 uint8_t verify[32];
 hmac_sha256(verify,tls.priv,32,th2,32);
 uint8_t finished_msg[36];
 finished_msg[0]=20;finished_msg[1]=0;finished_msg[2]=0;finished_msg[3]=32;
 fmemcpy(finished_msg+4,verify,32);
 if(tls_enviar_cifrado(22,finished_msg,36)!=0)
  return tls_falhar("TLS: falha ao enviar Finished (TCP)");
 /* agora sim chaves de aplicacao */
 chaves_do_segredo(seg_rx,tls.chave_rx,tls.iv_rx);
 chaves_do_segredo(seg_tx,tls.chave_tx,tls.iv_tx);
 tls.seq_rx=0;tls.seq_tx=0;
 fzero(seg_rx,32);fzero(seg_tx,32);fzero(derivado,32);
 tls.estado=2;
 return 0;}
static int processar_handshake(const uint8_t*msg,int len){
 if(len<4)return tls_falhar("TLS: handshake curto");
 int tipo=msg[0];
 int corpo_len=(int)rd24(msg+1);
 if(4+corpo_len>len)return tls_falhar("TLS: handshake truncado");
 len=4+corpo_len;
 if(tipo==2){ /* ServerHello / HRR */
  /* HRR tem random fixo conhecido */
  static const uint8_t hrr_random[32]={
   0xCF,0x21,0xAD,0x74,0xE5,0x9A,0x61,0x11,0xBE,0x1D,0x8C,0x02,0x1E,0x65,0xB8,0x91,
   0xC2,0xA2,0x11,0x16,0x7A,0xBB,0x8C,0x5E,0x07,0x9E,0x09,0xE2,0xC8,0xA8,0x33,0x9C};
  int eh_hrr=len>=4+2+32&&feq(msg+6,hrr_random,32);
  int rc=processar_server_hello(msg,len,eh_hrr);
  if(rc==0&&!eh_hrr){
   /* guarda finished_keys: servidor em segredo_early (ja usado),
      cliente em priv (chave efemera ja usada) */
   uint8_t th[32];
   /* transcript atual ja inclui ServerHello; s/c hs traffic foram
      derivados com esse transcript dentro de processar_server_hello,
      mas as chaves nao foram guardadas. Recalcular: */
   transcript_hash(th);
   uint8_t seg_s[32],seg_c[32];
   derive_secret(tls.segredo_handshake,"s hs traffic",th,seg_s);
   derive_secret(tls.segredo_handshake,"c hs traffic",th,seg_c);
   hkdf_expand_label(seg_s,"finished",0,0,tls.segredo_early,32);
   hkdf_expand_label(seg_c,"finished",0,0,tls.priv,32);
   fzero(seg_s,32);fzero(seg_c,32);
  }
  return rc;}
 if(!tls.viu_server_hello)
  return tls_falhar("TLS: mensagem inesperada antes do ServerHello");
 if(tipo==20)return processar_finished_servidor(msg,len);
 /* demais mensagens entram no transcript antes de processar
    (CertificateVerify assina transcript ate Certificate) */
 if(tipo==11){ /* Certificate */
  int rc=processar_certificate(msg,len);
  if(rc!=0)return rc;
  transcript_add(msg,len);
  return 0;}
 if(tipo==15){ /* CertificateVerify */
  int rc=processar_cert_verify(msg,len);
  if(rc!=0)return rc;
  transcript_add(msg,len);
  return 0;}
 if(tipo==8||tipo==4){ /* EncryptedExtensions / NewSessionTicket */
  transcript_add(msg,len);
  return 0;}
 if(tipo==24){ /* KeyUpdate: atualiza chave de recepcao */
  transcript_add(msg,len);
  /* segredo de aplicacao rx nao guardado: encerra com erro claro
     apenas se pedido; servidores comuns nao pedem no meio da pagina */
  return tls_falhar("TLS: servidor pediu KeyUpdate (nao suportado nesta versao)");}
 transcript_add(msg,len);
 return 0;}
static int processar_registro(int tipo,const uint8_t*dados,int len){
 if(tipo==21){ /* alerta */
  if(len>=2){
   char buf[128];
   fcp(buf,"alerta TLS do servidor (codigo ",sizeof(buf));
   char num[4];int codigo=dados[1];
   num[0]=(char)('0'+(codigo/100)%10);num[1]=(char)('0'+(codigo/10)%10);
   num[2]=(char)('0'+codigo%10);num[3]=0;
   fcat(buf,sizeof(buf),num);fcat(buf,sizeof(buf),")");
   if(codigo==0){tls.estado=3;return 0;}
   return tls_falhar(buf);}
  return tls_falhar("alerta TLS do servidor");}
 if(tipo==20)return 0; /* CCS compatibilidade */
 if(!tls.cifrado_rx){
  if(tipo!=22)return tls_falhar("TLS: registro inesperado sem cifra");
  /* handshake em claro: pode vir fragmentado/coalescido */
  if(tls.buf_hs_len+len>(int)sizeof(tls.buf_hs))
   return tls_falhar("TLS: handshake grande demais");
  fmemcpy(tls.buf_hs+tls.buf_hs_len,dados,(size_t)len);
  tls.buf_hs_len+=len;
 }else{
  if(tipo!=23)return tls_falhar("TLS: registro cifrado inesperado");
  if(len<17)return tls_falhar("TLS: registro cifrado curto");
  int claro_len=len-16;
  static uint8_t claro[TLS_REC_MAX];
  uint8_t cab[5]={23,0x03,0x03,(uint8_t)(len>>8),(uint8_t)len};
  uint8_t nonce[12];fmemcpy(nonce,tls.iv_rx,12);
  for(int i=0;i<8;i++)nonce[4+i]^=(uint8_t)(tls.seq_rx>>(56-i*8));
  uint8_t tag[16];
  aes128_gcm(tls.chave_rx,nonce,cab,5,dados,claro_len,claro,tag,0);
  if(!feq(tag,dados+claro_len,16))
   return tls_falhar("registro TLS corrompido (tag invalida)");
  tls.seq_rx++;
  /* remove padding e tipo interno */
  int fim=claro_len;
  while(fim>0&&claro[fim-1]==0)fim--;
  if(fim==0)return tls_falhar("TLS: registro vazio");
  int tipo_interno=claro[fim-1];
  fim--;
  if(tipo_interno==23){ /* application_data */
   if(tls.estado!=2)
    return tls_falhar("TLS: dados antes do fim do handshake");
   if(fim>0)tls.cfg.receber(tls.cfg.ctx,claro,fim);
   return 0;}
  if(tipo_interno==21)return processar_registro(21,claro,fim);
  if(tipo_interno!=22)
   return tls_falhar("TLS: tipo interno de registro desconhecido");
  if(tls.buf_hs_len+fim>(int)sizeof(tls.buf_hs))
   return tls_falhar("TLS: handshake grande demais");
  fmemcpy(tls.buf_hs+tls.buf_hs_len,claro,(size_t)fim);
  tls.buf_hs_len+=fim;
 }
 /* consome mensagens de handshake completas do buffer */
 while(tls.buf_hs_len>=4){
  int corpo_len=(int)rd24(tls.buf_hs+1);
  int total=4+corpo_len;
  if(total>tls.buf_hs_len)break;
  static uint8_t msg[32768];
  fmemcpy(msg,tls.buf_hs,(size_t)total);
  int resto=tls.buf_hs_len-total;
  for(int i=0;i<resto;i++)tls.buf_hs[i]=tls.buf_hs[total+i];
  tls.buf_hs_len=resto;
  if(processar_handshake(msg,total)!=0)return -1;
 }
 return 0;}
int fyd_tls_alimentar(const uint8_t*dados,int len){
 if(tls.estado<0)return -1;
 if(tls.buf_rx_len+len>(int)sizeof(tls.buf_rx))
  return tls_falhar("TLS: registro grande demais");
 fmemcpy(tls.buf_rx+tls.buf_rx_len,dados,(size_t)len);
 tls.buf_rx_len+=len;
 while(tls.buf_rx_len>=5){
  int tipo=tls.buf_rx[0];
  int rec_len=rd16(tls.buf_rx+3);
  if(rec_len>TLS_REC_MAX)return tls_falhar("TLS: registro acima do limite");
  if(tls.buf_rx_len<5+rec_len)break;
  static uint8_t rec[TLS_REC_MAX];
  fmemcpy(rec,tls.buf_rx+5,(size_t)rec_len);
  int resto=tls.buf_rx_len-5-rec_len;
  for(int i=0;i<resto;i++)tls.buf_rx[i]=tls.buf_rx[5+rec_len+i];
  tls.buf_rx_len=resto;
  if(processar_registro(tipo,rec,rec_len)!=0)return -1;
 }
 return 0;}
int fyd_tls_enviar_app(const uint8_t*dados,int len){
 if(tls.estado!=2)return tls_falhar("TLS: conexao segura ainda nao estabelecida");
 int p=0;
 while(p<len){
  int take=len-p;if(take>8192)take=8192;
  if(tls_enviar_cifrado(23,dados+p,take)!=0)
   return tls_falhar("TLS: falha ao enviar dados (TCP)");
  p+=take;}
 return 0;}
void fyd_tls_fechar(void){
 if(tls.estado==2){
  static const uint8_t alerta[2]={1,0};
  tls_enviar_cifrado(21,alerta,2);}
 fzero(tls.priv,32);fzero(tls.segredo_early,32);
 fzero(tls.segredo_handshake,32);fzero(tls.segredo_master,32);
 fzero(tls.chave_rx,16);fzero(tls.chave_tx,16);
 if(tls.estado>=0)tls.estado=3;}
