/* Actual STM32 task0 NodeLink transport <-> actual ESP dispatcher.
 * UART queue and clock mocked, no device access. */
#include "kernel/node_transport.h"
#include "kernel/application_runtime.h"
#include "kernel/application_commands.h"
#include "kernel/application_runtime_bridge.h"
#include "drivers/usart2_node.h"
#include "wifi_node_dispatch_v0.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CK(x) do{if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);exit(2);}}while(0)
volatile uint32_t kernel_ticks;
static deus_wifi_node_dispatch_v0_t esp;
static dnl_worker_t legacy;
static unsigned use_legacy,armed,tx_count,drop_reply,corrupt_reply,fail_write;
static uint8_t rx[40];
static unsigned tx_wire_bytes,rx_wire_bytes,rx_wire_frames;
static size_t rx_n,rx_i;
static uint32_t arrival;
static node_transport_ram_result_t result;
void usart2_node_rx_arm(void){armed=1;}
void usart2_node_rx_disarm(void){armed=0;rx_i=rx_n=0;}
int usart2_node_try_read(usart2_node_sample_t *s)
{
 if(rx_i==rx_n)return 0;
 s->byte=rx[rx_i++];s->arrival_ms_low=(uint16_t)arrival;
 ++rx_wire_bytes;if(rx_i==rx_n)++rx_wire_frames;return 1;
}
int usart2_node_write_frame(const uint8_t *p,uint32_t n)
{
 dnl_frame_t f;int rc;
 CK(armed&&n<=40&&rx_i==rx_n);
 ++tx_count;tx_wire_bytes+=n;rx_i=rx_n=0;
 if(fail_write)return 0;
 if(use_legacy)rc=dnl_worker_process(&legacy,p,n,rx,sizeof(rx),&rx_n);
 else rc=deus_wifi_node_dispatch_v0_process(&esp,p,n,kernel_ticks,rx,sizeof(rx),&rx_n);
 CK(rc==DNL_OK&&rx_n);
 if(corrupt_reply){
  CK(dnl_decode(rx,rx_n,&f)==DNL_OK);
  if(corrupt_reply==1)++f.sequence;
  else if(corrupt_reply==2)f.session_id^=0x1234u;
  else {CK(f.payload_length>=2);f.payload[0]^=1u;}
  CK(dnl_encode(&f,rx,sizeof(rx),&rx_n)==DNL_OK);
 }
 if(drop_reply)rx_n=0;
 arrival=kernel_ticks+1u;return 1;
}
static void service(unsigned delta)
{kernel_ticks+=delta;node_transport_service(kernel_ticks);}
static void fresh(unsigned old)
{
 kernel_ticks=100u;tx_count=0;rx_i=rx_n=0;
 tx_wire_bytes=rx_wire_bytes=rx_wire_frames=0;
 use_legacy=old;drop_reply=corrupt_reply=fail_write=0;
 deus_wifi_node_dispatch_v0_init(&esp,0);dnl_worker_init(&legacy);
 node_transport_init(kernel_ticks);
 CK(!node_transport_ram_request(DEUS_RAM_CAPS,0,0,kernel_ticks));
 CK(node_transport_start(0xABCD1234u,kernel_ticks));service(1);
}
static void send(uint8_t op,const uint8_t *p,uint8_t n)
{
 CK(node_transport_ram_request(op,p,n,kernel_ticks));
 CK(!node_transport_ram_result_get(&result));
 service(1);
 CK(node_transport_ram_result_get(&result)&&result.type==(uint8_t)(op|0x80u)&&!result.error);
}
static void put16(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void check_ready(unsigned ready,unsigned pending)
{node_transport_diagnostics_t d;node_transport_diagnostics_get(&d);CK(d.ready==ready&&d.pending==pending);}

static void test_application(void)
{
 application_runtime_t app;
 application_service_snapshot_t svc={0};
 fresh(0);application_runtime_reset(&app);CK(application_runtime_initialize(&app));
 svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_SYSTEM_HOME,&svc));
 CK(application_runtime_registry_count()==3u);
 CK(!strcmp(application_runtime_find(1)->name,"system.home")&&
    !strcmp(application_runtime_find(2)->name,"device.info"));
 unsigned before=tx_count;
 CK(application_runtime_service(&app,&svc)&&tx_count==before);
 CK(application_runtime_start(&app,APPLICATION_ID_NODE_RAMTEST,&svc));
 CK(tx_count==before+1u);
 for(unsigned i=0;i<120;++i){
  service(1);svc.uptime_ms=kernel_ticks;
  CK(application_runtime_service(&app,&svc));
  if(!strcmp(application_runtime_view_get(&app)->rows[2],"PASS CRC B70B4C26"))break;
 }
 CK(!strcmp(application_runtime_view_get(&app)->rows[2],"PASS CRC B70B4C26"));
 CK(esp.ram.used==1024u&&tx_count==before+99u);
 CK(tx_wire_bytes-16u*tx_count==1269u);
 CK(rx_wire_bytes-16u*rx_wire_frames==1285u&&rx_wire_frames==tx_count);
 CK(application_runtime_stop(&app,&svc));
 CK(app.active_id==APPLICATION_ID_SYSTEM_HOME);
 puts("PASS REAL_APPLICATION_START_TO_REMOTE_RAM_TEST_AND_HOME_RESTORE");
 fresh(0);application_runtime_reset(&app);CK(application_runtime_initialize(&app));
 svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_NODE_RAMTEST,&svc));
 before=tx_count;CK(application_runtime_stop(&app,&svc));
 service(1);svc.uptime_ms=kernel_ticks;
 CK(application_runtime_service(&app,&svc)&&tx_count==before&&esp.ram.used==0);
 puts("PASS APPLICATION_STOP_NO_FURTHER_RAM_REQUESTS");
 fresh(1);application_runtime_reset(&app);CK(application_runtime_initialize(&app));
 svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_NODE_RAMTEST,&svc));
 before=tx_count;service(1);svc.uptime_ms=kernel_ticks;
 CK(application_runtime_service(&app,&svc)&&tx_count==before);
 CK(!strcmp(application_runtime_view_get(&app)->rows[2],"FAILED / OFFLINE"));
 CK(application_runtime_stop(&app,&svc));
 puts("PASS APPLICATION_LEGACY_NODE_UNSUPPORTED_NO_WRITE");
}


