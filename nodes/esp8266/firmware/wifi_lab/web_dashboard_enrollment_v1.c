#include "web_dashboard_enrollment_v1.h"
#include "mbedtls/md.h"
#include "mbedtls/version.h"
#include <string.h>
#if MBEDTLS_VERSION_NUMBER != 0x02100500
#error "Requalify dashboard enrollment against changed mbedTLS"
#endif
static void wipe(void *p,size_t n)
{volatile uint8_t *q=p;while(n--)*q++=0;}
static int equal(const uint8_t *a,const uint8_t *b,size_t n)
{uint8_t d=0;while(n--)d|=*a++^*b++;return d==0;}
static int nonflat(const uint8_t *p,size_t n)
{uint8_t diff=0;size_t i;for(i=1;i<n;i++)diff|=p[i]^p[0];return diff!=0;}
static int lease(const deus_dashboard_snapshot_v1_t *s)
{return s&&s->sta_state==4&&s->ipv4&&s->ipv4!=UINT32_MAX&&s->netmask&&s->gateway&&s->generation;}
static void encode_lease(uint8_t out[16],const deus_dashboard_snapshot_v1_t *s)
{
    memcpy(out,&s->ipv4,4);memcpy(out+4,&s->netmask,4);memcpy(out+8,&s->gateway,4);
    out[12]=(uint8_t)(s->generation>>24);out[13]=(uint8_t)(s->generation>>16);
    out[14]=(uint8_t)(s->generation>>8);out[15]=(uint8_t)s->generation;
}
static int pending(const deus_dashboard_enrollment_v1_t *e,const deus_dashboard_snapshot_v1_t *s,
    uint32_t now,int qualified)
{
    uint8_t b[16];
    if(qualified!=1||!lease(s)||(uint32_t)(now-e->started_ms)>=DEUS_DASH_ADMIT_WAIT_MS)return 0;
    encode_lease(b,s);return equal(b,e->offer+16,16);
}
/* Exact fixed transcript: ASCII label (no NUL), offer32, UTC8, optional
 * fingerprint32. Separate labels for time, device receipt, host confirm,
 * and password. All HMAC outputs 32 bytes. */
static int tag(const deus_dashboard_enrollment_v1_t *e,const char *label,int fp,uint8_t out[32])
{
    uint8_t b[100];size_t n=strlen(label);int rc;
    if(n>28u)return 0;
    memcpy(b,label,n);memcpy(b+n,e->offer,32);n+=32;
    memcpy(b+n,e->utc_be,8);n+=8;
    if(fp){memcpy(b+n,e->proof,32);n+=32;}
    rc=mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),e->root,32,b,n,out);
    wipe(b,sizeof b);if(rc)wipe(out,32);return rc==0;
}
int deus_dashboard_enrollment_v1_stop(deus_dashboard_enrollment_v1_t *e)
{
    int ok;if(!e)return 0;
    ok=deus_dashboard_admission_v1_stop(&e->admission);wipe(e,sizeof *e);return ok;
}
int deus_dashboard_enrollment_v1_open(deus_dashboard_enrollment_v1_t *e,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified,
    deus_dashboard_rng_v1_t entropy,void *ctx,uint8_t root[32],uint8_t offer[32])
{
    int ok=0;
    if(offer)wipe(offer,32);
    if(e&&e->phase==DEUS_DASH_ENROLL_OFF&&root&&offer&&qualified==1&&entropy&&lease(s)&&nonflat(root,32)){
        wipe(e,sizeof *e);memcpy(e->root,root,32);
        if(!entropy(ctx,e->offer,16)&&nonflat(e->offer,16)){
            encode_lease(e->offer+16,s);memcpy(offer,e->offer,32);
            e->started_ms=now;e->phase=DEUS_DASH_ENROLL_TIME;ok=1;
        }else (void)deus_dashboard_enrollment_v1_stop(e);
    }
    if(root)wipe(root,32);
    return ok;
}
int deus_dashboard_enrollment_v1_time(deus_dashboard_enrollment_v1_t *e,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified,
    deus_dashboard_rng_v1_t entropy,void *ctx,const uint8_t message[40])
{
    uint8_t expected[32];uint64_t utc=0;unsigned i;int ok=0;
    const uint8_t *cert,*fp;size_t n;
    if(!e||e->phase!=DEUS_DASH_ENROLL_TIME)return 0;
    if(!message||!pending(e,s,now,qualified))goto done;
    memcpy(e->utc_be,message,8);
    if(!tag(e,"DEUS-DASH-V1/time",0,expected)||!equal(expected,message+8,32))goto done;
    for(i=0;i<8;i++)utc=(utc<<8)|e->utc_be[i];
    if(!deus_dashboard_admission_v1_begin(&e->admission,s,now,utc,qualified,entropy,ctx)||
       !deus_dashboard_admission_v1_public(&e->admission,&cert,&n,&fp))goto done;
    memcpy(e->proof,fp,32);
    if(!tag(e,"DEUS-DASH-V1/device",1,e->proof+32))goto done;
    e->phase=DEUS_DASH_ENROLL_CERT;ok=1;
done:
    wipe(expected,sizeof expected);
    if(!ok)(void)deus_dashboard_enrollment_v1_stop(e);
    return ok;
}
int deus_dashboard_enrollment_v1_certificate(const deus_dashboard_enrollment_v1_t *e,
    const uint8_t **cert,size_t *n,uint8_t proof[64])
{
    const uint8_t *fp;
    if(cert)*cert=NULL;
    if(n)*n=0;
    if(proof)wipe(proof,64);
    if(!e||!cert||!n||!proof||e->phase!=DEUS_DASH_ENROLL_CERT||
       !deus_dashboard_admission_v1_public(&e->admission,cert,n,&fp))return 0;
    memcpy(proof,e->proof,64);return 1;
}
int deus_dashboard_enrollment_v1_confirm(deus_dashboard_enrollment_v1_t *e,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified,const uint8_t confirmation[32])
{
    uint8_t expected[32],secret[32];int ok=0;
    if(!e||e->phase!=DEUS_DASH_ENROLL_CERT)return 0;
    if(confirmation&&pending(e,s,now,qualified)&&
       tag(e,"DEUS-DASH-V1/confirm",1,expected)&&equal(expected,confirmation,32)&&
       tag(e,"DEUS-DASH-V1/password",1,secret)&&
       deus_dashboard_admission_v1_confirm(&e->admission,s,now,qualified,e->proof,secret)){
        wipe(e->root,sizeof e->root);wipe(e->offer,sizeof e->offer);
        wipe(e->utc_be,sizeof e->utc_be);wipe(e->proof,sizeof e->proof);
        e->started_ms=0;e->phase=DEUS_DASH_ENROLL_ACTIVE;ok=1;
    }
    wipe(expected,sizeof expected);wipe(secret,sizeof secret);
    if(!ok)(void)deus_dashboard_enrollment_v1_stop(e);
    return ok;
}
int deus_dashboard_enrollment_v1_poll(deus_dashboard_enrollment_v1_t *e,
    const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified)
{
    if(!e||e->phase==DEUS_DASH_ENROLL_OFF)return 0;
    if(e->phase==DEUS_DASH_ENROLL_TIME&&pending(e,s,now,qualified))return 1;
    if((e->phase==DEUS_DASH_ENROLL_ACTIVE||
       (e->phase==DEUS_DASH_ENROLL_CERT&&pending(e,s,now,qualified)))&&
       deus_dashboard_admission_v1_poll(&e->admission,s,now,qualified))return 1;
    (void)deus_dashboard_enrollment_v1_stop(e);return 0;
}
