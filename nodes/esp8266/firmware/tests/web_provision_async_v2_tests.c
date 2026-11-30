/* Test actual DNL dispatcher while SDK stop blocks in a separate task.
 * Native pthread scheduler doubles, no actual UART/RF/credential access. */
#define main original_provision_tests
#define esp_wifi_stop mock_original_wifi_stop
#include "web_provision_sdk_v1_tests.c"
#undef esp_wifi_stop
#undef main
#include "wifi_node_sdk_bridge_v0.h"
#include "web_pair_v0.h"
#include "kernel/node_wifi_client_v0.h"
#include "freertos/task.h"
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
static pthread_t worker;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static sem_t waiting,resume,blocked,unblock;
static atomic_uint tick;
static int create_fail,block_stop;
static void (*task_fn)(void *);
void mock_enter_critical(void){if(pthread_mutex_lock(&lock))abort();}
void mock_exit_critical(void){if(pthread_mutex_unlock(&lock))abort();}
TickType_t xTaskGetTickCount(void){return atomic_load(&tick);}
static void *thread(void *unused){(void)unused;task_fn(NULL);abort();}
int xTaskCreate(void (*fn)(void *),const char *name,unsigned depth,void *ctx1,unsigned pri,void *handle)
{
 (void)name;(void)ctx1;(void)handle;C(depth*sizeof(StackType_t)==4096u&&pri==1u);
 if(create_fail)return 0;
 task_fn=fn;C(pthread_create(&worker,NULL,thread,NULL)==0);return pdPASS;
}
void vTaskDelay(TickType_t n){if(n!=1||sem_post(&waiting)||sem_wait(&resume))abort();}
void vTaskDelete(void *unused){(void)unused;if(sem_post(&waiting))abort();pthread_exit(NULL);}
esp_err_t esp_wifi_stop(void)
{
 if(block_stop){if(sem_post(&blocked)||sem_wait(&unblock))abort();}
 return mock_original_wifi_stop();
}
int deus_web_pair_crypto_sdk_v0_derive(const uint8_t *peer,uint8_t *pub,uint8_t *psk)
{
 (void)peer;memset(pub,0xab,32);memset(psk,'a',32);memcpy(psk,key,sizeof key-1);return 1;
}
static deus_wifi_node_dispatch_v0_t rt;
static dnl_controller_t ctrl;
static deus_node_wifi_client_v0_t client;
static void hello(void)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 dnl_controller_init(&ctrl);deus_node_wifi_client_v0_init(&client);
 C(dnl_controller_hello(&ctrl,0x1234,req,sizeof req,&n)==DNL_OK);
 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,atomic_load(&tick),rep,sizeof rep,&m)==DNL_OK);
 C(dnl_controller_receive(&ctrl,rep,m)==DNL_OK);
}
static void ping(void)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 C(dnl_controller_request(&ctrl,DNL_PING,NULL,0,req,sizeof req,&n)==DNL_OK);
 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,atomic_load(&tick),rep,sizeof rep,&m)==DNL_OK);
 C(dnl_controller_receive(&ctrl,rep,m)==DNL_OK&&ctrl.ready&&!ctrl.pending);
}
static int op(uint8_t code,uint8_t index,uint32_t value)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 C(deus_node_wifi_client_v0_request(&client,&ctrl,code,value,index,code==DEUS_SVC_WORD_OP?1:0,atomic_load(&tick),req,sizeof req,&n)==DNL_OK);
 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,atomic_load(&tick),rep,sizeof rep,&m)==DNL_OK);
 int rc=deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,atomic_load(&tick));
 C(rc==DNL_OK||rc==DNL_REMOTE_ERROR);return rc==DNL_OK;
}
static void bridge_poll(unsigned t){atomic_store(&tick,t);deus_wifi_node_dispatch_v0_poll(&rt,t);}
static void init_pair(void)
{
 mode=started=ap_up=sta_up=ram=auto_off=starts=stops=joins=leaves=init_n=submit=fail_stop=fail_join=fail_sta_start=fail_ip=fail_readback=0;
 auth=WIFI_AUTH_WPA2_PSK;dhcp=1;block_stop=0;create_fail=0;
 memset(&apcfg,0,sizeof apcfg);memset(&stacfg,0,sizeof stacfg);ev=NULL;ctx=NULL;
 deus_wifi_node_sdk_bridge_v0_init();deus_wifi_node_ops_v0_t ops=deus_wifi_node_sdk_bridge_v0_ops();deus_wifi_node_dispatch_v0_init(&rt,&ops);
 atomic_store(&tick,0);hello();
 for(unsigned i=0;i<8;i++)C(op(DEUS_SVC_WORD_OP,i,i+1));
 C(op(DEUS_SVC_WORD_OP,16,0));event(SYSTEM_EVENT_STA_START);bridge_poll(250);
 for(unsigned i=8;i<16;i++)C(op(DEUS_SVC_WORD_OP,i,0));
 C(op(DEUS_SVC_WORD_OP,17,0));event(SYSTEM_EVENT_STA_STOP);event(SYSTEM_EVENT_AP_START);ap_up=1;bridge_poll(252);
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_ACTIVE);
}
static void wait_worker(void){C(sem_wait(&waiting)==0);}
static void next(unsigned t){atomic_store(&tick,t);C(sem_post(&resume)==0);}
int main(void)
{
 C(!sem_init(&waiting,0,0)&&!sem_init(&resume,0,0)&&!sem_init(&blocked,0,0)&&!sem_init(&unblock,0,0));
 init_pair();
 /* No user countdown: still active after a full hour. */
 bridge_poll(3600252);C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_ACTIVE&&stops==1);
 submit=1;bridge_poll(3600300);wait_worker();C(deus_web_sdk_v2_handoff_pending());
 block_stop=1;next(3601050);C(sem_wait(&blocked)==0);
 /* Worker is deliberately stuck inside SDK stop; actual dispatcher must reply. */
 for(unsigned i=0;i<100;i++)ping();
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_ACTIVE);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_DISABLED);
 C(!op(DEUS_WIFI_CMD_STA_DISCONNECT,0,0));C(!op(DEUS_SVC_WORD_OP,19,0));
 C(!op(DEUS_WIFI_CMD_SCAN_START,0,0));C(!op(DEUS_SVC_WORD_OP,0,1));
 bridge_poll(3601050);C(stops==1&&joins==0);
 block_stop=0;C(sem_post(&unblock)==0);wait_worker();
 C(stops==2&&starts==3&&mode==WIFI_MODE_STA);
 C(op(DEUS_SVC_WORD_OP,18,0)&&client.last_reply.state==DEUS_PAIR_CLOSED);
 event(SYSTEM_EVENT_STA_START);next(3601051);wait_worker();C(joins==1);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_CONNECTING);
 event(SYSTEM_EVENT_STA_CONNECTED);sta_up=1;event(SYSTEM_EVENT_STA_GOT_IP);next(3601052);wait_worker();
 C(!pthread_join(worker,NULL));
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_IP_READY);
 /* Successful STA must not be disconnected by elapsed time. */
 bridge_poll(7201052);C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_IP_READY&&leaves==0);
 C(op(DEUS_WIFI_CMD_STA_DISCONNECT,0,0));C(stops==3&&leaves==1&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 init_pair();create_fail=1;submit=1;bridge_poll(300);bridge_poll(301);
 C(starts==2&&stops==2&&joins==0&&sta().state==DEUS_STA_FAILED);ping();
 printf("WEB_V2_ASYNC_HANDOFF %u CHECKS PASS; 100 PINGS DURING BLOCKED SDK; NO USER TTL; NO AUTO LEAVE\n",checks);return 0;
}