static void test_application_pending_ping(void)
{
 application_runtime_t app;
 application_service_snapshot_t svc={0};
 fresh(0);
 application_runtime_reset(&app);CK(application_runtime_initialize(&app));
 svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_SYSTEM_HOME,&svc));
 /* Actual transport periodic service starts PING just before USB appstart,
  * exactly the real task0 ordering. No mock of the RAM admission function. */
 service(1000);check_ready(1,1);unsigned before=tx_count;
 svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_NODE_RAMTEST,&svc));
 CK(tx_count==before);
 CK(!strcmp(application_runtime_view_get(&app)->rows[2],"RUNNING"));
 for(unsigned i=0;i<125;++i){
  service(1);svc.uptime_ms=kernel_ticks;
  CK(application_runtime_service(&app,&svc));
  if(!strcmp(application_runtime_view_get(&app)->rows[2],"PASS CRC B70B4C26"))break;
 }
 CK(!strcmp(application_runtime_view_get(&app)->rows[2],"PASS CRC B70B4C26"));
 CK(esp.ram.used==1024u&&tx_count==before+99u);
 CK(tx_wire_bytes-16u*tx_count==1269u);
 CK(rx_wire_bytes-16u*rx_wire_frames==1285u&&rx_wire_frames==tx_count);
 puts("PASS PING_PENDING_APPSTART_DEFERS_FIRST_CAPS_99_TRANSACTIONS");
 fresh(0);application_runtime_reset(&app);CK(application_runtime_initialize(&app));
 service(1000);check_ready(1,1);before=tx_count;svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_NODE_RAMTEST,&svc));
 CK(application_runtime_stop(&app,&svc));service(1);svc.uptime_ms=kernel_ticks;
 CK(application_runtime_service(&app,&svc)&&tx_count==before&&esp.ram.used==0);
 puts("PASS STOP_DURING_ADMISSION_WAIT_NO_CAPS");
 fresh(0);application_runtime_reset(&app);CK(application_runtime_initialize(&app));
 drop_reply=1;service(1000);check_ready(1,1);before=tx_count;svc.uptime_ms=kernel_ticks;
 CK(application_runtime_start(&app,APPLICATION_ID_NODE_RAMTEST,&svc));
 service(901);svc.uptime_ms=kernel_ticks;
 CK(application_runtime_service(&app,&svc));
 CK(!strcmp(application_runtime_view_get(&app)->rows[2],"FAILED / OFFLINE"));
 CK(esp.ram.used==0);
 puts("PASS PING_LOSS_BOUNDED_ADMISSION_NO_RAM_MUTATION");
}

