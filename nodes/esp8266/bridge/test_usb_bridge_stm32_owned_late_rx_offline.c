/* ESP01-016 STM32-owned GPIO0/EN + REAL usb_management.c dispatch.
 * Host MMIO and USB mocks ONLY. No device is accessed.
 * Distinct regression for qualified mode: disable 74880 startup ingress,
 * advance BOOT/EN FSM on task0 ticks, RX arm exactly once before ROM TX,
 * normal CLOSE releases boot strap, USB reset fail-closes EN.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/usb_device.h"
#include "drivers/usart2_node.h"
#include "kernel/binary_frame.h"
#include "kernel/binary_rpc.h"
#include "kernel/esp_bridge_core_v0.h"
#include "kernel/usb_management.h"
#include "kernel/asset_transfer.h"
#include "kernel/node_transport.h"
#include "kernel/time.h"
#include "kernel/esp_stm32_owner_v1.h"
#define CHECK(e) do { if(!(e)) { fprintf(stderr,"STM32_OWNER_USB_FAIL line=%u expr=%s\n",(unsigned)__LINE__,#e); exit(2); } } while (0)
volatile usb_device_diagnostics_t usb_device_diagnostics;
volatile uint32_t esp_gpio_mock_rcc_apb2enr;
volatile uint32_t esp_gpio_mock_gpio_b_crl;
volatile uint32_t esp_gpio_mock_gpio_b_bsrr;
volatile uint32_t esp_gpio_mock_gpio_b_idr;
volatile uint32_t esp_gpio_mock_gpio_b_odr;
static uint8_t inbound[512],outbound[64],rx_armed,rx_loss,maintenance,pending;
static uint32_t in_len,in_pos,out_len,arms,writes,reads,enters,leaves;
static uint32_t boot_begins,boot_ends,trace_begins,trace_ends;
static uint8_t rom_capture_active,rom_trace_active;
static uint32_t mocked_time;
static uint16_t request_id=20u;
static binary_rpc_workspace_t workspace;
static binary_rpc_binding_t binding;
int usb_management_is_configured(void) { return 1; }
int usb_management_try_getc(uint8_t *p) {
    if(in_pos>=in_len) { in_pos=in_len=0;return 0; }
    *p=inbound[in_pos++];return 1;
}
static int send_wire(void *ctx,const uint8_t *bytes,uint32_t length) {
    (void)ctx;
    CHECK(length<=sizeof(outbound));
    memcpy(outbound,bytes,length);
    out_len=length; return 1;
}
void asset_transfer_init(void) {}
void asset_transfer_reset_session(void) {}
void asset_transfer_poll(void) {}
int asset_transfer_handle_frame(const binary_frame_view_t *f,
  asset_transfer_send_wire_t s,void *c) { (void)f;(void)s;(void)c; return 0; }
void binary_rpc_init(binary_rpc_state_t *s,binary_rpc_workspace_t *w) {
    memset(s,0,sizeof(*s));s->workspace=w;
}
int binary_rpc_handle_frame(binary_rpc_state_t *s,
  const binary_frame_view_t *f,const binary_rpc_binding_t *b) {
    (void)s;(void)f;(void)b;return 0;
}
kernel_time_ms_t kernel_time_now(void) { return mocked_time; }
int kernel_time_reached(kernel_time_ms_t now,kernel_time_ms_t deadline) {
    return (int32_t)(now-deadline)>=0;
}
int kernel_time_elapsed(kernel_time_ms_t a,kernel_time_ms_t b) {
    return (int32_t)(mocked_time-a)>=(int32_t)b;
}
int node_transport_maintenance_enter(void) {
    CHECK(maintenance==0);
    ++enters;maintenance=1;rx_armed=0;return 1;
}
void node_transport_maintenance_leave(void) {
    CHECK(maintenance==1);
    ++leaves;maintenance=0;
}
uint8_t node_transport_maintenance_is_owned(void) {return maintenance;}
int node_transport_app_reset_begin(void) {return maintenance==0u && pending==0u;}
void node_transport_diagnostics_get(node_transport_diagnostics_t *out) {
    memset(out,0,sizeof(*out));out->pending=pending;
}
void usart2_node_rx_arm(void) { ++arms;rx_armed=1;rx_loss=0; }
void usart2_node_rx_disarm(void) {rx_armed=0;rx_loss=0;}
void usart2_node_rom_boot_capture_begin(void) {
    CHECK(rom_capture_active==0u);
    ++boot_begins;rom_capture_active=1u;usart2_node_rx_arm();
}
void usart2_node_rom_boot_capture_end(void) {
    if (rom_capture_active!=0u) {
        ++boot_ends;rom_capture_active=0u;usart2_node_rx_disarm();
    }
}
uint32_t usart2_node_rom_boot_status_bits(void) {return 0u;}
void usart2_node_rom_sync_trace_begin(void) {
    CHECK(rom_trace_active==0u && rx_armed!=0u);
    ++trace_begins;rom_trace_active=1u;
}
void usart2_node_rom_sync_trace_end(void) {
    if (rom_trace_active!=0u) {++trace_ends;rom_trace_active=0u;}
}
int usart2_node_write_frame(const uint8_t *p,uint32_t n) {
    CHECK(p!=0 && n>0);++writes;return 1;
}
int usart2_node_write_rom_sync46(const uint8_t *data,uint32_t length) {
    if (data == (const uint8_t *)0 || length != 46u) return 0;
    ++writes;return 1;
}
int usart2_node_try_read(usart2_node_sample_t *sample) {
    (void)sample;++reads;if(rx_loss) {rx_loss=0;return -1;}return 0;
}
static uint8_t status(void) {
    binary_frame_parser_t parser;binary_frame_view_t f;
    uint32_t i;int found=0;uint8_t ret=255;
    binary_frame_parser_init(&parser);
    for(i=0;i<out_len;++i) {
        if(binary_frame_parser_feed(&parser,outbound[i],&f)==BINARY_FRAME_FEED_FRAME_READY) {
            CHECK(f.frame_type==0x87u && f.payload_length==9u && f.request_id==request_id);
            ret=f.payload[7];++found;
        }
    }
    CHECK(found==1);return ret;
}
static uint8_t op(uint8_t kind,uint16_t seq,uint8_t n,uint8_t payload0) {
    uint8_t req[48]={0},wire[96];uint32_t bytes,i;
    ++request_id;out_len=0;
    req[0]=kind;req[1]=0x78;req[2]=0x56;req[3]=0x34;req[4]=0x12;
    req[5]=(uint8_t)seq;req[6]=(uint8_t)(seq>>8);req[7]=n;
    if(n)req[8]=payload0;
    bytes=binary_frame_encode(0x05u,0u,request_id,req,(uint16_t)(8u+n),wire,sizeof(wire));
    CHECK(bytes>0u && bytes<sizeof(inbound)-in_len);
    for(i=0;i<bytes;++i)inbound[in_len+i]=wire[i];
    in_len+=bytes;
    CHECK(usb_management_runtime_service(&binding)==0u);
    return status();
}
static void tick(uint32_t ms) {mocked_time=ms;CHECK(usb_management_runtime_service(&binding)==0u);}
int main(void) {
    usb_management_esp_bridge_diagnostics_t d;
    binding.send_wire=send_wire;
    CHECK(usb_management_runtime_init(&workspace)==1);
    CHECK(esp_stm32_owner_v1_can_enter()==1);
    CHECK(esp_gpio_mock_gpio_b_crl%256u==0x66u);
    CHECK((esp_gpio_mock_rcc_apb2enr&8u)!=0u);
    CHECK(op(1u,0u,0u,0u)==ESP_BRIDGE_OK);
    CHECK(maintenance==1 && enters==1 && arms==1 && rx_armed==1 && boot_begins==1);
    CHECK(esp_stm32_owner_v1_rom_tx_ready()==0);
    CHECK(esp_gpio_mock_gpio_b_bsrr==(1u<<16)); /* GPIO0 LOW, EN LOW */
    /* Normal20 actively captures 74880 boot text without RX loss.
     * No synthetic FE/NE/ORE is injected in this control test. */
    CHECK(rom_capture_active==1u && rx_loss==0u);
    tick(19u);CHECK(esp_stm32_owner_v1_rom_tx_ready()==0);
    tick(20u);CHECK(esp_stm32_owner_v1_rom_tx_ready()==0);
    tick(120u);CHECK(esp_stm32_owner_v1_rom_tx_ready()==1);
    CHECK(op(2u,1u,1u,0xC0u)==ESP_BRIDGE_OK);
    CHECK(writes==1u && arms==2u && boot_ends==1u &&
          rx_armed==1u && rx_loss==0u);
    CHECK(op(2u,2u,1u,0xC0u)==ESP_BRIDGE_OK);
    CHECK(writes==2u && arms==2u);
    CHECK(op(3u,3u,0u,0u)==ESP_BRIDGE_OK);
    CHECK(reads>0u);
    CHECK(op(4u,4u,0u,0u)==ESP_BRIDGE_OK);
    CHECK(maintenance==0u && leaves==1u && esp_stm32_owner_v1_rom_tx_ready()==0);
    CHECK(esp_gpio_mock_gpio_b_bsrr==1u); /* GPIO0 released, EN low */
    tick(140u); tick(240u);
    CHECK(esp_stm32_owner_v1_can_enter()==1); /* recovery even without app HELLO */
    /* Exact ROM SYNC-only OPEN cannot write firmware. A lost USB session
     * after settling must return ESP to normal app automatically, without
     * making BOOT/EN unusable until a physical STM32 reset. */
    CHECK(op(ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,0u,0u,0u)==ESP_BRIDGE_OK);
    CHECK(maintenance==1u && rx_armed==1u && boot_begins==2u);
    tick(260u);tick(360u);
    CHECK(esp_stm32_owner_v1_rom_tx_ready()==1);
    ++usb_device_diagnostics.bus_reset_count;
    tick(361u);
    CHECK(maintenance==0u && leaves==2u);
    CHECK(esp_gpio_mock_gpio_b_bsrr==1u); /* GPIO0 released, EN low */
    tick(381u);tick(481u);
    CHECK(esp_stm32_owner_v1_can_enter()==1);
    pending=1u;
    CHECK(esp_stm32_owner_v1_can_enter()==0);
    pending=0u;
    CHECK(op(1u,0u,0u,0u)==ESP_BRIDGE_OK);
    CHECK(maintenance==1u && arms==4u && rx_armed==1u &&
          boot_begins==3u);
    /* A USB bus reset abort during unknown ROM state must pull EN LOW. */
    ++usb_device_diagnostics.bus_reset_count;
    tick(482u);
    CHECK(maintenance==0u && leaves==3u);
    CHECK(esp_stm32_owner_v1_can_enter()==0);
    CHECK(esp_stm32_owner_v1_rom_tx_ready()==0);
    CHECK(esp_gpio_mock_gpio_b_bsrr==1u); /* gpio0 released on fault */
    usb_management_esp_bridge_diagnostics_get(&d);
    CHECK(d.active==0u && d.node_maintenance_owned==0u && d.split_adapter_profile==0u);
    CHECK(boot_ends==3u && rom_capture_active==0u);
    CHECK(trace_begins==0u && trace_ends==0u);
    puts("STM32_OWNER_USB_74880_BOOT_CAPTURE_AND_BOUNDARY=PASS");
    puts("STM32_OWNER_USB_FSM_TIMING_AND_ROM_RX_ARM_ON_FIRST_TX=PASS");
    puts("STM32_OWNER_USB_NORMAL_CLOSE_AND_MISSING_APP_RECOVERY=PASS");
    puts("STM32_OWNER_USB_BUS_RESET_FAIL_CLOSED=PASS");
    puts("STM32_OWNER_USB_REAL_DISPATCH_QUALIFIED=PASS NO_DEVICE_ACCESS=YES");
    return 0;
}
