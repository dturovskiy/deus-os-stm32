/* Native SDK mbedTLS enrollment and transcript regression. Synthetic KX
 * root only. No RF, device or real credentials. */
#if !defined(DEUS_DASH_MBEDTLS_LOOPBACK_TEST) || defined(ESP_PLATFORM)
#error "Native loopback test only"
#endif
#include "web_dashboard_enrollment_v1.h"
#include "mbedtls/entropy.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
static deus_dashboard_enrollment_v1_t e;
static mbedtls_entropy_context entropy;
static unsigned checks,calls;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"CHECK_FAIL line=%d %s\n",__LINE__,#x);exit(1);}}while(0)
static int zero(const void *p,size_t n)
{const uint8_t *q=p;while(n--)if(*q++)return 0;return 1;}
static void fixture(uint8_t root[32])
{unsigned i;for(i=0;i<32;i++)root[i]=(uint8_t)(i+1u);}
static int rng(void *p,unsigned char *b,size_t n)
{++calls;return mbedtls_entropy_func(p,b,n);}
static int fixed_nonce(void *p,unsigned char *b,size_t n)
{size_t i;(void)p;CHECK(n==16);for(i=0;i<n;i++)b[i]=(uint8_t)i;return 0;}
static void hex(uint8_t *out,const char *in,size_t n)
{unsigned v;size_t i;for(i=0;i<n;i++){CHECK(sscanf(in+2*i,"%2x",&v)==1);out[i]=(uint8_t)v;}}
static void print_hex(const char *label,const uint8_t *p,size_t n)
{size_t i;printf("%s ",label);for(i=0;i<n;i++)printf("%02x",p[i]);puts("");fflush(stdout);}
static void read_hex(uint8_t *p,size_t n)
{char line[131];CHECK(2*n+2<=sizeof line);CHECK(fgets(line,sizeof line,stdin)!=NULL);CHECK(strlen(line)==2*n+1&&line[2*n]=='\n');hex(p,line,n);}
static void tag(const char *label,const uint8_t offer[32],const uint8_t time[8],
    const uint8_t *fp,uint8_t out[32])
{
    uint8_t root[32],msg[100];size_t n=strlen(label);fixture(root);
    memcpy(msg,label,n);memcpy(msg+n,offer,32);memcpy(msg+n+32,time,8);n+=40;
    if(fp){memcpy(msg+n,fp,32);n+=32;}
    CHECK(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),root,32,msg,n,out)==0);
    memset(root,0,sizeof root);
}
static void time_message(const uint8_t offer[32],uint8_t msg[40])
{hex(msg,"000000006b0cbc80",8);tag("DEUS-DASH-V1/time",offer,msg,NULL,msg+8);}
static void open_session(const deus_dashboard_snapshot_v1_t *s,uint32_t now,uint8_t offer[32])
{uint8_t root[32];fixture(root);CHECK(deus_dashboard_enrollment_v1_open(&e,s,now,1,rng,&entropy,root,offer));CHECK(zero(root,32));}
static uint32_t now_ms(void)
{
    struct timespec t;CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint32_t)((uint64_t)t.tv_sec*1000u+(unsigned)t.tv_nsec/1000000u);
}
int main(int argc,char **argv)
{
    deus_dashboard_snapshot_v1_t s={0},bad;
    uint8_t root[32],offer[32],msg[40],proof[64],expected[32],confirm[32],first[40];
    const uint8_t *cert;size_t len;unsigned i,before;
    (void)argv;
    s.ipv4=htonl(0x7f000001u);s.gateway=s.ipv4;s.netmask=htonl(0xff000000u);
    s.generation=7;s.sta_state=4;
    mbedtls_entropy_init(&entropy);
    fixture(root);CHECK(!deus_dashboard_enrollment_v1_open(&e,&s,0,0,rng,&entropy,root,offer)&&zero(root,32)&&zero(offer,32));
    fixture(root);CHECK(deus_dashboard_enrollment_v1_open(&e,&s,0,1,fixed_nonce,NULL,root,offer)&&zero(root,32));
    hex(expected,"000102030405060708090a0b0c0d0e0f7f000001ff0000007f00000100000007",32);
    CHECK(!memcmp(offer,expected,32));time_message(offer,msg);
    hex(expected,"515b2c6a7bc871b2ce45d6689210f5a15f730a98824c91bdb3678ee3e6b42eae",32);
    CHECK(!memcmp(msg+8,expected,32));
    CHECK(deus_dashboard_enrollment_v1_time(&e,&s,1,1,rng,&entropy,msg));
    CHECK(deus_dashboard_enrollment_v1_certificate(&e,&cert,&len,proof)&&len>0);
    CHECK(!e.admission.backend.initialized);
    CHECK(mbedtls_sha256_ret(cert,len,expected,0)==0&&!memcmp(expected,proof,32));
    tag("DEUS-DASH-V1/device",offer,msg,proof,expected);CHECK(!memcmp(expected,proof+32,32));
    tag("DEUS-DASH-V1/confirm",offer,msg,proof,confirm);
    CHECK(deus_dashboard_enrollment_v1_confirm(&e,&s,2,1,confirm)&&zero(e.root,32));
    CHECK(e.phase==DEUS_DASH_ENROLL_ACTIVE&&e.admission.backend.listener>=0);
    CHECK(!deus_dashboard_enrollment_v1_confirm(&e,&s,3,1,confirm));
    bad=s;bad.generation++;CHECK(!deus_dashboard_enrollment_v1_poll(&e,&bad,3,1)&&zero(&e,sizeof e));
    for(i=0;i<40;i++){
        open_session(&s,0,offer);time_message(offer,msg);msg[i]^=1;before=calls;
        CHECK(!deus_dashboard_enrollment_v1_time(&e,&s,1,1,rng,&entropy,msg)&&zero(&e,sizeof e)&&calls==before);
    }
    open_session(&s,0,offer);time_message(offer,first);CHECK(deus_dashboard_enrollment_v1_stop(&e));
    open_session(&s,0,offer);CHECK(!deus_dashboard_enrollment_v1_time(&e,&s,1,1,rng,&entropy,first)&&zero(&e,sizeof e));
    open_session(&s,UINT32_MAX-100u,offer);CHECK(deus_dashboard_enrollment_v1_poll(&e,&s,100,1));
    CHECK(!deus_dashboard_enrollment_v1_poll(&e,&s,59900,1)&&zero(&e,sizeof e));
    open_session(&s,0,offer);time_message(offer,msg);CHECK(deus_dashboard_enrollment_v1_time(&e,&s,59000,1,rng,&entropy,msg));
    CHECK(deus_dashboard_enrollment_v1_certificate(&e,&cert,&len,proof));tag("DEUS-DASH-V1/confirm",offer,msg,proof,confirm);
    CHECK(!deus_dashboard_enrollment_v1_confirm(&e,&s,60000,1,confirm)&&zero(&e,sizeof e));
    for(i=0;i<3;i++){
        open_session(&s,0,offer);time_message(offer,msg);CHECK(deus_dashboard_enrollment_v1_time(&e,&s,1,1,rng,&entropy,msg));
        CHECK(deus_dashboard_enrollment_v1_certificate(&e,&cert,&len,proof));tag("DEUS-DASH-V1/confirm",offer,msg,proof,confirm);
        if(i==0)confirm[7]^=1;
        bad=s;if(i==1)bad.netmask++;
        CHECK(!deus_dashboard_enrollment_v1_confirm(&e,&bad,2,i==2?0:1,confirm)&&zero(&e,sizeof e));
    }
    printf("DASHBOARD_ENROLLMENT_NATIVE_PASS checks=%u DEVICE_IO=NONE\n",checks);fflush(stdout);
    if(argc==2){
        /* Interactive native interop harness, public bytes only. */
        struct sockaddr_in addr;socklen_t addr_len=sizeof addr;
        struct timespec delay={0,1000000};int flags,rc;char cmd;
        open_session(&s,now_ms(),offer);print_hex("OFFER",offer,32);read_hex(msg,40);
        CHECK(deus_dashboard_enrollment_v1_time(&e,&s,now_ms(),1,rng,&entropy,msg));
        CHECK(deus_dashboard_enrollment_v1_certificate(&e,&cert,&len,proof));
        print_hex("CERT",cert,len);print_hex("PROOF",proof,64);read_hex(confirm,32);
        CHECK(deus_dashboard_enrollment_v1_confirm(&e,&s,now_ms(),1,confirm));
        CHECK(e.admission.backend.listener>=0&&zero(e.root,32));
        CHECK(getsockname(e.admission.backend.listener,(struct sockaddr *)&addr,&addr_len)==0);
        CHECK(addr.sin_addr.s_addr==s.ipv4&&addr.sin_port);
        flags=fcntl(STDIN_FILENO,F_GETFL,0);
        CHECK(flags>=0&&fcntl(STDIN_FILENO,F_SETFL,flags|O_NONBLOCK)==0);
        printf("LOOPBACK_PORT %u\n",(unsigned)ntohs(addr.sin_port));fflush(stdout);
        for(;;){
            rc=(int)read(STDIN_FILENO,&cmd,1);
            if(rc==1){CHECK(cmd=='g');++s.generation;
                CHECK(!deus_dashboard_enrollment_v1_poll(&e,&s,now_ms(),1));break;}
            CHECK(rc<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR));
            CHECK(deus_dashboard_enrollment_v1_poll(&e,&s,now_ms(),1));
            (void)nanosleep(&delay,NULL);
        }
        CHECK(zero(&e,sizeof e));
        puts("DASHBOARD_INTEROP_CONFIRMED_AND_REVOKED");fflush(stdout);
    }
    mbedtls_entropy_free(&entropy);return 0;
}
