#include "web_dashboard_identity_v1.h"
#include "mbedtls/version.h"
#include "mbedtls/ecp.h"
#include "mbedtls/oid.h"
#include "mbedtls/sha256.h"
#include <string.h>
#if MBEDTLS_VERSION_NUMBER != 0x02100500
#error "Requalify dashboard identity against the changed mbedTLS API"
#endif
#define UTC_MIN UINT64_C(1577836800) /* 2020-01-01 */
#define UTC_LIMIT UINT64_C(4102444800) /* 2100-01-01 */
static void wipe(void *p,size_t n)
{volatile uint8_t *q=p;while(n--)*q++=0;}
void deus_dashboard_identity_v1_close(deus_dashboard_identity_v1_t *d)
{if(d)wipe(d,sizeof *d);}
static int valid_ip(uint32_t ip)
{
    uint8_t a[4];memcpy(a,&ip,4);
    return a[0]!=0u&&a[0]<224u&&ip!=UINT32_MAX;
}
static void digits(char *p,unsigned v,unsigned n)
{while(n){p[--n]=(char)('0'+v%10u);v/=10u;}}
/* Bounded Gregorian UTC conversion, no platform time_t or locale. */
static int utc_text(uint64_t seconds,char out[15])
{
    static const unsigned md[]={31,28,31,30,31,30,31,31,30,31,30,31};
    uint32_t days,rem;unsigned year=1970,month=0,nd;
    if(seconds<UTC_MIN||seconds>=UTC_LIMIT)return 0;
    days=(uint32_t)(seconds/86400u);rem=(uint32_t)(seconds%86400u);
    for(;;){nd=365u+(year%4u==0u&&(year%100u!=0u||year%400u==0u));
        if(days<nd)break;
        days-=nd;year++;}
    for(month=0;month<12u;month++){
        nd=md[month]+(month==1u&&year%4u==0u&&(year%100u!=0u||year%400u==0u));
        if(days<nd)break;
        days-=nd;
    }
    if(month==12u)return 0;
    digits(out,year,4);digits(out+4,month+1u,2);digits(out+6,days+1u,2);
    digits(out+8,rem/3600u,2);digits(out+10,rem/60u%60u,2);
    digits(out+12,rem%60u,2);out[14]=0;return 1;
}
static int der_move(uint8_t *b,size_t cap,int n)
{
    if(n<=0||(size_t)n>cap)return 0;
    memmove(b,b+cap-(size_t)n,(size_t)n);
    wipe(b+n,cap-(size_t)n);return 1;
}
int deus_dashboard_identity_v1_generate(deus_dashboard_identity_v1_t *d,
    uint32_t ip,uint32_t generation,uint64_t utc,deus_dashboard_rng_v1_t rng,void *ctx)
{
    mbedtls_pk_context key;
    mbedtls_x509write_cert cert;
    mbedtls_mpi serial;
    uint8_t raw[16],san[8]={0x30,0x06,0x87,0x04,0,0,0,0};
    static const uint8_t eku[]={0x30,0x0a,0x06,0x08,0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x01};
    char start[15],end[15];unsigned i;uint8_t any=0,diff=0;int n,ok=0;
    if(!d)return 0;
    deus_dashboard_identity_v1_close(d);
    if(!valid_ip(ip)||!generation||!rng||utc<UTC_MIN+DEUS_DASH_ID_CLOCK_SKEW_SECONDS||
       utc>=UTC_LIMIT-DEUS_DASH_ID_VALID_SECONDS||
       !utc_text(utc-DEUS_DASH_ID_CLOCK_SKEW_SECONDS,start)||
       !utc_text(utc+DEUS_DASH_ID_VALID_SECONDS,end))return 0;
    mbedtls_pk_init(&key);mbedtls_x509write_crt_init(&cert);mbedtls_mpi_init(&serial);
    memset(raw,0,sizeof raw);
    if(rng(ctx,raw,sizeof raw))goto done;
    /* Catastrophic RNG sanity check, not an entropy qualification. */
    for(i=0;i<sizeof raw;i++){any|=raw[i];diff|=(uint8_t)(raw[i]^raw[0]);}
    if(!any||!diff)goto done;
    raw[0]&=0x7fu;raw[0]|=0x40u; /* positive nonzero 127-bit serial */
    if(mbedtls_mpi_read_binary(&serial,raw,sizeof raw)||
       mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))||
       mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key),rng,ctx))goto done;
    mbedtls_x509write_crt_set_version(&cert,MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&cert,MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&cert,&key);
    mbedtls_x509write_crt_set_issuer_key(&cert,&key);
    memcpy(san+4,&ip,4);
    if(mbedtls_x509write_crt_set_serial(&cert,&serial)||
       mbedtls_x509write_crt_set_subject_name(&cert,"CN=DEUS OS Dashboard")||
       mbedtls_x509write_crt_set_issuer_name(&cert,"CN=DEUS OS Dashboard")||
       mbedtls_x509write_crt_set_validity(&cert,start,end)||
       mbedtls_x509write_crt_set_basic_constraints(&cert,0,-1)||
       mbedtls_x509write_crt_set_key_usage(&cert,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)||
       mbedtls_x509write_crt_set_extension(&cert,MBEDTLS_OID_SUBJECT_ALT_NAME,
         MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME),0,san,sizeof san)||
       mbedtls_x509write_crt_set_extension(&cert,MBEDTLS_OID_EXTENDED_KEY_USAGE,
         MBEDTLS_OID_SIZE(MBEDTLS_OID_EXTENDED_KEY_USAGE),0,eku,sizeof eku))goto done;
    n=mbedtls_pk_write_key_der(&key,d->key,sizeof d->key);
    if(!der_move(d->key,sizeof d->key,n))goto done;
    d->key_len=(uint16_t)n;
    n=mbedtls_x509write_crt_der(&cert,d->cert,sizeof d->cert,rng,ctx);
    if(!der_move(d->cert,sizeof d->cert,n))goto done;
    d->cert_len=(uint16_t)n;
    if(mbedtls_sha256_ret(d->cert,d->cert_len,d->fingerprint,0))goto done;
    d->ipv4=ip;d->generation=generation;d->not_before=utc-DEUS_DASH_ID_CLOCK_SKEW_SECONDS;
    d->not_after=utc+DEUS_DASH_ID_VALID_SECONDS;d->ready=1;ok=1;
done:
    wipe(raw,sizeof raw);mbedtls_mpi_free(&serial);mbedtls_x509write_crt_free(&cert);
    mbedtls_pk_free(&key);
    if(!ok)deus_dashboard_identity_v1_close(d);
    return ok;
}
int deus_dashboard_identity_v1_prepare(deus_dashboard_identity_v1_t *d,
    deus_dashboard_mbedtls_v1_t *b,uint32_t ip,uint32_t generation,uint64_t utc,
    deus_dashboard_rng_v1_t rng,void *ctx)
{
    int ok=0;
    if(!d)return 0;
    if(d->ready==1&&d->key_len&&d->ipv4==ip&&d->generation==generation&&
       utc>=d->not_before&&utc<d->not_after)
        ok=deus_dashboard_mbedtls_v1_prepare(b,ip,d->cert,d->cert_len,
            d->key,d->key_len,rng,ctx);
    wipe(d->key,sizeof d->key);d->key_len=0;
    if(!ok)deus_dashboard_identity_v1_close(d);
    return ok;
}
