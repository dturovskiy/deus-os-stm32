#include "web_dashboard_admission_v1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/version.h"
#include <string.h>
#if MBEDTLS_VERSION_NUMBER != 0x02100500
#error "Requalify dashboard admission against changed mbedTLS"
#endif
static void wipe(void *p,size_t n)
{volatile uint8_t *q=p;while(n--)*q++=0;}
static int equal(const uint8_t *a,const uint8_t *b,size_t n)
{uint8_t d=0;while(n--)d|=*a++^*b++;return d==0;}
static int lease(const deus_dashboard_snapshot_v1_t *s)
{return s&&s->sta_state==4&&s->ipv4&&s->ipv4!=UINT32_MAX&&s->generation&&s->netmask&&s->gateway;}
static int entropy_cb(void *ctx,unsigned char *p,size_t n)
{
    deus_dashboard_admission_v1_t *d=ctx;
    uint8_t digest[32],diff=0;size_t i;
    if(!d||!p||n!=DEUS_DASH_ADMIT_ENTROPY_BYTES||d->rng_failed||!d->entropy)goto fail;
    memset(p,0,n);
    if(d->entropy(d->entropy_ctx,p,n))goto fail;
    /* Catastrophic-source checks only; not an entropy estimate. */
    for(i=1;i<n;i++)diff|=p[i]^p[0];
    if(!diff||equal(p,p+n/2u,n/2u)||mbedtls_sha256_ret(p,n,digest,0)||
       (d->entropy_seen&&equal(digest,d->previous_entropy_digest,32)))goto fail;
    memcpy(d->previous_entropy_digest,digest,32);d->entropy_seen=1;
    wipe(digest,sizeof digest);return 0;
fail:
    if(p&&n)wipe(p,n);
    wipe(digest,sizeof digest);
    if(d)d->rng_failed=1;
    return MBEDTLS_ERR_CTR_DRBG_ENTROPY_SOURCE_FAILED;
}
static int random_cb(void *ctx,unsigned char *p,size_t n)
{
    deus_dashboard_admission_v1_t *d=ctx;int rc;
    if(!d||!d->rng_initialized||d->rng_failed||!p||!n)rc=MBEDTLS_ERR_CTR_DRBG_ENTROPY_SOURCE_FAILED;
    else rc=mbedtls_ctr_drbg_random(&d->rng,p,n);
    if(rc){if(d)d->rng_failed=1;if(p&&n)wipe(p,n);}
    return rc;
}
int deus_dashboard_admission_v1_stop(deus_dashboard_admission_v1_t *d)
{
    int a,b;if(!d)return 0;
    a=deus_dashboard_tls_v1_stop(&d->transport);
    b=deus_dashboard_mbedtls_v1_stop(&d->backend);
    if(d->rng_initialized)mbedtls_ctr_drbg_free(&d->rng);
    wipe(d,sizeof *d);return a&&b;
}
static int tick(deus_dashboard_admission_v1_t *d,const deus_dashboard_snapshot_v1_t *s,
    uint32_t now,int qualified,uint64_t *utc)
{
    uint32_t delta=now-d->last_ms;
    if(qualified!=1||d->rng_failed||!lease(s)||s->ipv4!=d->identity.ipv4||
       s->generation!=d->identity.generation||s->netmask!=d->netmask||
       s->gateway!=d->gateway||delta>DEUS_DASH_ADMIT_MAX_GAP_MS||
       d->elapsed_ms>DEUS_DASH_ID_VALID_SECONDS*1000u||
       delta>DEUS_DASH_ID_VALID_SECONDS*1000u-d->elapsed_ms)return 0;
    d->elapsed_ms+=delta;d->last_ms=now;
    *utc=d->anchor_utc+d->elapsed_ms/1000u;
    if(*utc>=d->identity.not_after)return 0;
    if(d->phase==DEUS_DASH_ADMIT_ENROLL&&d->elapsed_ms>=DEUS_DASH_ADMIT_WAIT_MS)return 0;
    return 1;
}
int deus_dashboard_admission_v1_begin(deus_dashboard_admission_v1_t *d,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,uint64_t utc,
    int qualified,deus_dashboard_rng_v1_t entropy,void *ctx)
{
    static const uint8_t personal[]="DEUS Dashboard activation V1";
    if(!d||d->phase!=DEUS_DASH_ADMIT_OFF)return 0;
    if(qualified!=1||!entropy||!lease(s)||utc<UINT64_C(1577837100)||
       utc>=UINT64_C(4102358400))return 0;
    wipe(d,sizeof *d);d->entropy=entropy;d->entropy_ctx=ctx;
    mbedtls_ctr_drbg_init(&d->rng);d->rng_initialized=1;
    mbedtls_ctr_drbg_set_entropy_len(&d->rng,DEUS_DASH_ADMIT_ENTROPY_BYTES);
    if(mbedtls_ctr_drbg_seed(&d->rng,entropy_cb,d,personal,sizeof personal-1u))goto fail;
    mbedtls_ctr_drbg_set_reseed_interval(&d->rng,DEUS_DASH_ADMIT_RESEED_CALLS);
    if(!deus_dashboard_identity_v1_generate(&d->identity,s->ipv4,s->generation,utc,random_cb,d))goto fail;
    d->anchor_utc=utc;d->last_ms=now;d->netmask=s->netmask;d->gateway=s->gateway;
    d->phase=DEUS_DASH_ADMIT_ENROLL;return 1;
fail:
    (void)deus_dashboard_admission_v1_stop(d);return 0;
}
int deus_dashboard_admission_v1_public(const deus_dashboard_admission_v1_t *d,
    const uint8_t **cert,size_t *n,const uint8_t **fp)
{
    if(cert)*cert=NULL;
    if(n)*n=0;
    if(fp)*fp=NULL;
    if(!d||!cert||!n||!fp||d->phase!=DEUS_DASH_ADMIT_ENROLL||!d->identity.ready)return 0;
    *cert=d->identity.cert;*n=d->identity.cert_len;*fp=d->identity.fingerprint;
    return 1;
}
int deus_dashboard_admission_v1_confirm(deus_dashboard_admission_v1_t *d,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified,
    const uint8_t fp[32],uint8_t secret[DEUS_DASHBOARD_SECRET_BYTES])
{
    uint64_t utc;int ok=0;
    deus_dashboard_tls_ops_v1_t ops;
    if(d&&d->phase==DEUS_DASH_ADMIT_ENROLL){
        if(fp&&secret&&tick(d,s,now,qualified,&utc)&&equal(fp,d->identity.fingerprint,32)&&
           deus_dashboard_identity_v1_prepare(&d->identity,&d->backend,s->ipv4,
                s->generation,utc,random_cb,d)){
            ops=deus_dashboard_mbedtls_v1_ops(&d->backend);
            ok=deus_dashboard_tls_v1_start(&d->transport,&ops,s,secret);
            if(ok)d->phase=DEUS_DASH_ADMIT_ACTIVE;
        }
        if(!ok)(void)deus_dashboard_admission_v1_stop(d);
    }
    if(secret)wipe(secret,DEUS_DASHBOARD_SECRET_BYTES);
    return ok;
}
int deus_dashboard_admission_v1_poll(deus_dashboard_admission_v1_t *d,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified)
{
    uint64_t utc;
    if(!d||d->phase==DEUS_DASH_ADMIT_OFF)return 0;
    if(!tick(d,s,now,qualified,&utc))goto stop;
    if(d->phase==DEUS_DASH_ADMIT_ENROLL)return 1;
    if(d->phase==DEUS_DASH_ADMIT_ACTIVE&&
       deus_dashboard_tls_v1_poll(&d->transport,now,s)&&!d->rng_failed)return 1;
stop:
    (void)deus_dashboard_admission_v1_stop(d);return 0;
}
