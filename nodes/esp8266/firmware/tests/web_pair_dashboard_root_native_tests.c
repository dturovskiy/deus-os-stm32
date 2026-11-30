/* Actual SDK libsodium known-answer test; entropy fixture ONLY in native test. */
#ifdef ESP_PLATFORM
#error "Native test only"
#endif
#include "web_pair_crypto_sdk_v0.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks,flat;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"CHECK_FAIL %d %s\n",__LINE__,#x);exit(1);}}while(0)
void esp_fill_random(void *p,size_t n)
{size_t i;uint8_t *b=p;for(i=0;i<n;i++)b[i]=flat?0x55u:(uint8_t)(i+1u);}
static void hex(uint8_t *out,const char *in,size_t n)
{unsigned v;size_t i;for(i=0;i<n;i++){CHECK(sscanf(in+2*i,"%2x",&v)==1);out[i]=(uint8_t)v;}}
static int zero(const uint8_t *p,size_t n){while(n--)if(*p++)return 0;return 1;}
int main(void)
{
    uint8_t peer[32],pub[32],psk[32],root[32],expected[32],legacy[32],legacy_psk[32];
    hex(peer,"5869aff450549732cbaaed5e5df9b30a6da31cb0e5742bad5ad4a1a768f1a67b",32);
    CHECK(deus_web_pair_crypto_sdk_v0_derive_with_dashboard_root(peer,pub,psk,root));
    hex(expected,"07a37cbc142093c8b755dc1b10e86cb426374ad16aa853ed0bdfc0b2b86d1c7c",32);
    CHECK(!memcmp(pub,expected,32));
    CHECK(!memcmp(psk,"085bc86e961e95484a9fbca057854fd7",32));
    hex(expected,"820e9f7350d81d769f898b2114847064170bb36709ca8916e9fed80f8f7239b9",32);
    CHECK(!memcmp(root,expected,32));
    CHECK(deus_web_pair_crypto_sdk_v0_derive(peer,legacy,legacy_psk));
    CHECK(!memcmp(legacy,pub,32)&&!memcmp(legacy_psk,psk,32));
    memset(peer,0,32);CHECK(!deus_web_pair_crypto_sdk_v0_derive_with_dashboard_root(peer,pub,psk,root));
    CHECK(zero(pub,32)&&zero(psk,32)&&zero(root,32));
    hex(peer,"5869aff450549732cbaaed5e5df9b30a6da31cb0e5742bad5ad4a1a768f1a67b",32);
    flat=1;CHECK(!deus_web_pair_crypto_sdk_v0_derive_with_dashboard_root(peer,pub,psk,root));
    CHECK(zero(pub,32)&&zero(psk,32)&&zero(root,32));
    puts("SDK_LIBSODIUM_DASHBOARD_ROOT_KNOWN_ANSWER_PASS DEVICE_IO=NONE");
    return 0;
}
