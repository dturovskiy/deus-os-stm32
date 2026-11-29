/* Native loopback test of generated identities with real SDK mbedTLS.
 * The only exported test artifact is the public DER certificate. */
#if !defined(DEUS_DASH_MBEDTLS_LOOPBACK_TEST) || defined(ESP_PLATFORM)
#error "Native loopback test only"
#endif
#include "web_dashboard_identity_v1.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/sha256.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static deus_dashboard_identity_v1_t identity;
static deus_dashboard_mbedtls_v1_t backend;
static deus_dashboard_tls_v1_t transport;
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"CHECK_FAIL line=%d %s\n",__LINE__,#x);exit(1);}}while(0)
static int zero(const void *p,size_t n)
{const uint8_t *q=p;while(n--)if(*q++)return 0;return 1;}
static int fail_rng(void *ctx,unsigned char *p,size_t n)
{(void)ctx;memset(p,0xa5,n);return -1;}
static int flat_rng(void *ctx,unsigned char *p,size_t n)
{(void)ctx;memset(p,0xa5,n);return 0;}
static uint32_t now_ms(void)
{
    struct timespec t;CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint32_t)((uint64_t)t.tv_sec*1000u+(unsigned)t.tv_nsec/1000000u);
}
int main(int argc,char **argv)
{
    uint8_t fp[32],prior[32];
    uint8_t secret[16]={0x12,0x34,0x56,0x78,0x90,0xab,0xcd,0xef,0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
    uint32_t ip=htonl(0x7f000001u);
    uint64_t utc=(uint64_t)time(NULL);
    deus_dashboard_snapshot_v1_t snap={0};
    deus_dashboard_tls_ops_v1_t ops;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context rng;
    struct sockaddr_in address;
    socklen_t len=sizeof address;
    struct timespec delay={0,1000000};
    FILE *f;int flags,rc;char cmd;
    CHECK(argc==2&&utc>UINT64_C(1577837100)&&utc<UINT64_C(4102358400));
    mbedtls_entropy_init(&entropy);mbedtls_ctr_drbg_init(&rng);
    CHECK(mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,
          (const unsigned char *)"dashboard-identity-native",25)==0);
#define GEN(a,g,t) deus_dashboard_identity_v1_generate(&identity,a,g,t,mbedtls_ctr_drbg_random,&rng)
#define PREP(a,g,t) deus_dashboard_identity_v1_prepare(&identity,&backend,a,g,t,mbedtls_ctr_drbg_random,&rng)
    CHECK(!GEN(0,1,utc)&&zero(&identity,sizeof identity));
    CHECK(!GEN(htonl(0xe0000001u),1,utc)&&zero(&identity,sizeof identity));
    CHECK(!GEN(ip,0,utc)&&zero(&identity,sizeof identity));
    CHECK(!GEN(ip,1,0)&&zero(&identity,sizeof identity));
    CHECK(!GEN(ip,1,UINT64_MAX)&&zero(&identity,sizeof identity));
    CHECK(!deus_dashboard_identity_v1_generate(&identity,ip,1,utc,fail_rng,NULL)&&zero(&identity,sizeof identity));
    CHECK(!deus_dashboard_identity_v1_generate(&identity,ip,1,utc,flat_rng,NULL)&&zero(&identity,sizeof identity));
    CHECK(GEN(ip,1,utc));
    CHECK(identity.ready&&identity.cert_len&&identity.key_len);
    CHECK(identity.not_before==utc-300u&&identity.not_after==utc+86400u);
    CHECK(mbedtls_sha256_ret(identity.cert,identity.cert_len,fp,0)==0&&!memcmp(fp,identity.fingerprint,32));
    CHECK(zero(identity.key+identity.key_len,sizeof identity.key-identity.key_len));
    memcpy(prior,fp,32);
    CHECK(!PREP(ip,2,utc)&&zero(&identity,sizeof identity)&&zero(&backend,sizeof backend));
    CHECK(GEN(ip,1,utc)&&memcmp(prior,identity.fingerprint,32));
    CHECK(!PREP(htonl(0x7f000002u),1,utc)&&zero(&identity,sizeof identity));
    CHECK(GEN(ip,1,utc));
    CHECK(!PREP(ip,1,utc-301u)&&zero(&identity,sizeof identity));
    CHECK(GEN(ip,1,utc));
    CHECK(!PREP(ip,1,utc+86400u)&&zero(&identity,sizeof identity));
    CHECK(GEN(ip,1,utc));
    CHECK(!deus_dashboard_identity_v1_prepare(&identity,&backend,ip,1,utc,NULL,NULL)&&zero(&identity,sizeof identity));
    CHECK(GEN(ip,1,utc));
    CHECK(PREP(ip,1,utc)&&identity.ready&&identity.key_len==0&&zero(identity.key,sizeof identity.key));
    CHECK(backend.listener<0&&backend.client<0);
    CHECK(mbedtls_sha256_ret(identity.cert,identity.cert_len,fp,0)==0&&!memcmp(fp,identity.fingerprint,32));
    f=fopen(argv[1],"wb");CHECK(f!=NULL);
    CHECK(fwrite(identity.cert,1,identity.cert_len,f)==identity.cert_len);
    CHECK(fclose(f)==0);
    deus_dashboard_identity_v1_close(&identity);CHECK(zero(&identity,sizeof identity));
    ops=deus_dashboard_mbedtls_v1_ops(&backend);
    snap.ipv4=ip;snap.netmask=htonl(0xff000000u);snap.gateway=ip;snap.generation=1;snap.sta_state=4;
    snap.heap_min=55040;snap.network_stack_min=1504;snap.node_frames_received=857;snap.node_frames_replied=857;
    CHECK(deus_dashboard_tls_v1_start(&transport,&ops,&snap,secret));
    memset(secret,0,sizeof secret);
    CHECK(getsockname(backend.listener,(struct sockaddr *)&address,&len)==0);
    CHECK(address.sin_addr.s_addr==ip&&address.sin_port!=0);
    flags=fcntl(STDIN_FILENO,F_GETFL,0);
    CHECK(flags>=0&&fcntl(STDIN_FILENO,F_SETFL,flags|O_NONBLOCK)==0);
    printf("LOOPBACK_PORT %u\n",(unsigned)ntohs(address.sin_port));fflush(stdout);
    for(;;){
        rc=(int)read(STDIN_FILENO,&cmd,1);
        if(rc==1){
            CHECK(cmd=='g');++snap.generation;
            CHECK(!deus_dashboard_tls_v1_poll(&transport,now_ms(),&snap));break;
        }
        CHECK(rc<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR));
        CHECK(deus_dashboard_tls_v1_poll(&transport,now_ms(),&snap));
        (void)nanosleep(&delay,NULL);
    }
    CHECK(zero(&backend,sizeof backend)&&zero(&transport,sizeof transport));
    mbedtls_ctr_drbg_free(&rng);mbedtls_entropy_free(&entropy);
    printf("NATIVE_MBEDTLS_SERVER_PASS identity_checks_and_polls=%u DEVICE_IO=NONE\n",checks);
    return 0;
}