static char cmd_output[1800];
static size_t cmd_used;
static int cmd_sink(void *unused,uint8_t byte)
{
 (void)unused;if(cmd_used>=sizeof(cmd_output)-1u)return 0;
 cmd_output[cmd_used++]=(char)byte;cmd_output[cmd_used]=0;return 1;
}
static void app_command(const char *cmd,const application_service_snapshot_t *svc)
{
 char line[COMMAND_SERVICE_LINE_CAPACITY];command_service_request_t req;
 command_service_context_t ctx={cmd_sink,0,0,0};
 CK(strlen(cmd)<sizeof(line));strcpy(line,cmd);cmd_used=0;cmd_output[0]=0;
 CK(command_service_parse_line(line,&req)==COMMAND_SERVICE_STATUS_OK);
 CK(application_commands_execute(&req,&ctx,svc)==COMMAND_SERVICE_STATUS_OK);
 CK(!ctx.write_failed);
}
static void test_command_bridge(void)
{
 application_service_snapshot_t svc={0};
 oled_console_t console={0};
 fresh(0);application_runtime_bridge_reset();CK(application_runtime_bridge_initialize());
 svc.uptime_ms=kernel_ticks;CK(application_runtime_bridge_service(&svc));
 unsigned before=tx_count;
 app_command("applist",&svc);
 CK(strstr(cmd_output,"system.home")&&strstr(cmd_output,"device.info")&&strstr(cmd_output,"node.ramtest"));
 CK(tx_count==before&&command_service_registry_count()==41u);
 app_command("appstart 3",&svc);
 CK(strstr(cmd_output,"APP_START_OK")&&application_runtime_bridge_status().active_id==3u);
 for(unsigned i=0;i<120;++i){
  service(1);svc.uptime_ms=kernel_ticks;
  CK(application_runtime_bridge_service(&svc));
 }
 CK(application_runtime_bridge_apply_view(&console,1));
 CK(!memcmp(console.cells[2],"PASS CRC B70B4C26",17));
 CK(tx_count==before+99u);
 app_command("appstop",&svc);
 CK(strstr(cmd_output,"APP_STOP_OK")&&application_runtime_bridge_status().active_id==1u);
 puts("PASS ACTUAL_EXISTING_COMMAND_APPLICATION_BRIDGE_99_TRANSACTIONS_OLED_AND_HOME");
}

