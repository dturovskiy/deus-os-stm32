/* ESP01-016 source-only freestanding SHA-256 target native KAT.
 * Files passed by owner-controlled Mac native command; no device use.
 */
#include "kernel/esp016_sha256_stream_v0.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TEST(x) do {if(!(x)){fprintf(stderr,"SHA256_FAIL_LINE_%d: %s\n",__LINE__,#x);return 2;}}while(0)
static const uint8_t empty_sha[32]={
 0xe3,0xb0,0xc4,0x42,0x98,0xfc,0x1c,0x14,
 0x9a,0xfb,0xf4,0xc8,0x99,0x6f,0xb9,0x24,
 0x27,0xae,0x41,0xe4,0x64,0x9b,0x93,0x4c,
 0xa4,0x95,0x99,0x1b,0x78,0x52,0xb8,0x55};
static const uint8_t abc_sha[32]={
 0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,
 0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
 0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,
 0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
static const uint8_t million_a_sha[32]={
 0xcd,0xc7,0x6e,0x5c,0x99,0x14,0xfb,0x92,
 0x81,0xa1,0xc7,0xe2,0x84,0xd7,0x3e,0x67,
 0xf1,0x80,0x9a,0x48,0xa4,0x97,0x20,0x0e,
 0x04,0x6d,0x39,0xcc,0xc7,0x11,0x2c,0xd0};
static const uint8_t stub_sha[32]={
 0x91,0xc0,0xfb,0xcc,0x69,0x51,0xd8,0xc1,
 0xe9,0x0f,0xaa,0x3d,0x85,0x5a,0xb8,0xdb,
 0x73,0xdf,0xa9,0x3e,0x6a,0x1e,0x76,0x9a,
 0x9a,0xff,0x64,0x50,0x48,0x40,0xb7,0x41};
static const uint8_t app_sha[32]={
 0x54,0x1f,0xb4,0xf3,0xa1,0x02,0x68,0x56,
 0x11,0xe8,0x39,0xa2,0x1f,0x68,0x90,0x98,
 0x39,0x2c,0x74,0x54,0x2e,0xdc,0x53,0xb8,
 0x8c,0x41,0x28,0xeb,0x2f,0xe8,0x20,0x70};
static int file_hash(const char *path,uint32_t expected_size,const uint8_t *expected,uint16_t step)
{
 uint8_t b[64];
 esp016_sha256_stream_v0_t s;
 FILE *f=fopen(path,"rb");
 uint32_t seen=0u;
 TEST(f!=0);TEST(step>=1u && step<=64u);
 esp016_sha256_stream_v0_init(&s);
 for(;;){
  size_t n=fread(b,1,step,f);
  if(n==0u)break;
  seen+=(uint32_t)n;
  TEST(seen<=expected_size);
  TEST(esp016_sha256_stream_v0_update(&s,b,(uint16_t)n)==1);
 }
 TEST(ferror(f)==0);
 TEST(fclose(f)==0);
 TEST(seen==expected_size);
 TEST(esp016_sha256_stream_v0_check(&s,expected)==1);
 TEST(s.state==2u && s.total==expected_size);
 TEST(esp016_sha256_stream_v0_update(&s,b,1)<0 && s.state==3u);
 return 0;
}
int main(int argc,char **argv)
{
 esp016_sha256_stream_v0_t s;
 uint8_t digest[32],buf[64],mut[32];
 uint32_t i;
 TEST(argc==3);
 esp016_sha256_stream_v0_init(&s);
 TEST(esp016_sha256_stream_v0_check(&s,empty_sha)==1);
 puts("SHA256_KAT_EMPTY=PASS");
 esp016_sha256_stream_v0_init(&s);
 TEST(esp016_sha256_stream_v0_update(&s,(const uint8_t *)"abc",3u)==1);
 TEST(esp016_sha256_stream_v0_final(&s,digest)==1);
 TEST(memcmp(digest,abc_sha,32)==0);
 TEST(esp016_sha256_stream_v0_final(&s,digest)<0);
 puts("SHA256_KAT_ABC_AND_DOUBLE_FINAL_DENIED=PASS");
 esp016_sha256_stream_v0_init(&s);
 memset(buf,'a',64);
 for(i=0u;i<15625u;i++)TEST(esp016_sha256_stream_v0_update(&s,buf,64u)==1);
 TEST(esp016_sha256_stream_v0_check(&s,million_a_sha)==1);
 puts("SHA256_KAT_MILLION_A_1000000_BYTES=PASS");
 esp016_sha256_stream_v0_init(&s);
 TEST(esp016_sha256_stream_v0_update(&s,buf,1u)==1);
 TEST(esp016_sha256_stream_v0_update(&s,0,1u)<0 && s.state==3u);
 puts("SHA256_NULL_INPUT_STICKY_DENIAL=PASS");
 esp016_sha256_stream_v0_init(&s);
 TEST(esp016_sha256_stream_v0_update(&s,(const uint8_t *)"abc",3u)==1);
 memcpy(mut,abc_sha,32);mut[20]^=1u;
 TEST(esp016_sha256_stream_v0_check(&s,mut)<0 && s.state==3u);
 puts("SHA256_WRONG_PINNED_DIGEST_STICKY_DENIAL=PASS");
 TEST(!file_hash(argv[1],8712u,stub_sha,1u));
 TEST(!file_hash(argv[1],8712u,stub_sha,7u));
 TEST(!file_hash(argv[1],8712u,stub_sha,40u));
 puts("SHA256_GENUINE_ESPT0OL_8266_STUB_8712B_SPLIT1_7_40=PASS");
 TEST(!file_hash(argv[2],436448u,app_sha,40u));
 puts("SHA256_GENUINE_PINNED_ESP_WIFI_APP436448B=PASS");
 puts("ESP016_FREESTANDING_SHA256_NATIVE_OFFLINE=PASS_NO_DEVICE");
 return 0;
}
