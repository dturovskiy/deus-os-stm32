/* Native test of admission, time/lease revocation and real TLS backend.
 * Synthetic failing entropy sources are test-only; production requires
 * independent source qualification. No device IO. */
#if !defined(DEUS_DASH_MBEDTLS_LOOPBACK_TEST) || defined(ESP_PLATFORM)
#error "Native loopback test only"
#endif
#include "web_dashboard_admission_v1.h"
#include "mbedtls/entropy.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static deus_dashboard_admission_v1_t d;
static mbedtls_entropy_context entropy;
static unsigned checks,entropy_calls;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"CHECK_FAIL line=%d %s\n",__LINE__,#x);exit(1);}}while(0)
static int zero(const void *p,size_t n)
{const uint8_t *q=p;while(n--)if(*q++)return 0;return 1;}
static int good(void *p,unsigned char *b,size_t n)
{++entropy_calls;return mbedtls_entropy_func(p,b,n);}
static int fail(void *p,unsigned char *b,size_t n)
{(void)p;++entropy_calls;memset(b,0xa5,n);return -1;}
static int flat(void *p,unsigned char *b,size_t n)
{(void)p;++entropy_calls;memset(b,0xa5,n);return 0;}
static int halves(void *p,unsigned char *b,size_t n)
{size_t i;(void)p;++entropy_calls;for(i=0;i<n;i++)b[i]=(uint8_t)(i%(n/2u));return 0;}
static int repeat(void *p,unsigned char *b,size_t n)
{size_t i;(void)p;++entropy_calls;for(i=0;i<n;i++)b[i]=(uint8_t)i;return 0;}
static void synthetic_secret(uint8_t s[16])
{unsigned i;for(i=0;i<16;i++)s[i]=(uint8_t)(i+1u);}
static uint32_t now_ms(void)
{
    struct timespec t;CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint32_t)((uint64_t)t.tv_sec*1000u+(unsigned)t.tv_nsec/1000000u);
}
static void serve(const char *path)
{
    deus_dashboard_snapshot_v1_t s={0};
    uint8_t fp[32],secret[16]={0x12,0x34,0x56,0x78,0x90,0xab,0xcd,0xef,0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
    const uint8_t *cert,*fingerprint;size_t n;FILE *f;
    struct sockaddr_in addr;socklen_t len=sizeof addr;
    struct timespec delay={0,1000000};int flags,rc;char cmd;
    s.ipv4=htonl(0x7f000001u);s.gateway=s.ipv4;s.netmask=htonl(0xff000000u);
    s.generation=1;s.sta_state=4;s.heap_min=55040;s.network_stack_min=1504;
    s.node_frames_received=s.node_frames_replied=857;
    CHECK(deus_dashboard_admission_v1_begin(&d,&s,now_ms(),(uint64_t)time(NULL),1,good,&entropy));
    CHECK(deus_dashboard_admission_v1_public(&d,&cert,&n,&fingerprint));
    memcpy(fp,fingerprint,32);
    f=fopen(path,"wb");CHECK(f!=NULL);CHECK(fwrite(cert,1,n,f)==n);CHECK(fclose(f)==0);
    CHECK(deus_dashboard_admission_v1_confirm(&d,&s,now_ms(),1,fp,secret)&&zero(secret,sizeof secret));
    CHECK(getsockname(d.backend.listener,(struct sockaddr *)&addr,&len)==0);
    CHECK(addr.sin_addr.s_addr==s.ipv4&&addr.sin_port);
    flags=fcntl(STDIN_FILENO,F_GETFL,0);
    CHECK(flags>=0&&fcntl(STDIN_FILENO,F_SETFL,flags|O_NONBLOCK)==0);
    printf("LOOPBACK_PORT %u\n",(unsigned)ntohs(addr.sin_port));fflush(stdout);
    for(;;){
        rc=(int)read(STDIN_FILENO,&cmd,1);
        if(rc==1){CHECK(cmd=='g');++s.generation;
            CHECK(!deus_dashboard_admission_v1_poll(&d,&s,now_ms(),1));break;}
        CHECK(rc<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR));
        CHECK(deus_dashboard_admission_v1_poll(&d,&s,now_ms(),1));
        (void)nanosleep(&delay,NULL);
    }
    CHECK(zero(&d,sizeof d));
    printf("NATIVE_MBEDTLS_SERVER_PASS admission_checks_and_polls=%u DEVICE_IO=NONE\n",checks);
}
int main(int argc,char **argv)
{
    deus_dashboard_snapshot_v1_t s={0},bad;
    uint32_t now=UINT32_MAX-1000u;uint64_t utc=UINT64_C(1795996800);
    uint8_t fp[32],secret[16];
    const uint8_t *cert,*fingerprint;size_t len;unsigned calls,i;
    s.ipv4=htonl(0x7f000001u);s.gateway=s.ipv4;s.netmask=htonl(0xff000000u);
    s.generation=7;s.sta_state=4;
    mbedtls_entropy_init(&entropy);
#define BEGIN(t) deus_dashboard_admission_v1_begin(&d,&s,t,utc,1,good,&entropy)
#define POLL(t) deus_dashboard_admission_v1_poll(&d,&s,t,1)
#define CONFIRM(t) deus_dashboard_admission_v1_confirm(&d,&s,t,1,fp,secret)
    CHECK(!deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint)&&!cert&&!len&&!fingerprint);
    synthetic_secret(secret);CHECK(!CONFIRM(now)&&zero(secret,sizeof secret));
    CHECK(!deus_dashboard_admission_v1_begin(&d,&s,now,utc,0,good,&entropy)&&entropy_calls==0);
    CHECK(!deus_dashboard_admission_v1_begin(&d,&s,now,0,1,good,&entropy)&&entropy_calls==0);
    CHECK(!deus_dashboard_admission_v1_begin(&d,&s,now,utc,1,fail,NULL)&&zero(&d,sizeof d));
    CHECK(!deus_dashboard_admission_v1_begin(&d,&s,now,utc,1,flat,NULL)&&zero(&d,sizeof d));
    CHECK(!deus_dashboard_admission_v1_begin(&d,&s,now,utc,1,halves,NULL)&&zero(&d,sizeof d));
    CHECK(BEGIN(now)&&d.phase==DEUS_DASH_ADMIT_ENROLL&&!d.backend.initialized);
    CHECK(deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint)&&len&&cert);
    memcpy(fp,fingerprint,32);calls=entropy_calls;
    CHECK(!BEGIN(now)&&entropy_calls==calls);
    CHECK(POLL(now+1001u)&&d.elapsed_ms==1001u);
    CHECK(!POLL(now+1000u)&&zero(&d,sizeof d)); /* backward tick */
    CHECK(BEGIN(now));CHECK(!POLL(now+60000u)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));CHECK(!POLL(now+60001u)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));CHECK(!deus_dashboard_admission_v1_poll(&d,&s,now,0)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));bad=s;bad.generation++;
    CHECK(!deus_dashboard_admission_v1_poll(&d,&bad,now,1)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));bad=s;bad.gateway++;
    CHECK(!deus_dashboard_admission_v1_poll(&d,&bad,now,1)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));bad=s;bad.netmask++;
    CHECK(!deus_dashboard_admission_v1_poll(&d,&bad,now,1)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));CHECK(deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint));
    memcpy(fp,fingerprint,32);fp[0]^=1;synthetic_secret(secret);
    CHECK(!CONFIRM(now)&&zero(secret,sizeof secret)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));CHECK(deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint));
    memcpy(fp,fingerprint,32);memset(secret,0,16);
    CHECK(!CONFIRM(now)&&zero(&d,sizeof d));
    CHECK(BEGIN(now));CHECK(deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint));
    memcpy(fp,fingerprint,32);synthetic_secret(secret);
    CHECK(CONFIRM(now+1001u)&&zero(secret,sizeof secret)&&d.phase==DEUS_DASH_ADMIT_ACTIVE);
    CHECK(d.backend.listener>=0&&!d.identity.key_len&&zero(d.identity.key,sizeof d.identity.key));
    CHECK(!deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint));
    CHECK(POLL(now+1002u));bad=s;bad.sta_state=0;
    CHECK(!deus_dashboard_admission_v1_poll(&d,&bad,now+1003u,1)&&zero(&d,sizeof d));
    CHECK(BEGIN(0));CHECK(deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint));
    memcpy(fp,fingerprint,32);synthetic_secret(secret);CHECK(CONFIRM(0));
    for(i=1;i<1440u;i++)CHECK(POLL(i*60000u));
    CHECK(!POLL(86400000u)&&zero(&d,sizeof d)); /* exact expiry */
    CHECK(deus_dashboard_admission_v1_begin(&d,&s,0,utc,1,repeat,NULL));
    CHECK(deus_dashboard_admission_v1_public(&d,&cert,&len,&fingerprint));
    memcpy(fp,fingerprint,32);synthetic_secret(secret);CHECK(CONFIRM(0));
    /* Force the next TLS RNG request to reseed from the repeated source.
     * Invoke the configured callback to isolate DRBG failure, then poll. */
    mbedtls_ctr_drbg_set_reseed_interval(&d.rng,0);
    CHECK(d.backend.config.f_rng(d.backend.config.p_rng,fp,sizeof fp)!=0&&zero(fp,sizeof fp)&&d.rng_failed);
    CHECK(!POLL(1)&&zero(&d,sizeof d));
    CHECK(deus_dashboard_admission_v1_stop(&d)&&zero(&d,sizeof d));
    printf("DASHBOARD_ADMISSION_NATIVE_PASS checks=%u context_bytes=%zu DEVICE_IO=NONE\n",checks,sizeof d);fflush(stdout);
    CHECK(argc==1||argc==2);
    if(argc==2)serve(argv[1]);
    mbedtls_entropy_free(&entropy);
    return 0;
}
