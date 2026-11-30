/* Real dispatcher/bridge/SDK mock, network worker separately scheduled.
 * All Wi-Fi operations happen only on worker; no physical IO. */
#define main original_provision_tests
#define esp_wifi_stop mock_original_wifi_stop
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
#define esp_wifi_set_mode mock_original_wifi_set_mode
#endif
#define esp_wifi_start mock_original_wifi_start
#define esp_wifi_scan_start mock_original_scan_start
#define deus_web_http_socket_poll mock_original_http_poll
#include "web_provision_sdk_v1_tests.c"
#undef esp_wifi_stop
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
#undef esp_wifi_set_mode
#endif
#undef esp_wifi_start
#undef esp_wifi_scan_start
#undef deus_web_http_socket_poll
#undef main
#include "wifi_node_async_v3.h"
#include "wifi_node_sdk_bridge_v0.h"
#include "web_pair_v0.h"
#include "kernel/node_wifi_client_v0.h"
#include <pthread.h>
#include <semaphore.h>
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
static sem_t blocked,resume;
static pthread_t worker,owner;
static unsigned now,nonce=0x1000;
static int block_http,block_start,block_stop;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
static int delayed_ap_down;
#endif
static deus_wifi_async_v3_t a;
static deus_wifi_node_dispatch_v0_t rt;
static dnl_controller_t ctrl;
static deus_node_wifi_client_v0_t client;
static void enter(void *p){(void)p;if(pthread_mutex_lock(&mutex))abort();}
static void unlock(void *p){(void)p;if(pthread_mutex_unlock(&mutex))abort();}
static void on_worker(void){if(pthread_equal(pthread_self(),owner))abort();}
static void hold(int b){on_worker();if(b){if(sem_post(&blocked)||sem_wait(&resume))abort();}}
esp_err_t esp_wifi_stop(void){
 hold(block_stop);
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
 int was_ap=mode==WIFI_MODE_AP&&ap_up;
 esp_err_t rc=mock_original_wifi_stop();
 if(rc==ESP_OK&&was_ap&&delayed_ap_down)ap_up=1;
 return rc;
#else
 return mock_original_wifi_stop();
#endif
}
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
esp_err_t esp_wifi_set_mode(int v){hold(started&&mode==WIFI_MODE_APSTA&&v==WIFI_MODE_STA&&block_stop);return mock_original_wifi_set_mode(v);}
#endif
esp_err_t esp_wifi_start(void){hold(block_start);return mock_original_wifi_start();}
int deus_web_http_socket_poll(deus_web_http_socket_v0_t *s,uint32_t t){DEUS_V3_TRACE(DEUS_V3_HTTP_ACCEPT);hold(block_http);return mock_original_http_poll(s,t);}
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *p,bool b){on_worker();C(!p&&!b);return ESP_OK;}
int deus_web_pair_crypto_sdk_v0_derive(const uint8_t *peer,uint8_t *pub,uint8_t *psk)
{
 on_worker();(void)peer;memset(pub,0xab,32);memset(psk,'a',32);memcpy(psk,key,sizeof key-1);return 1;
}
static void *step_thread(void *p){(void)p;deus_wifi_async_v3_worker_step(&a,now);return NULL;}
static void launch(unsigned t){now=t;C(!pthread_create(&worker,NULL,step_thread,NULL));}
static void wait_step(void){C(!pthread_join(worker,NULL));}
static void step(unsigned t){launch(t);wait_step();}
static void resume_worker(void){C(!sem_post(&resume));wait_step();}
static int process(const uint8_t *raw,size_t n,uint8_t *out,size_t *m)
{return deus_wifi_async_v3_process(&a,raw,n,now,out,DNL_MAX_FRAME,m);}
static void hello(void)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 deus_node_wifi_client_v0_init(&client);
 C(dnl_controller_hello(&ctrl,++nonce,req,sizeof req,&n)==DNL_OK);
 C(process(req,n,rep,&m)==DNL_OK&&m);
 C(dnl_controller_receive(&ctrl,rep,m)==DNL_OK);
}
static void ping(void)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 C(dnl_controller_request(&ctrl,DNL_PING,NULL,0,req,sizeof req,&n)==DNL_OK);
 for(size_t i=0;i<n;i++){int rc=deus_wifi_async_v3_feed(&a,req[i],now,rep,sizeof rep,&m);if(i+1<n)C(rc==DNL_DROP&&m==0);else C(rc==DNL_OK&&m);}
 C(dnl_controller_receive(&ctrl,rep,m)==DNL_OK&&ctrl.ready&&!ctrl.pending);
}
static int make(uint8_t code,uint8_t index,uint32_t value,uint8_t *req,size_t *n)
{return deus_node_wifi_client_v0_request(&client,&ctrl,code,value,index,code==DEUS_SVC_WORD_OP?1:0,now,req,DNL_MAX_FRAME,n);}
static int op(uint8_t code,uint8_t index,uint32_t value)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME],cache[DNL_MAX_FRAME];size_t n,m,z;
 deus_wifi_diag_v3_t before,after;
 C(make(code,index,value,req,&n)==DNL_OK);
 deus_wifi_async_v3_diag(&a,&before);
 int rc=process(req,n,rep,&m);
 if(rc==DEUS_WIFI_DEFERRED){
  C(m==0&&process(req,n,rep,&m)==DNL_DROP&&m==0);
  C(deus_wifi_async_v3_uart_poll(&a,now,rep,sizeof rep,&m)==DNL_DROP&&m==0);
  step(now);
  C(deus_wifi_async_v3_uart_poll(&a,now,rep,1,&m)==DNL_OUTPUT_TOO_SMALL&&m==0);
  C(deus_wifi_async_v3_uart_poll(&a,now,rep,sizeof rep,&m)==DNL_OK&&m);
  C(process(req,n,cache,&z)==DNL_OK&&z==m&&!memcmp(cache,rep,m));
  deus_wifi_async_v3_diag(&a,&after);C(after.submitted==before.submitted+1&&after.completed==before.completed+1);
 }else C(rc==DNL_OK&&m);
 rc=deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,now);
 C(rc==DNL_OK||rc==DNL_REMOTE_ERROR);return rc==DNL_OK;
}
static void boot_v3(int avail)
{
 deus_wifi_node_ops_v0_t ops;
 mode=started=ap_up=sta_up=ram=auto_off=starts=stops=joins=leaves=init_n=submit=fail_stop=fail_join=fail_sta_start=fail_ip=fail_readback=0;
 auth=WIFI_AUTH_WPA2_PSK;dhcp=1;block_http=block_start=block_stop=0;now=0;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
 delayed_ap_down=0;
#endif
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 fail_live_mode=live_switches=ap_queries_after_transfer=0;
#endif
 memset(&apcfg,0,sizeof apcfg);memset(&stacfg,0,sizeof stacfg);ev=NULL;ctx=NULL;
 deus_wifi_node_sdk_bridge_v0_init();ops=deus_wifi_node_sdk_bridge_v0_ops();
 deus_wifi_async_v3_init(&a,&rt,&ops,enter,unlock,NULL);
 deus_wifi_async_v3_available(&a,avail);
 dnl_controller_init(&ctrl);hello();ping();
}
static void collect(void){for(unsigned i=0;i<8;i++)C(op(DEUS_SVC_WORD_OP,i,i+1));}
static void activate(void)
{
 collect();C(op(DEUS_SVC_WORD_OP,16,0));event(SYSTEM_EVENT_STA_START);step(250);
 for(unsigned i=8;i<16;i++)C(op(DEUS_SVC_WORD_OP,i,0));
 C(op(DEUS_SVC_WORD_OP,17,0));event(SYSTEM_EVENT_STA_STOP);event(SYSTEM_EVENT_AP_START);ap_up=1;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 step(251);C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_STARTING);
 event(SYSTEM_EVENT_STA_START);
