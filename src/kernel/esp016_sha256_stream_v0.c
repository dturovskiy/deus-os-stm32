/* SHA-256 FIPS 180-4 compression, freestanding, no libc/device calls.
 * Designed for <=1MiB authenticated STM32 maintenance transfer.
 */
#include "kernel/esp016_sha256_stream_v0.h"
static const uint32_t k[64] = {
 0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
 0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
 0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
 0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
 0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
 0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
 0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
 0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};
static uint32_t rotr(uint32_t x, uint8_t n)
{ return (x >> n) | (x << (32u - n)); }
static void compress(esp016_sha256_stream_v0_t *s)
{
 uint32_t w[64],a,b,c,d,e,f,g,h,t1,t2;
 uint8_t i;
 for(i=0;i<16u;i++){
  uint8_t j=(uint8_t)(i*4u);
  w[i]=((uint32_t)s->block[j]<<24)|((uint32_t)s->block[j+1u]<<16)|
    ((uint32_t)s->block[j+2u]<<8)|(uint32_t)s->block[j+3u];
 }
 for(i=16u;i<64u;i++){
  uint32_t x=w[i-15u], y=w[i-2u];
  uint32_t s0=rotr(x,7u)^rotr(x,18u)^(x>>3);
  uint32_t s1=rotr(y,17u)^rotr(y,19u)^(y>>10);
  w[i]=w[i-16u]+s0+w[i-7u]+s1;
 }
 a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];
 e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
 for(i=0;i<64u;i++){
  uint32_t s1=rotr(e,6u)^rotr(e,11u)^rotr(e,25u);
  uint32_t ch=(e&f)^(~e&g);
  uint32_t s0=rotr(a,2u)^rotr(a,13u)^rotr(a,22u);
  uint32_t maj=(a&b)^(a&c)^(b&c);
  t1=h+s1+ch+k[i]+w[i];
  t2=s0+maj;
  h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
 }
 s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;
 s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
void esp016_sha256_stream_v0_init(esp016_sha256_stream_v0_t *s)
{
 if(s==(esp016_sha256_stream_v0_t *)0)return;
 s->h[0]=0x6a09e667u;s->h[1]=0xbb67ae85u;
 s->h[2]=0x3c6ef372u;s->h[3]=0xa54ff53au;
 s->h[4]=0x510e527fu;s->h[5]=0x9b05688cu;
 s->h[6]=0x1f83d9abu;s->h[7]=0x5be0cd19u;
 s->total=0u;s->used=0u;s->state=1u;
}
int esp016_sha256_stream_v0_update(
 esp016_sha256_stream_v0_t *s,const uint8_t *p,uint16_t len)
{
 uint16_t i;
 if(s==(esp016_sha256_stream_v0_t *)0)return -1;
 if(s->state!=1u || (len!=0u && p==(const uint8_t *)0) ||
    s->total>1048576u ||
    (uint32_t)len>1048576u-s->total){
  s->state=3u;return -1;
 }
 for(i=0u;i<len;i++){
  s->block[s->used++]=p[i];
  if(s->used==64u){compress(s);s->used=0u;}
 }
 s->total+=(uint32_t)len;
 return 1;
}
int esp016_sha256_stream_v0_final(
 esp016_sha256_stream_v0_t *s,uint8_t digest[32])
{
 uint32_t bits;
 uint8_t i;
 if(s==(esp016_sha256_stream_v0_t *)0)return -1;
 if(s->state!=1u || digest==(uint8_t *)0){
  s->state=3u;return -1;
 }
 bits=s->total*8u; /* length <=1MiB: high 32 bits always zero */
 s->block[s->used++]=0x80u;
 if(s->used>56u){
  while(s->used<64u)s->block[s->used++]=0u;
  compress(s);s->used=0u;
 }
 while(s->used<60u)s->block[s->used++]=0u;
 s->block[60]=(uint8_t)(bits>>24);
 s->block[61]=(uint8_t)(bits>>16);
 s->block[62]=(uint8_t)(bits>>8);
 s->block[63]=(uint8_t)bits;
 compress(s);
 for(i=0u;i<8u;i++){
  uint32_t x=s->h[i];
  digest[i*4u]=(uint8_t)(x>>24);
  digest[i*4u+1u]=(uint8_t)(x>>16);
  digest[i*4u+2u]=(uint8_t)(x>>8);
  digest[i*4u+3u]=(uint8_t)x;
 }
 s->state=2u;s->used=0u;
 return 1;
}
int esp016_sha256_stream_v0_check(
 esp016_sha256_stream_v0_t *s,const uint8_t expected[32])
{
 uint8_t digest[32], mismatch=0u,i;
 if(s==(esp016_sha256_stream_v0_t *)0 ||
    expected==(const uint8_t *)0)return -1;
 if(esp016_sha256_stream_v0_final(s,digest)!=1)return -1;
 for(i=0u;i<32u;i++)mismatch|=(uint8_t)(digest[i]^expected[i]);
 if(mismatch!=0u){s->state=3u;return -1;}
 return 1;
}
