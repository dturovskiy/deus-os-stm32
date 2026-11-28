/* Pure dashboard request/response tests. TLS state is injected, never
 * evidence of handshake, certificate trust or a physical LAN listener. */
#include "web_dashboard_v1.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);exit(2);}}while(0)
static deus_dashboard_v1_t d;
static deus_dashboard_snapshot_v1_t snap;
static const char token[]="ZGV1czowMDAxMDIwMzA0MDUwNjA3MDgwOTBhMGIwYzBkMGUwZg==";
#define HOST "Host: 192.0.2.42\r\n"
#define AUTH "Authorization: Basic ZGV1czowMDAxMDIwMzA0MDUwNjA3MDgwOTBhMGIwYzBkMGUwZg==\r\n"
static const char good[]="GET /api/status HTTP/1.1\r\n" HOST AUTH "\r\n";
static uint32_t ip(unsigned a,unsigned b,unsigned c,unsigned e)
{
    uint8_t raw[]={a,b,c,e};uint32_t r;memcpy(&r,raw,4);return r;
}
static deus_dashboard_response_v1_t req(int tls,const char *p)
{return deus_dashboard_v1_request(&d,tls,(const uint8_t *)p,strlen(p),&snap);}
static void denied(int tls,const char *p,unsigned code)
{
    deus_dashboard_response_v1_t r=req(tls,p);
    C(r.status==code);
    C(!strstr(r.body,"192.0.2.")&&!strstr(r.body,token)&&!strstr(r.body,"node_frames_received"));
}
static int zero(const void *p,size_t n)
{const uint8_t *q=p;while(n--)if(*q++)return 0;return 1;}
int main(void)
{
    uint8_t key[16]={0};size_t i;
    C(!deus_dashboard_v1_init(&d,ip(192,0,2,42),key)&&zero(&d,sizeof d));
    for(i=0;i<sizeof key;i++)key[i]=(uint8_t)i;
    C(!deus_dashboard_v1_init(&d,0,key));
    C(deus_dashboard_v1_init(&d,ip(192,0,2,42),key));
    C(!memcmp(d.expected_basic,token,52)&&!strcmp(d.host,"192.0.2.42"));
    snap=(deus_dashboard_snapshot_v1_t){.ipv4=ip(192,0,2,42),.netmask=ip(255,255,255,0),
        .gateway=ip(192,0,2,1),.generation=1,.uptime_ms=12345,.heap_min=55040,
        .network_stack_min=1504,.node_frames_received=857,.node_frames_replied=857,
        .node_invalid_bytes=0,.sta_state=4};
    denied(0,good,403);denied(2,good,403);
    denied(1,"GET / HTTP/1.1\r\n" HOST "\r\n",401);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST "Authorization: Basic wrong\r\n\r\n",401);
    denied(1,"GET /api/status HTTP/1.1\r\n" AUTH "\r\n",403);
    denied(1,"GET /api/status HTTP/1.1\r\nHost: example.invalid\r\n" AUTH "\r\n",403);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST HOST AUTH "\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH AUTH "\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Origin: http://192.0.2.42\r\n\r\n",403);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Origin: https://evil.invalid\r\n\r\n",403);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Sec-Fetch-Site: cross-site\r\n\r\n",403);
    denied(1,"POST /api/join HTTP/1.1\r\n" HOST AUTH "\r\n",405);
    denied(1,"GET /api/control HTTP/1.1\r\n" HOST AUTH "\r\n",404);
    denied(1,"GET /api/status?password=x HTTP/1.1\r\n" HOST AUTH "\r\n",404);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Transfer-Encoding: chunked\r\n\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Content-Length: 1\r\n\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Content-Length: 0\r\nContent-Length: 0\r\n\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Upgrade: websocket\r\n\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "Expect: 100-continue\r\n\r\n",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH "\r\nx",400);
    denied(1,"GET /api/status HTTP/1.1\r\n" HOST AUTH " X: folded\r\n\r\n",400);
    for(i=0;i<strlen(good);i++)
        C(deus_dashboard_v1_frame((const uint8_t *)good,i)==0);
    C(deus_dashboard_v1_frame((const uint8_t *)good,strlen(good))==1);
    deus_dashboard_response_v1_t r=req(1,good);
    C(r.status==200&&!strcmp(r.content_type,"application/json"));
    C(strstr(r.body,"\"control\":false")&&strstr(r.body,"\"stm32_telemetry_available\":false"));
    C(strstr(r.body,"\"ipv4\":\"192.0.2.42\"")&&strstr(r.body,"\"min_heap_bytes\":55040"));
    C(strstr(r.body,"\"node_frames_received\":857")&&r.length==strlen(r.body));
    C(!strstr(r.body,token));
    r=req(1,"GET / HTTP/1.1\r\nHost: 192.0.2.42:443\r\n" AUTH "Sec-Fetch-Site: none\r\n\r\n");
    C(r.status==200&&strstr(r.body,"DEUS OS")&&strstr(r.body,"192.0.2.42")&&strstr(r.body,"55040")&&!strstr(r.body,token));
    snap.heap_min=UINT32_MAX;snap.network_stack_min=UINT32_MAX;snap.uptime_ms=UINT32_MAX;
    snap.node_frames_received=snap.node_frames_replied=snap.node_invalid_bytes=UINT32_MAX;
    C(req(1,"GET / HTTP/1.1\r\n" HOST AUTH "\r\n").status==200);
    C(req(1,good).status==200);
    snap.sta_state=5;denied(1,good,503);snap.sta_state=4;
    snap.ipv4=ip(192,0,2,43);denied(1,good,503);snap.ipv4=d.ipv4;
    snap.generation=0;denied(1,good,503);snap.generation=1;
    snap.gateway=0;denied(1,good,503);snap.gateway=ip(192,0,2,1);
    char huge[DEUS_DASHBOARD_HEADER_MAX+2];
    memset(huge,'x',sizeof huge);huge[sizeof huge-1]=0;denied(1,huge,413);
    C(deus_dashboard_v1_frame((const uint8_t *)huge,DEUS_DASHBOARD_HEADER_MAX)==-2);
    /* Every credential byte mutation must fail, even after a successful auth. */
    for(i=0;i<52;i++){
        char bad[sizeof good];memcpy(bad,good,sizeof good);
        size_t at=(size_t)(strstr(good,token)-good)+i;
        bad[at]=bad[at]=='A'?'B':'A';denied(1,bad,401);
    }
    /* Bounded deterministic binary malformed-input sweep: never admit without
       complete exact Host and credential. ASan/UBSan covers parser bounds. */
    uint32_t prng=1;
    for(i=0;i<12000;i++){
        uint8_t b[128];size_t n=i%sizeof b;
        for(size_t j=0;j<n;j++){prng=prng*1664525u+1013904223u;b[j]=(uint8_t)(prng>>24);}
        r=deus_dashboard_v1_request(&d,1,b,n,&snap);
        C(r.status!=200);
    }
    deus_dashboard_v1_close(&d);C(zero(&d,sizeof d));denied(1,good,403);
    printf("DASHBOARD_CORE_READONLY_AUTH_AND_BOUNDS_PASS checks=%u TLS_TRANSPORT=NOT_TESTED DEVICE_IO=NONE\n",checks);
    return 0;
}
