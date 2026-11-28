#include "web_dashboard_tls_v1.h"
#include <stdio.h>
#include <string.h>
static void wipe(void *p,size_t n)
{volatile uint8_t *q=p;while(n--)*q++=0;}
static int lease(const deus_dashboard_snapshot_v1_t *s)
{return s&&s->sta_state==4&&s->generation&&s->ipv4&&s->ipv4!=UINT32_MAX&&s->netmask&&s->gateway;}
static int client_active(deus_dashboard_tls_phase_v1_t p)
{return p>=DEUS_DASH_TLS_HANDSHAKE&&p<=DEUS_DASH_TLS_BODY;}
static void clear_client(deus_dashboard_tls_v1_t *s)
{
    wipe(s->request,sizeof s->request);wipe(s->header,sizeof s->header);
    wipe(s->dashboard.body,sizeof s->dashboard.body);
    memset(&s->response,0,sizeof s->response);
    s->used=s->header_len=s->sent=0;s->accepted_ms=0;
}
int deus_dashboard_tls_v1_stop(deus_dashboard_tls_v1_t *s)
{
    int a=1,b=1;if(!s)return 0;
    if(client_active(s->phase))a=s->ops.close_client(s->ops.ctx);
    if(s->phase!=DEUS_DASH_TLS_OFF)b=s->ops.stop(s->ops.ctx);
    wipe(s,sizeof *s);return a==1&&b==1;
}
int deus_dashboard_tls_v1_start(deus_dashboard_tls_v1_t *s,
    const deus_dashboard_tls_ops_v1_t *ops,const deus_dashboard_snapshot_v1_t *snap,
    const uint8_t secret[DEUS_DASHBOARD_SECRET_BYTES])
{
    if(!s||s->phase!=DEUS_DASH_TLS_OFF||!ops||!ops->listen||!ops->accept||
       !ops->handshake||!ops->read||!ops->write||!ops->close_client||!ops->stop||!lease(snap))return 0;
    if(!deus_dashboard_v1_init(&s->dashboard,snap->ipv4,secret))return 0;
    s->ops=*ops;s->generation=snap->generation;
    if(s->ops.listen(s->ops.ctx,snap->ipv4)!=1){
        (void)s->ops.stop(s->ops.ctx);wipe(s,sizeof *s);return 0;
    }
    s->phase=DEUS_DASH_TLS_LISTEN;return 1;
}
static int end_client(deus_dashboard_tls_v1_t *s,uint32_t now)
{
    int ok=s->ops.close_client(s->ops.ctx);
    clear_client(s);s->phase=DEUS_DASH_TLS_COOLDOWN;s->closed_ms=now;
    if(ok!=1){(void)deus_dashboard_tls_v1_stop(s);return 0;}
    return 1;
}
static const char *reason(unsigned status)
{
    switch(status){case 200:return "OK";case 400:return "Bad Request";
    case 401:return "Unauthorized";case 403:return "Forbidden";case 404:return "Not Found";
    case 405:return "Method Not Allowed";case 413:return "Payload Too Large";
    case 503:return "Service Unavailable";default:return "Error";}
}
static int prepare(deus_dashboard_tls_v1_t *s,const deus_dashboard_snapshot_v1_t *snap)
{
    int n;
    s->response=deus_dashboard_v1_request(&s->dashboard,1,s->request,s->used,snap);
    wipe(s->request,sizeof s->request);
    n=snprintf(s->header,sizeof s->header,
        "HTTP/1.0 %u %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\n"
        "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n%s\r\n",
        s->response.status,reason(s->response.status),s->response.content_type,
        (unsigned long)s->response.length,
        s->response.status==401?"WWW-Authenticate: Basic realm=\"DEUS OS\"\r\n":"");
    if(n<=0||(size_t)n>=sizeof s->header)return 0;
    s->header_len=(size_t)n;s->sent=0;s->phase=DEUS_DASH_TLS_HEADER;return 1;
}
int deus_dashboard_tls_v1_poll(deus_dashboard_tls_v1_t *s,uint32_t now,
    const deus_dashboard_snapshot_v1_t *snap)
{
    int n;size_t left;const uint8_t *p;
    if(!s||s->phase==DEUS_DASH_TLS_OFF)return 0;
    if(!lease(snap)||snap->ipv4!=s->dashboard.ipv4||snap->generation!=s->generation){
        (void)deus_dashboard_tls_v1_stop(s);return 0;
    }
    if(client_active(s->phase)&&(uint32_t)(now-s->accepted_ms)>=DEUS_DASH_TLS_DEADLINE_MS)
        return end_client(s,now);
    switch(s->phase){
    case DEUS_DASH_TLS_COOLDOWN:
        if((uint32_t)(now-s->closed_ms)>=DEUS_DASH_TLS_COOLDOWN_MS)s->phase=DEUS_DASH_TLS_LISTEN;
        return 1;
    case DEUS_DASH_TLS_LISTEN:
        n=s->ops.accept(s->ops.ctx);
        if(n==0)return 1;
        if(n!=1){(void)deus_dashboard_tls_v1_stop(s);return 0;}
        s->accepted_ms=now;s->phase=DEUS_DASH_TLS_HANDSHAKE;return 1;
    case DEUS_DASH_TLS_HANDSHAKE:
        n=s->ops.handshake(s->ops.ctx);
        if(n==0)return 1;
        if(n!=1)return end_client(s,now);
        s->phase=DEUS_DASH_TLS_READ;return 1;
    case DEUS_DASH_TLS_READ:
        left=sizeof s->request-s->used;
        if(!left)return end_client(s,now);
        n=s->ops.read(s->ops.ctx,s->request+s->used,left);
        if(n==0)return 1;
        if(n<0||(size_t)n>left)return end_client(s,now);
        s->used+=(size_t)n;
        if(deus_dashboard_v1_frame(s->request,s->used)!=0&&!prepare(s,snap))return end_client(s,now);
        return 1;
    case DEUS_DASH_TLS_HEADER:
    case DEUS_DASH_TLS_BODY:
        if(s->phase==DEUS_DASH_TLS_HEADER){p=(const uint8_t *)s->header;left=s->header_len;}
        else{p=(const uint8_t *)s->response.body;left=s->response.length;}
        if(s->sent==left){
            if(s->phase==DEUS_DASH_TLS_BODY)return end_client(s,now);
            s->sent=0;s->phase=DEUS_DASH_TLS_BODY;return 1;
        }
        left-=s->sent;n=s->ops.write(s->ops.ctx,p+s->sent,left);
        if(n<0||(size_t)n>left)return end_client(s,now);
        s->sent+=(size_t)n;return 1;
    default:(void)deus_dashboard_tls_v1_stop(s);return 0;
    }
}
