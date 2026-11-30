#include "web_setup_v0.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned count;
#define CHECK(x) do {++count;if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
typedef struct{int ap,http,stop_ap,stop_http;int fail_ap,fail_http,fail_stop_ap,fail_stop_http,ready;} mock_t;
static int ap(void *p,const uint8_t *key,size_t n){mock_t *m=p;++m->ap;return !m->fail_ap&&key&&n>=16;}
static int http(void *p){mock_t *m=p;++m->http;return !m->fail_http;}
static int sap(void *p){mock_t *m=p;++m->stop_ap;return !m->fail_stop_ap;}
static int sh(void *p){mock_t *m=p;++m->stop_http;return !m->fail_stop_http;}
static int ready(void *p){return ((mock_t *)p)->ready;}
static unsigned route(const char *s){return deus_web_v0_request((const uint8_t *)s,strlen(s)).status;}
int main(void){
    /* Synthetic key, never used on a real AP. */
    const uint8_t key[]="synthetic-only-test-key";
    mock_t m={0};deus_web_v0_t w;deus_web_ops_v0_t ops={&m,ap,sap,http,sh,NULL};
    deus_web_v0_init(&w,&ops);CHECK(w.state==DEUS_WEB_OFF);CHECK(m.ap==0);
    CHECK(!deus_web_v0_start(&w,key,8,0));CHECK(m.ap==0);
    CHECK(deus_web_v0_start(&w,key,sizeof(key)-1,0xfffffff0u));
    CHECK(w.state==DEUS_WEB_ACTIVE&&m.ap==1&&m.http==1);
    CHECK(!deus_web_v0_start(&w,key,sizeof(key)-1,0));CHECK(m.ap==1);
    deus_web_v0_poll(&w,0xfffffff0u+DEUS_WEB_V0_TTL_MS-1u);CHECK(w.state==DEUS_WEB_ACTIVE);
    deus_web_v0_poll(&w,0xfffffff0u+DEUS_WEB_V0_TTL_MS);CHECK(w.state==DEUS_WEB_OFF&&m.stop_ap==1&&m.stop_http==1);
    deus_web_v0_poll(&w,999999u);CHECK(m.stop_ap==1);CHECK(deus_web_v0_stop(&w)&&m.stop_ap==1);
    m.fail_ap=1;CHECK(!deus_web_v0_start(&w,key,sizeof(key)-1,0));CHECK(w.state==DEUS_WEB_OFF&&m.stop_ap==2&&m.http==1);
    m.fail_ap=0;m.fail_http=1;CHECK(!deus_web_v0_start(&w,key,sizeof(key)-1,0));CHECK(w.state==DEUS_WEB_OFF&&m.stop_ap==3);
    m.fail_http=0;m.fail_stop_http=1;CHECK(deus_web_v0_start(&w,key,sizeof(key)-1,0));
    CHECK(!deus_web_v0_stop(&w));CHECK(w.state==DEUS_WEB_FAULT&&m.stop_ap==4);
    CHECK(!deus_web_v0_start(&w,key,sizeof(key)-1,0));
    deus_web_v0_poll(&w,999999u);CHECK(m.stop_ap==4);
    m.fail_stop_http=0;CHECK(deus_web_v0_stop(&w));CHECK(w.state==DEUS_WEB_OFF);
    CHECK(route("GET / HTTP/1.1\r\nHost: 192.168.4.1\r\n\r\n")==200);
    CHECK(route("GET /api/status HTTP/1.0\r\n\r\n")==200);
    CHECK(route("GET /admin HTTP/1.1\r\n\r\n")==404);
    CHECK(route("GET /?password=notreal HTTP/1.1\r\n\r\n")==404);
    CHECK(route("POST / HTTP/1.1\r\n\r\n")==405);
    CHECK(route("GET / HTTP/1.1\r\nContent-Length: 0\r\n\r\n")==400);
    CHECK(route("GET / HTTP/1.1\r\nTrAnSfEr-EnCoDiNg: chunked\r\n\r\n")==400);
    CHECK(route("GET / HTTP/1.1\r\nUpgrade: websocket\r\n\r\n")==400);
    CHECK(route("GET / HTTP/1.1\r\n\r\nX")==400);
    CHECK(route("GET / HTTP/1.1\r\n")==400);
    CHECK(route("GET / HTTP/1.1\n\n")==400);
    CHECK(route("GET / HTTP/2.0\r\n\r\n")==400);
    CHECK(route("GET / HTTP/1.1\r\n Host: x\r\n\r\n")==400);
    uint8_t big[1025]={0};CHECK(deus_web_v0_request(big,sizeof(big)).status==413);
    CHECK(deus_web_v0_request(NULL,0).status==400);
    /* Async DHCP/netif readiness: never bind before ready, no retry. */
    memset(&m,0,sizeof(m));ops.ap_ready=ready;deus_web_v0_init(&w,&ops);
    CHECK(deus_web_v0_start(&w,key,sizeof(key)-1,100u));CHECK(w.state==DEUS_WEB_STARTING&&m.http==0);
    deus_web_v0_poll(&w,101u);CHECK(w.state==DEUS_WEB_STARTING&&m.http==0);
    m.ready=1;deus_web_v0_poll(&w,102u);CHECK(w.state==DEUS_WEB_ACTIVE&&m.http==1);
    deus_web_v0_poll(&w,100u+DEUS_WEB_V0_TTL_MS);CHECK(w.state==DEUS_WEB_OFF&&m.stop_ap==1);
    m.ready=0;CHECK(deus_web_v0_start(&w,key,sizeof(key)-1,0xfffffff0u));
    deus_web_v0_poll(&w,0xfffffff0u+DEUS_WEB_V0_START_MS);CHECK(w.state==DEUS_WEB_OFF&&m.http==1&&m.stop_ap==2);
    CHECK(deus_web_v0_start(&w,key,sizeof(key)-1,0));m.ready=-1;deus_web_v0_poll(&w,1);CHECK(w.state==DEUS_WEB_OFF&&m.stop_ap==3);
    m.ready=1;m.fail_http=1;CHECK(deus_web_v0_start(&w,key,sizeof(key)-1,0));deus_web_v0_poll(&w,1);CHECK(w.state==DEUS_WEB_OFF&&m.stop_ap==4);
    printf("WEB_V0_CORE %u CHECKS PASS; DEVICE_IO=NONE\n",count);return 0;
}