int main(void)
{
 uint8_t p[24];unsigned old;
 fresh(0);check_ready(1,0);
 CK(!node_transport_ram_request(DEUS_RAM_CLEAR,0,0,kernel_ticks));
 send(DEUS_RAM_CAPS,0,0);CK(result.length==6&&result.payload[3]==4);
 for(unsigned i=0;i<1024;){
  unsigned n=1024-i;if(n>22)n=22;
  put16(p,i);for(unsigned j=0;j<n;++j)p[j+2]=(uint8_t)(i+j);
  send(DEUS_RAM_APPEND,p,(uint8_t)(n+2));i+=n;
  CK(esp.ram.used==i);
 }
 send(DEUS_RAM_CRC32,0,0);
 CK(result.length==6&&!memcmp(result.payload,(uint8_t[]){0,4,0x26,0x4C,0x0B,0xB7},6));
 for(unsigned i=0;i<1024;){
  unsigned n=1024-i;if(n>21)n=21;
  put16(p,i);p[2]=(uint8_t)n;send(DEUS_RAM_READ,p,3);
  CK(result.length==3+n);
  for(unsigned j=0;j<n;++j)CK(result.payload[3+j]==(uint8_t)(i+j));
  i+=n;
 }
 CK(node_transport_submit_crc32((uint8_t[]){0x41},1,kernel_ticks));service(1);
 CK(esp.worker.completed_jobs==1);check_ready(1,0);
 old=tx_count;put16(p,1024);p[2]=0;
 CK(!node_transport_ram_request(DEUS_RAM_APPEND,p,3,kernel_ticks)&&tx_count==old);
 send(DEUS_RAM_CLEAR,0,0);CK(esp.ram.used==0);
 puts("PASS ACTUAL_TRANSPORT_1024B_REMOTE_RAM_CRC_LEGACY_AND_BOUNDS");
 fresh(0);send(DEUS_RAM_CAPS,0,0);
 put16(p,0);p[2]=9;drop_reply=1;
 CK(node_transport_ram_request(DEUS_RAM_APPEND,p,3,kernel_ticks));
 CK(esp.ram.used==1);old=tx_count;
 service(650);check_ready(1,1);
 service(1);check_ready(0,0);CK(tx_count==old&&!node_transport_ram_result_get(&result));
 drop_reply=0;CK(!node_transport_ram_request(DEUS_RAM_CAPS,0,0,kernel_ticks));
 CK(node_transport_start(0xABCD5678u,kernel_ticks));service(1);
 CK(esp.ram.used==0&&!node_transport_ram_result_get(&result));check_ready(1,0);
 puts("PASS AMBIGUOUS_APPEND_TIMEOUT_NO_REPLAY_FRESH_HELLO");
 for(unsigned mode=1;mode<=3;++mode){
  fresh(0);send(DEUS_RAM_CAPS,0,0);corrupt_reply=mode;
  put16(p,0);p[2]=42;
  CK(node_transport_ram_request(DEUS_RAM_APPEND,p,3,kernel_ticks));service(1);
  check_ready(1,1);CK(!node_transport_ram_result_get(&result));
  old=tx_count;service(650);check_ready(0,0);CK(old==tx_count);
 }
 puts("PASS FOREIGN_SEQUENCE_SESSION_AND_WRONG_APPEND_ACK_REJECTED");
 fresh(0);send(DEUS_RAM_CAPS,0,0);
 put16(p,0);p[2]=1;CK(node_transport_ram_request(DEUS_RAM_APPEND,p,3,kernel_ticks));
 arrival=kernel_ticks+651;old=tx_count;service(651);
 CK(tx_count==old&&!node_transport_ram_result_get(&result));check_ready(0,0);
 puts("PASS LATE_ACK_NOT_ACCEPTED");
 fresh(1);CK(node_transport_ram_request(DEUS_RAM_CAPS,0,0,kernel_ticks));service(1);
 CK(node_transport_ram_result_get(&result)&&result.error==DNL_ERR_UNSUPPORTED);
 check_ready(1,0);old=tx_count;
 CK(!node_transport_ram_request(DEUS_RAM_CLEAR,0,0,kernel_ticks)&&tx_count==old);
 CK(node_transport_submit_crc32((uint8_t[]){1},1,kernel_ticks));service(1);check_ready(1,0);
 puts("PASS LEGACY_UNSUPPORTED_PRESERVES_CRC");
 fresh(0);send(DEUS_RAM_CAPS,0,0);CK(node_transport_maintenance_enter());
 CK(!node_transport_ram_result_get(&result));CK(!node_transport_ram_request(DEUS_RAM_CAPS,0,0,kernel_ticks));
 node_transport_maintenance_leave();check_ready(0,0);
 puts("PASS EXCLUSIVE_MAINTENANCE_REVOKES_CAPABILITY");
 fresh(0);send(DEUS_RAM_CAPS,0,0);fail_write=1;
 CK(!node_transport_ram_request(DEUS_RAM_CLEAR,0,0,kernel_ticks));check_ready(0,0);
 CK(!node_transport_ram_result_get(&result));puts("PASS FAILED_UART_WRITE_REVOKES_SESSION");
 test_application();
 test_command_bridge();
 test_application_pending_ping();
 return 0;
}
