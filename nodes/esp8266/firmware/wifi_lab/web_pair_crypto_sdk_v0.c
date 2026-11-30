#include "web_pair_crypto_sdk_v0.h"
#include "esp_system.h"
#include "sodium/crypto_scalarmult_curve25519.h"
#include "sodium/crypto_kx.h"
#include "sodium/utils.h"
#include <string.h>
/* The SDK KX library uses X25519+BLAKE2b with client/server public key
 * transcript binding. This ephemeral KX is NOT peer-authenticated.
 * BENCH only: trusted physical USB/UART, no active wired attacker.
 * Neither side sends the derived password. */
int deus_web_pair_crypto_sdk_v0_derive_with_rng(const uint8_t peer[32],uint8_t pub[32],uint8_t psk[32],uint8_t dashboard_root[32],int (*rng)(void *,unsigned char *,size_t),void *ctx)
{
 static const uint8_t hex[]="0123456789abcdef";
 uint8_t sk[32]={0},rx[32],tx[32],any=0,diff=0;
 unsigned i;int ok=0;
 if(dashboard_root)sodium_memzero(dashboard_root,32);
 if(!peer||!pub||!psk)return 0;
 memset(pub,0,32);memset(psk,0,32);
 if(!rng||rng(ctx,sk,sizeof sk))goto done;
 /* Only catastrophic-source sanity checks, NOT an entropy estimate. */
 for(i=0;i<32u;i++){any|=sk[i];diff|=(uint8_t)(sk[i]^sk[0]);}
 if(!any||!diff)goto done;
 if(crypto_scalarmult_curve25519_base(pub,sk)!=0)goto done;
 if(crypto_kx_server_session_keys(rx,tx,pub,sk,peer)!=0)goto done;
 /* Host uses client TX, ESP uses server RX; 128-bit hex passphrase. */
 for(i=0;i<16u;i++){psk[2u*i]=hex[rx[i]>>4];psk[2u*i+1u]=hex[rx[i]&15u];}
 /* The opposite direction is reserved for a single Dashboard enrollment.
  * It is never the AP password and must be revoked on pairing abort. */
 if(dashboard_root)memcpy(dashboard_root,tx,32);
 ok=1;
done:
 sodium_memzero(sk,sizeof sk);sodium_memzero(rx,sizeof rx);sodium_memzero(tx,sizeof tx);
 if(!ok){sodium_memzero(pub,32);sodium_memzero(psk,32);}
 return ok;
}
static int sdk_random(void *ctx,unsigned char *p,size_t n)
{(void)ctx;esp_fill_random(p,n);return 0;}
int deus_web_pair_crypto_sdk_v0_derive_with_dashboard_root(const uint8_t peer[32],uint8_t pub[32],uint8_t psk[32],uint8_t root[32])
{return deus_web_pair_crypto_sdk_v0_derive_with_rng(peer,pub,psk,root,sdk_random,NULL);}
int deus_web_pair_crypto_sdk_v0_derive(const uint8_t peer[32],uint8_t pub[32],uint8_t psk[32])
{return deus_web_pair_crypto_sdk_v0_derive_with_dashboard_root(peer,pub,psk,NULL);}