#endif
 step(252);
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_ACTIVE);
}
 #ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
#include "web_dashboard_service_v1_tests.h"
#endif
int main(void)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 deus_wifi_diag_v3_t d;
 owner=pthread_self();C(!sem_init(&blocked,0,0)&&!sem_init(&resume,0,0));
 boot_v3(1);activate();
 /* Entire HTTP poll blocked, not just the V2 AP->STA subset. */
 deus_wifi_async_v3_metrics(&a,12345,1024);
 block_http=1;launch(3600000);C(!sem_wait(&blocked));
 C(op(DEUS_WIFI_CMD_SCAN_STATUS,0,0)&&((uint32_t)client.last_reply.last_error)==0xD8263040u);
 for(unsigned i=0;i<500;i++)ping();
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_ACTIVE);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_DISABLED);
 hello();for(unsigned i=0;i<100;i++)ping();
 deus_wifi_async_v3_diag(&a,&d);C(d.phase==3&&d.worker_steps>0);
 resume_worker();block_http=0;step(3600001);
 C(starts==2&&stops==1&&op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_ACTIVE);
 submit=1;step(3600300);step(3600301);
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
 delayed_ap_down=1;
#endif
 block_stop=1;launch(3601051);C(!sem_wait(&blocked));
 for(unsigned i=0;i<500;i++)ping();
 hello();for(unsigned i=0;i<100;i++)ping();
 resume_worker();block_stop=0;step(3601052);
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 C(starts==2&&stops==1&&mode==WIFI_MODE_STA&&ap_up&&!joins&&live_switches==1);
 C(!zero(apcfg.ap.password,sizeof apcfg.ap.password));
 event(SYSTEM_EVENT_AP_STOP);step(3601053);
 C(starts==2&&stops==1&&mode==WIFI_MODE_STA&&!joins);
 ap_up=0;step(3601054);
 C(starts==2&&stops==1&&!joins&&deus_wifi_v3_last_stage()==DEUS_V5_TRANSFER);
 int queries=ap_queries_after_transfer;
 step(3601055);C(!joins&&starts==2);
 step(3601056);C(joins==1&&starts==2&&stops==1&&ap_queries_after_transfer==queries);
