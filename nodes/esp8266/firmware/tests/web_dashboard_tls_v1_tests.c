/* Transport state-machine tests: mock backend, not TLS cryptography proof. */
#include "web_dashboard_tls_v1.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);exit(2);}}while(0)
#define HOST "Host: 192.0.2.42\r\n"
#define AUTH "Authorization: Basic ZGV1czowMDAxMDIwMzA0MDUwNjA3MDgwOTBhMGIwYzBkMGUwZg==\r\n"
static const char good[]="GET /api/status HTTP/1.1\r\n" HOST AUTH "\r\n";
static const char noauth[]="GET /api/status HTTP/1.1\r\n" HOST "\r\n";
static deus_dashboard_tls_v1_t d;
static deus_dashboard_snapshot_v1_t snap;
static struct {
    int listen_result,accept_result,hs_result,close_result,stop_result,read_error,write_error;
    unsigned listens,accepts,hs,reads,writes,closes,stops;
    uint32_t bind_ip;
    const char *input;size_t offset,chunk,outlen;
    char output[4096];
} m;
static int listen_cb(void *ctx,uint32_t ip){(void)ctx;++m.listens;m.bind_ip=ip;return m.listen_result;}
static int accept_cb(void *ctx){(void)ctx;++m.accepts;return m.accept_result;}
static int hs_cb(void *ctx){(void)ctx;++m.hs;return m.hs_result;}
static int read_cb(void *ctx,uint8_t *out,size_t n)
{
    size_t len;(void)ctx;++m.reads;
    if(m.read_error)return m.read_error;
    if(!m.input)return 0;
    len=strlen(m.input)-m.offset;
    if(len>n)len=n;
    if(len>m.chunk)len=m.chunk;
    memcpy(out,m.input+m.offset,len);m.offset+=len;return (int)len;
}
static int write_cb(void *ctx,const uint8_t *in,size_t n)
{
    (void)ctx;++m.writes;if(m.write_error)return m.write_error;
    if(n>m.chunk)n=m.chunk;
    C(m.outlen+n<sizeof m.output);memcpy(m.output+m.outlen,in,n);
    m.outlen+=n;m.output[m.outlen]=0;return (int)n;
}
static int close_cb(void *ctx){(void)ctx;++m.closes;return m.close_result;}
static int stop_cb(void *ctx){(void)ctx;++m.stops;return m.stop_result;}
static const deus_dashboard_tls_ops_v1_t ops={NULL,listen_cb,accept_cb,hs_cb,read_cb,write_cb,close_cb,stop_cb};
static uint8_t key[16];
static uint32_t ip(unsigned a,unsigned b,unsigned c,unsigned e)
{uint8_t raw[]={a,b,c,e};uint32_t r;memcpy(&r,raw,4);return r;}
static int zero(const void *p,size_t n)
{const uint8_t *q=p;while(n--)if(*q++)return 0;return 1;}
static void reset(void)
{
    C(deus_dashboard_tls_v1_stop(&d));
    memset(&m,0,sizeof m);m.listen_result=m.accept_result=m.hs_result=m.close_result=m.stop_result=1;m.chunk=7;
    snap=(deus_dashboard_snapshot_v1_t){.ipv4=ip(192,0,2,42),.netmask=ip(255,255,255,0),.gateway=ip(192,0,2,1),.generation=1,.sta_state=4};
}
static void start(void){C(deus_dashboard_tls_v1_start(&d,&ops,&snap,key));C(m.bind_ip==snap.ipv4);}
static void poll(uint32_t now){C(deus_dashboard_tls_v1_poll(&d,now,&snap));}
static void serve(const char *req)
{
    unsigned i;m.input=req;start();
    poll(1);C(d.phase==DEUS_DASH_TLS_HANDSHAKE&&m.reads==0&&m.writes==0);
    poll(2);C(d.phase==DEUS_DASH_TLS_READ&&m.reads==0&&m.writes==0);
    for(i=3;i<2000&&d.phase!=DEUS_DASH_TLS_COOLDOWN;i++)poll(i);
    C(d.phase==DEUS_DASH_TLS_COOLDOWN&&m.closes==1);
    C(zero(d.request,sizeof d.request)&&zero(d.dashboard.body,sizeof d.dashboard.body));
    C(strstr(m.output,"Connection: close\r\n")&&strstr(m.output,"Cache-Control: no-store\r\n"));
    C(!strstr(m.output,"ZGV1czo"));
    unsigned accepts=m.accepts;poll(i);C(m.accepts==accepts);
    poll(i+DEUS_DASH_TLS_COOLDOWN_MS);C(d.phase==DEUS_DASH_TLS_LISTEN&&m.accepts==accepts);
}
int main(void)
{
    for(unsigned i=0;i<sizeof key;i++)key[i]=(uint8_t)i;
    reset();snap.sta_state=3;C(!deus_dashboard_tls_v1_start(&d,&ops,&snap,key)&&m.listens==0);
    reset();m.listen_result=0;C(!deus_dashboard_tls_v1_start(&d,&ops,&snap,key)&&m.stops==1&&zero(&d,sizeof d));
    reset();serve(good);C(strstr(m.output,"HTTP/1.0 200 OK")&&strstr(m.output,"node_frames_received"));
    reset();serve(noauth);C(strstr(m.output,"HTTP/1.0 401 Unauthorized")&&strstr(m.output,"WWW-Authenticate: Basic realm=\"DEUS OS\"")&&!strstr(m.output,"node_frames_received"));
    reset();serve("GET /api/status HTTP/1.1\r\n" HOST AUTH "\r\nextra"); /* may split after headers: one request only, no second response */
    reset();m.hs_result=0;start();poll(UINT32_MAX-20);poll(UINT32_MAX-19);
    C(m.reads==0&&m.writes==0);poll(DEUS_DASH_TLS_DEADLINE_MS-21);C(d.phase==DEUS_DASH_TLS_COOLDOWN&&m.closes==1);
    reset();m.hs_result=-1;start();poll(1);poll(2);C(m.reads==0&&m.writes==0&&m.closes==1);
    reset();start();poll(1);poll(2);snap.generation++;
    C(!deus_dashboard_tls_v1_poll(&d,3,&snap)&&m.closes==1&&m.stops==1&&zero(&d,sizeof d));
    reset();start();poll(1);poll(2);snap.ipv4=ip(192,0,2,43);
    C(!deus_dashboard_tls_v1_poll(&d,3,&snap)&&m.closes==1&&m.stops==1);
    reset();m.accept_result=-1;start();C(!deus_dashboard_tls_v1_poll(&d,1,&snap)&&m.stops==1&&m.closes==0);
    reset();m.close_result=0;m.hs_result=-1;start();poll(1);
    C(!deus_dashboard_tls_v1_poll(&d,2,&snap)&&m.stops==1&&zero(&d,sizeof d));m.close_result=1;
    reset();start();poll(1);poll(2);m.read_error=-1;poll(3);C(m.closes==1&&m.writes==0);
    reset();m.input=good;m.chunk=sizeof good;start();poll(1);poll(2);poll(3);m.write_error=-1;poll(4);C(m.closes==1);
    reset();m.input=good;m.chunk=sizeof good;start();poll(1);poll(2);poll(3);snap.sta_state=0;
    C(!deus_dashboard_tls_v1_poll(&d,4,&snap)&&m.writes==0&&m.closes==1&&zero(&d,sizeof d));
    reset();start();C(!deus_dashboard_tls_v1_start(&d,&ops,&snap,key)&&m.listens==1);
    C(deus_dashboard_tls_v1_stop(&d)&&m.stops==1&&zero(&d,sizeof d));
    printf("DASHBOARD_TLS_STATE_MACHINE_PASS checks=%u BACKEND=MOCK TLS_CRYPTO=NOT_TESTED DEVICE_IO=NONE\n",checks);return 0;
}
