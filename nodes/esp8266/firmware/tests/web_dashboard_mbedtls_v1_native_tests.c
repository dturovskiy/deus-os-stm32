/* Native-only test server. Real pinned mbedTLS, loopback only, ephemeral
 * certificate/key supplied by the test runner. No device or RF access. */
#ifndef DEUS_DASH_MBEDTLS_LOOPBACK_TEST
#error "Native test must use loopback-only backend"
#endif
#ifdef ESP_PLATFORM
#error "Native test must not enter firmware"
#endif
#include "web_dashboard_mbedtls_v1.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static deus_dashboard_mbedtls_v1_t backend;
static deus_dashboard_tls_v1_t transport;
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"CHECK_FAIL line=%d %s\n",__LINE__,#x);exit(1);}}while(0)
static void wipe(void *p,size_t n){volatile uint8_t *q=p;while(n--)*q++=0;}
static size_t load(const char *path,uint8_t *p,size_t cap)
{
    FILE *f=fopen(path,"rb");size_t n;
    CHECK(f!=NULL);
    n=fread(p,1,cap,f);
    CHECK(n>0&&!ferror(f)&&fgetc(f)==EOF);
    CHECK(fclose(f)==0);
    return n;
}
static int zero(const void *p,size_t n)
{const uint8_t *q=p;while(n--)if(*q++)return 0;return 1;}
static uint32_t now_ms(void)
{
    struct timespec t;CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint32_t)((uint64_t)t.tv_sec*1000u+(unsigned)t.tv_nsec/1000000u);
}
int main(int argc,char **argv)
{
    uint8_t cert[DEUS_DASH_CERT_DER_MAX],key[DEUS_DASH_KEY_DER_MAX],wrong[DEUS_DASH_KEY_DER_MAX];
    /* Fixed NON-secret test fixture; production credentials are never fixed. */
    uint8_t secret[16]={0x12,0x34,0x56,0x78,0x90,0xab,0xcd,0xef,0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
    size_t cn,kn,wn;
    uint32_t ip=htonl(0x7f000001u);
    deus_dashboard_snapshot_v1_t snap;
    deus_dashboard_tls_ops_v1_t ops;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context rng;
    struct sockaddr_in address;
    socklen_t len=sizeof address;
    struct timespec delay={0,1000000};
    int flags,rc;
    char cmd;
    CHECK(argc==4);
    cn=load(argv[1],cert,sizeof cert);kn=load(argv[2],key,sizeof key);
    wn=load(argv[3],wrong,sizeof wrong);
    mbedtls_entropy_init(&entropy);mbedtls_ctr_drbg_init(&rng);
    CHECK(mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,
          (const unsigned char *)"deus-dashboard-native-test",26)==0);
#define PREP(c,n,k,m) deus_dashboard_mbedtls_v1_prepare(&backend,ip,c,n,k,m,mbedtls_ctr_drbg_random,&rng)
    CHECK(!PREP(cert,1,key,kn)&&zero(&backend,sizeof backend));
    CHECK(!PREP(cert,cn,wrong,wn)&&zero(&backend,sizeof backend));
    CHECK(!deus_dashboard_mbedtls_v1_prepare(&backend,0,cert,cn,key,kn,mbedtls_ctr_drbg_random,&rng));
    CHECK(!deus_dashboard_mbedtls_v1_prepare(&backend,htonl(0x7f000002u),cert,cn,key,kn,mbedtls_ctr_drbg_random,&rng));
    CHECK(!deus_dashboard_mbedtls_v1_prepare(&backend,ip,cert,cn,key,kn,NULL,NULL));
    CHECK(PREP(cert,cn,key,kn));
    CHECK(!PREP(cert,cn,key,kn));
    wipe(key,sizeof key);wipe(wrong,sizeof wrong);
    ops=deus_dashboard_mbedtls_v1_ops(&backend);
    CHECK(backend.listener<0&&backend.client<0);
    CHECK(ops.listen(ops.ctx,htonl(0x7f000002u))==0);
    CHECK(ops.handshake(ops.ctx)<0);
    CHECK(ops.read(ops.ctx,cert,1)<0);
    CHECK(ops.write(ops.ctx,cert,1)<0);
    memset(&snap,0,sizeof snap);
    snap.ipv4=ip;snap.netmask=htonl(0xff000000u);snap.gateway=ip;snap.generation=1;snap.sta_state=4;
    snap.heap_min=55040;snap.network_stack_min=1504;snap.node_frames_received=857;snap.node_frames_replied=857;
    CHECK(deus_dashboard_tls_v1_start(&transport,&ops,&snap,secret));
    wipe(secret,sizeof secret);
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
    CHECK(deus_dashboard_mbedtls_v1_stop(&backend));
    mbedtls_ctr_drbg_free(&rng);mbedtls_entropy_free(&entropy);
    wipe(cert,sizeof cert);
    printf("NATIVE_MBEDTLS_SERVER_PASS checks=%u DEVICE_IO=NONE\n",checks);return 0;
}