#elif defined(DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE)
 C(starts==2&&stops==2&&mode==WIFI_MODE_AP&&ap_up&&!joins);
 C(!zero(apcfg.ap.password,sizeof apcfg.ap.password));
 C(deus_wifi_v3_last_stage()==DEUS_V4_AP_STOP_EVENT);
 /* Event alone is insufficient. Late netif teardown must not race STA. */
 event(SYSTEM_EVENT_AP_STOP);step(3601053);
 C(starts==2&&stops==2&&mode==WIFI_MODE_AP&&!joins);
 C(deus_wifi_v3_last_stage()==DEUS_V4_AP_NETIF_DOWN);
 ap_up=0;step(3601054);
 C(starts==2&&stops==2&&mode==WIFI_MODE_NULL&&!joins&&zero(apcfg.ap.password,sizeof apcfg.ap.password));
 C(deus_wifi_v3_last_stage()==29);
 /* A new worker iteration, not a nested stop/start in one callback. */
 step(3601055);C(starts==3&&stops==2&&mode==WIFI_MODE_STA&&!joins);
 step(3601056);C(!joins&&deus_wifi_v3_last_stage()==DEUS_V4_STA_START_EVENT);
 event(SYSTEM_EVENT_STA_START);step(3601057);C(joins==1);
#else
 C(starts==3&&stops==2&&mode==WIFI_MODE_STA);
 event(SYSTEM_EVENT_STA_START);step(3601053);C(joins==1);
#endif
 event(SYSTEM_EVENT_STA_CONNECTED);sta_up=1;event(SYSTEM_EVENT_STA_GOT_IP);step(3601058);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_IP_READY&&client.last_reply.sta_ipv4==0x6401a8c0);
 hello();step(7201054);C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_IP_READY&&leaves==0);
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 C(op(DEUS_WIFI_CMD_STA_DISCONNECT,0,0)&&leaves==1&&stops==2&&starts==2&&mode==WIFI_MODE_NULL&&zero(stacfg.sta.password,sizeof stacfg.sta.password)&&zero(apcfg.ap.password,sizeof apcfg.ap.password));
#else
 C(op(DEUS_WIFI_CMD_STA_DISCONNECT,0,0)&&leaves==1&&stops==3&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
#endif
 /* Cancel queued work on fresh HELLO, before a network call. */
 boot_v3(1);collect();C(make(DEUS_SVC_WORD_OP,16,0,req,&n)==DNL_OK);
 C(process(req,n,rep,&m)==DEUS_WIFI_DEFERRED&&m==0);
 hello();step(1);C(starts==0&&init_n==0&&deus_wifi_async_v3_uart_poll(&a,now,rep,sizeof rep,&m)==DNL_DROP);
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_IDLE);
 /* Supersede an executing PREPARE: HELLO/PING survive, stale result
    cannot commit, and incomplete pairing is revoked once after return. */
 collect();C(make(DEUS_SVC_WORD_OP,16,0,req,&n)==DNL_OK);
 C(process(req,n,rep,&m)==DEUS_WIFI_DEFERRED&&m==0);
 block_start=1;launch(2);C(!sem_wait(&blocked));
 hello();for(unsigned i=0;i<200;i++)ping();
 C(deus_wifi_async_v3_uart_poll(&a,now,rep,sizeof rep,&m)==DNL_DROP);
 resume_worker();block_start=0;step(3);
 C(starts==1&&stops==1&&joins==0&&op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_CLOSED);
 C(deus_wifi_async_v3_uart_poll(&a,now,rep,sizeof rep,&m)==DNL_DROP&&m==0);
 deus_wifi_async_v3_diag(&a,&d);C(d.abandoned==2);
 boot_v3(1);C(op(DEUS_WIFI_CMD_SCAN_START,0,0)&&client.last_reply.state==DEUS_WIFI_SCANNING&&client.last_reply.generation==1);
 C(op(DEUS_WIFI_CMD_SCAN_STATUS,0,0)&&client.last_reply.state==DEUS_WIFI_SCANNING);
 event(SYSTEM_EVENT_SCAN_DONE);step(2);C(op(DEUS_WIFI_CMD_SCAN_STATUS,0,0)&&client.last_reply.state==DEUS_WIFI_RESULTS);
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 /* Live mode change accepted but event absent: never connect or replay. */
 boot_v3(1);activate();submit=1;step(300);step(301);step(1051);
 C(starts==2&&stops==1&&live_switches==1&&mode==WIFI_MODE_STA&&!joins);
 ap_up=0;step(4051);C(starts==2&&stops==1&&!joins&&live_switches==1);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_FAILED);
 event(SYSTEM_EVENT_AP_STOP);step(4052);C(!joins&&starts==2);ping();
 /* Stale AP_STOP does not satisfy a new mode transition. */
 boot_v3(1);activate();event(SYSTEM_EVENT_AP_STOP);event(SYSTEM_EVENT_AP_START);
 submit=1;step(300);step(301);step(1051);ap_up=0;step(1052);
 C(!joins&&starts==2&&live_switches==1);
 event(SYSTEM_EVENT_STA_STOP);event(SYSTEM_EVENT_AP_STOP);step(1053);
 C(!joins&&starts==2&&live_switches==1);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_FAILED);
 /* SDK refusal: no automatic stop/start or mode retry. */
 boot_v3(1);activate();submit=1;step(300);step(301);fail_live_mode=1;step(1051);step(1052);
 C(starts==2&&stops==1&&!joins&&mode==WIFI_MODE_APSTA&&live_switches==1);ping();
 /* Unexpected association during setup fails closed; no intentional join. */
 boot_v3(1);activate();event(SYSTEM_EVENT_STA_CONNECTED);step(600);
 C(starts==2&&stops==2&&!joins&&mode==WIFI_MODE_NULL);
 /* Explicit AP cancellation stops entire radio and clears key. */
 boot_v3(1);activate();C(op(DEUS_SVC_WORD_OP,19,0));
 C(starts==2&&stops==2&&!joins&&mode==WIFI_MODE_NULL&&zero(apcfg.ap.password,sizeof apcfg.ap.password));
 puts("WEB_V5_LIVE_STA_NO_THIRD_START_PASS");
