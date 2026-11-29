#include "web_dashboard_mbedtls_v1.h"
#include "mbedtls/version.h"
#include "mbedtls/ssl_ciphersuites.h"
#include "mbedtls/ecp.h"
#include "mbedtls/net_sockets.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "lwip/sockets.h"
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#if MBEDTLS_VERSION_NUMBER != 0x02100500
#error "Requalify dashboard TLS adapter against the changed mbedTLS API"
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
/* Production is always 443. Native loopback tests use a kernel-picked port
 * without requiring root; this option cannot be enabled on ESP. */
#if defined(DEUS_DASH_MBEDTLS_LOOPBACK_TEST)
#ifdef ESP_PLATFORM
#error "Host loopback test option must not enter firmware"
#endif
#define DASH_PORT 0u
#else
#define DASH_PORT 443u
#endif
static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
static const mbedtls_ecp_group_id curves[]={MBEDTLS_ECP_DP_SECP256R1,MBEDTLS_ECP_DP_NONE};
static int wouldblock(void)
{return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
static int nonblock(int fd)
{int f=fcntl(fd,F_GETFL,0);return f>=0&&fcntl(fd,F_SETFL,f|O_NONBLOCK)==0;}
static int release(int *fd)
{int old=*fd;*fd=-1;return old<0||close(old)==0;}
static int retry(int n)
{return n==MBEDTLS_ERR_SSL_WANT_READ||n==MBEDTLS_ERR_SSL_WANT_WRITE;}
static int bio_send(void *ctx,const unsigned char *p,size_t n)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;
    int r;
    if(b->client<0||n>(size_t)INT_MAX)return MBEDTLS_ERR_NET_SEND_FAILED;
    r=(int)send(b->client,p,n,MSG_NOSIGNAL);
    if(r>0)return r;
    return r<0&&wouldblock()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_NET_SEND_FAILED;
}
static int bio_recv(void *ctx,unsigned char *p,size_t n)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;
    int r;
    if(b->client<0||n>(size_t)INT_MAX)return MBEDTLS_ERR_NET_RECV_FAILED;
    r=(int)recv(b->client,p,n,0);
    if(r>=0)return r;
    return wouldblock()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_NET_RECV_FAILED;
}
static int close_client(void *ctx)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;
    if(!b||!b->initialized)return 0;
    /* One best-effort nonblocking alert, no retry loop. Content-Length
     * delimits completed HTTP responses even if the peer closes early. */
    if(b->ssl_live&&b->handshake_done)(void)mbedtls_ssl_close_notify(&b->ssl);
    mbedtls_ssl_free(&b->ssl);
    mbedtls_ssl_init(&b->ssl);
    b->ssl_live=b->handshake_done=0;
    return release(&b->client);
}
int deus_dashboard_mbedtls_v1_stop(deus_dashboard_mbedtls_v1_t *b)
{
    int a,c;
    if(!b)return 0;
    if(!b->initialized)return 1;
    a=close_client(b);c=release(&b->listener);
    mbedtls_ssl_config_free(&b->config);
    mbedtls_x509_crt_free(&b->certificate);
    mbedtls_pk_free(&b->key);
    memset(b,0,sizeof *b);
    return a&&c;
}
int deus_dashboard_mbedtls_v1_prepare(deus_dashboard_mbedtls_v1_t *b,uint32_t ip,
    const uint8_t *cert,size_t cert_len,const uint8_t *key,size_t key_len,
    deus_dashboard_rng_v1_t rng,void *rng_ctx)
{
    if(!b||b->initialized||!ip||ip==UINT32_MAX||!cert||!cert_len||
       cert_len>DEUS_DASH_CERT_DER_MAX||!key||!key_len||key_len>DEUS_DASH_KEY_DER_MAX||!rng)return 0;
#ifdef DEUS_DASH_MBEDTLS_LOOPBACK_TEST
    if(ntohl(ip)!=0x7f000001u)return 0;
#endif
    memset(b,0,sizeof *b);
    b->listener=b->client=-1;
    mbedtls_ssl_init(&b->ssl);
    mbedtls_ssl_config_init(&b->config);
    mbedtls_x509_crt_init(&b->certificate);
    mbedtls_pk_init(&b->key);
    b->initialized=1;
    if(mbedtls_x509_crt_parse_der(&b->certificate,cert,cert_len)||
       b->certificate.raw.len!=cert_len||
       mbedtls_pk_parse_key(&b->key,key,key_len,NULL,0)||
       !mbedtls_pk_can_do(&b->key,MBEDTLS_PK_ECDSA)||
       !mbedtls_pk_can_do(&b->certificate.pk,MBEDTLS_PK_ECDSA)||
       mbedtls_pk_ec(b->key)->grp.id!=MBEDTLS_ECP_DP_SECP256R1||
       mbedtls_pk_ec(b->certificate.pk)->grp.id!=MBEDTLS_ECP_DP_SECP256R1||
       mbedtls_pk_check_pair(&b->certificate.pk,&b->key))goto fail;
    if(mbedtls_ssl_config_defaults(&b->config,MBEDTLS_SSL_IS_SERVER,
        MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))goto fail;
    mbedtls_ssl_conf_min_version(&b->config,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);
    mbedtls_ssl_conf_max_version(&b->config,MBEDTLS_SSL_MAJOR_VERSION_3,MBEDTLS_SSL_MINOR_VERSION_3);
    mbedtls_ssl_conf_ciphersuites(&b->config,suites);
    mbedtls_ssl_conf_curves(&b->config,curves);
    mbedtls_ssl_conf_rng(&b->config,rng,rng_ctx);
    /* Server identity is admitted separately. HTTP Basic auth is the client
     * authentication boundary. No session cache/ticket callbacks installed. */
    mbedtls_ssl_conf_authmode(&b->config,MBEDTLS_SSL_VERIFY_NONE);
#ifdef MBEDTLS_SSL_RENEGOTIATION
    mbedtls_ssl_conf_renegotiation(&b->config,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
    if(mbedtls_ssl_conf_own_cert(&b->config,&b->certificate,&b->key))goto fail;
    b->ipv4=ip;b->configured=1;return 1;
fail:
    (void)deus_dashboard_mbedtls_v1_stop(b);return 0;
}
static int listen_cb(void *ctx,uint32_t ip)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;
    struct sockaddr_in a;
    socklen_t len=sizeof a;
    if(!b||!b->configured||ip!=b->ipv4||b->listener>=0||b->client>=0)return 0;
    memset(&a,0,sizeof a);a.sin_family=AF_INET;a.sin_addr.s_addr=ip;a.sin_port=htons(DASH_PORT);
    b->listener=socket(AF_INET,SOCK_STREAM,0);
    if(b->listener<0)return 0;
    if(!nonblock(b->listener)||bind(b->listener,(struct sockaddr *)&a,sizeof a)||
       listen(b->listener,1)||getsockname(b->listener,(struct sockaddr *)&a,&len)||
       a.sin_addr.s_addr!=ip||!a.sin_port||(DASH_PORT&&a.sin_port!=htons(DASH_PORT))){
        (void)release(&b->listener);return 0;
    }
    return 1;
}
static int accept_cb(void *ctx)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;
    if(!b||!b->configured||b->listener<0||b->client>=0)return -1;
    b->client=accept(b->listener,NULL,NULL);
    if(b->client<0)return wouldblock()?0:-1;
    if(!nonblock(b->client)||mbedtls_ssl_setup(&b->ssl,&b->config)){
        (void)close_client(b);return -1;
    }
    b->ssl_live=1;
    mbedtls_ssl_set_bio(&b->ssl,b,bio_send,bio_recv,NULL);
    return 1;
}
static int handshake_cb(void *ctx)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;int n;
    if(!b||!b->ssl_live||b->client<0||b->handshake_done)return -1;
    n=mbedtls_ssl_handshake_step(&b->ssl);
    if(retry(n))return 0;
    if(n)return -1;
    if(b->ssl.state!=MBEDTLS_SSL_HANDSHAKE_OVER)return 0;
    b->handshake_done=1;return 1;
}
static int read_cb(void *ctx,uint8_t *p,size_t n)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;int r;
    if(!b||!b->handshake_done||!p||!n||n>(size_t)INT_MAX)return -1;
    r=mbedtls_ssl_read(&b->ssl,p,n);
    return r>0?r:retry(r)?0:-1;
}
static int write_cb(void *ctx,const uint8_t *p,size_t n)
{
    deus_dashboard_mbedtls_v1_t *b=ctx;int r;
    if(!b||!b->handshake_done||!p||!n||n>(size_t)INT_MAX)return -1;
    /* The transport retries with the identical buffer and length on WANT. */
    r=mbedtls_ssl_write(&b->ssl,p,n);
    return r>0?r:retry(r)?0:-1;
}
static int stop_cb(void *ctx)
{return deus_dashboard_mbedtls_v1_stop(ctx);}
deus_dashboard_tls_ops_v1_t deus_dashboard_mbedtls_v1_ops(deus_dashboard_mbedtls_v1_t *b)
{
    deus_dashboard_tls_ops_v1_t ops={b,listen_cb,accept_cb,handshake_cb,read_cb,write_cb,close_client,stop_cb};
    return ops;
}