#elif defined(DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE)
 /* Missing event despite interface down: no mode change, no retry. */
 boot_v3(1);activate();submit=1;step(300);step(301);step(1051);
 C(starts==2&&stops==2&&!ap_up&&mode==WIFI_MODE_AP);
 step(4051);C(starts==2&&stops==2&&joins==0&&mode==WIFI_MODE_AP);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_FAILED);
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_FAULT);
 event(SYSTEM_EVENT_AP_STOP);step(4052);C(starts==2&&stops==2&&!joins);ping();
 /* Stale event before the stop request cannot satisfy the barrier. */
 boot_v3(1);activate();event(SYSTEM_EVENT_AP_STOP);event(SYSTEM_EVENT_AP_START);
 submit=1;step(300);step(301);step(1051);step(1052);
 C(starts==2&&stops==2&&mode==WIFI_MODE_AP&&!joins);
 event(SYSTEM_EVENT_AP_STOP);step(1053);C(mode==WIFI_MODE_NULL&&starts==2);
 step(1054);C(starts==3&&!joins);
 /* No STA_START: one fail-closed cleanup, never call connect. */
 step(4054);C(starts==3&&stops==3&&!joins&&mode==WIFI_MODE_NULL);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_FAILED);
 /* Explicit stop while AP_STOP pending must not start or repeat stop. */
 boot_v3(1);activate();submit=1;step(300);step(301);step(1051);
 C(!op(DEUS_SVC_WORD_OP,19,0));event(SYSTEM_EVENT_AP_STOP);step(1052);
 C(starts==2&&stops==2&&!joins&&mode==WIFI_MODE_AP);ping();
 /* SDK stop failure: no automatic retry. */
 boot_v3(1);activate();submit=1;step(300);step(301);fail_stop=1;step(1051);step(1052);
 C(starts==2&&stops==2&&!joins&&mode==WIFI_MODE_AP);ping();
 puts("WEB_V4_AP_STOP_EVENT_NETIF_BARRIER_PASS");
#endif
 boot_v3(0);C(!op(DEUS_SVC_WORD_OP,0,1)&&starts==0);ping();
 #ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
 dashboard_service_tests();
#endif
 printf("WEB_V3_PERMANENT_OWNER %u CHECKS PASS; HTTP/RF BLOCK; DEFERRED REPLAY; HELLO RECOVERY; NO RF RESTART\n",checks);
 return 0;
}
