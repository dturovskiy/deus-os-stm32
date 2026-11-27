/* ESP01-016 dedicated STM32F103C8 maintenance image: DISARMED LINK PROBE.
 *
 * SOURCE-ONLY / NOT FOR DEVICE INSTALLATION. This is a genuine STM32 boot-
 * relocated application using the existing startup.s/USB FS/USART2 drivers
 * and ROM RX / RAM TX SHA256 / app-only Flash grammar compiled together.
 *
 * No ESP GPIO init, no ESP EN/GPIO0 toggles, no UART2 TX, no FLASH begin,
 * no ROM entry, no RF. The USB command parser NEVER accepts any mutating
 * opcode, and no control-field can enable mutation. An exact owner-approved
 * hardware build will require a different reviewed source and physical GO.
 * Not compatible yet with ordinary deus-cp binary RPC; maintenance test
 * protocol is explicitly dedicated to this offline linker/USB probe.
 */
#include <stdint.h>
#include "drivers/stm32f103_clock.h"
#include "drivers/usart2_node.h"
#include "drivers/usb_device.h"
#include "kernel/esp016_rom_reply_gate_v0.h"
#include "kernel/esp016_rom_tx_gate_v0.h"
#include "kernel/esp016_app_flash_gate_v0.h"
#include "kernel/esp016_maintenance_session_v0.h"

#define PROBE_MAGIC0 0xD5u
#define PROBE_MAGIC1 0x16u
#define PROBE_VERSION 0x01u
#define PROBE_CMD_PING 0x01u
#define PROBE_CMD_STATUS 0x02u
#define PROBE_DENIED 0x01u
#define PROBE_OK 0x00u
#define PROBE_REQ 8u
#define PROBE_REP 12u
#define REG32(a) (*(volatile uint32_t *)(a))
#define SCB_AIRCR REG32(0xE000ED0Cu)

/* Only source-qualified READ-ONLY USB replies are exposed. No authorizer. */
/* ONE shared state allocation: no double ROM/Flash RAM buffers.
 * Session remains COLD; no USB opcode can call session_begin(). */
static esp016_maintenance_session_v0_t maintenance_session;
#define maintenance_rom_rx (maintenance_session.rom_rx)
#define maintenance_rom_tx (maintenance_session.rom_tx)
#define maintenance_flash (maintenance_session.flash)
static uint8_t usb_in[PROBE_REQ];
static uint8_t usb_reply[PROBE_REP];
static uint8_t pending_response;
static uint8_t request_index;
static uint32_t usb_drop_baseline;
static uint32_t usb_error_baseline;
static uint32_t usb_bus_reset_baseline;
static uint8_t sticky_usb_fault;
static uint8_t configured_seen;

static uint16_t crc16(const uint8_t *p, uint8_t n)
{
    uint16_t crc = 0xFFFFu;
    uint8_t i, bit;
    for (i = 0u; i < n; ++i) {
        crc ^= (uint16_t)p[i];
        for (bit = 0u; bit < 8u; ++bit) {
            crc = (crc & 1u) != 0u ?
                (uint16_t)((crc >> 1) ^ 0xA001u) : (uint16_t)(crc >> 1);
        }
    }
    return crc;
}

static void process_request(void)
{
    uint16_t incoming = (uint16_t)usb_in[6] |
        (uint16_t)((uint16_t)usb_in[7] << 8);
    uint8_t command = usb_in[3];
    uint8_t status = PROBE_DENIED;
    uint16_t check;
    if (usb_in[0] != PROBE_MAGIC0 ||
        usb_in[1] != PROBE_MAGIC1 ||
        usb_in[2] != PROBE_VERSION ||
        incoming != crc16(usb_in, 6u)) {
        sticky_usb_fault = 1u;
        return; /* malformed host bytes elicit no executable action */
    }
    if (sticky_usb_fault == 0u &&
        (command == PROBE_CMD_PING || command == PROBE_CMD_STATUS))
        status = PROBE_OK;
    usb_reply[0] = PROBE_MAGIC0;
    usb_reply[1] = PROBE_MAGIC1;
    usb_reply[2] = PROBE_VERSION;
    usb_reply[3] = command;
    usb_reply[4] = status;
    usb_reply[5] = 0x01u; /* permanent DISARMED bit, no HOST override */
    usb_reply[6] = usb_in[4];
    usb_reply[7] = usb_in[5];
    usb_reply[8] = (uint8_t)maintenance_rom_rx.state;
    usb_reply[9] = (uint8_t)maintenance_rom_tx.phase;
    check = crc16(usb_reply, 10u);
    usb_reply[10] = (uint8_t)check;
    usb_reply[11] = (uint8_t)(check >> 8);
    pending_response = 1u;
}
static void service_usb(void)
{
    uint8_t c;
    if (usb_management_is_configured() == 0) {
        request_index = 0u;
        pending_response = 0u;
        return;
    }
    if (configured_seen == 0u) {
        /* First USB enumeration includes a legitimate USB bus reset.
         * Take the baseline only AFTER initial configuration; otherwise
         * the first real host connection would fault itself. Once set,
         * any later bus reset remains sticky uncertainty. */
        usb_drop_baseline = usb_device_diagnostics.management_rx_drop_count;
        usb_error_baseline = usb_device_diagnostics.error_count;
        usb_bus_reset_baseline = usb_device_diagnostics.bus_reset_count;
        configured_seen = 1u;
    }
    if (usb_device_diagnostics.management_rx_drop_count !=
            usb_drop_baseline ||
        usb_device_diagnostics.error_count != usb_error_baseline) {
        sticky_usb_fault = 1u;
    }
    if (usb_device_diagnostics.bus_reset_count !=
            usb_bus_reset_baseline) {
        /* An ambiguous disconnect invalidates any frame, even for
         * this permanently disarmed variant. Never auto-resume. */
        sticky_usb_fault = 1u;
    }
    if (pending_response != 0u) {
        if (usb_management_write_span_atomic(usb_reply, PROBE_REP) != 0) {
            pending_response = 0u;
        }
        return;
    }
    while (usb_management_try_getc(&c) != 0) {
        if (request_index == 0u && c != PROBE_MAGIC0)
            continue;
        usb_in[request_index++] = c;
        if (request_index == PROBE_REQ) {
            request_index = 0u;
            process_request();
            break;
        }
    }
}
/* USB request service is mock-tested on native GCC, while only the
 * genuine ARM build contains the IRQ vectors and MMIO boot entry. */
#ifndef DEUS_ESP016_PROBE_HOST_MOCK
void USART2_IRQHandler(void)
{
    /* Driver is initialized but RX remains DISARMED; it cannot be
     * used to enter ROM or transmit any command. */
    (void)usart2_node_irq_service(0u);
}
void USART1_IRQHandler(void) { /* unused IRQ37 */ }
void SysTick_Handler(void) { /* disarmed image has no SysTick */ }
void PendSV_Handler(void) { /* scheduler intentionally absent */ }
void SVC_Handler(void) { /* scheduler intentionally absent */ }
void fault_capture(const uint32_t *stack, uint32_t exc_return,
                   uint32_t exception_number)
{
    (void)stack; (void)exc_return; (void)exception_number;
    __asm volatile ("cpsid i" ::: "memory");
    for (;;) { __asm volatile ("wfi"); }
}
void kernel_main(void)
{
    uint32_t clk = stm32f103_clock_init_72mhz();
    if (clk != 72000000u) {
        for (;;) { __asm volatile ("nop"); }
    }

    /* Probe functions are LINKED and real STM32 state is allocated,
     * but NOT connected to USB mutating commands or USART2 output. */
    esp016_maintenance_session_v0_init(&maintenance_session);
    /* No physical admission: session.state=COLD, no callback installed. */

    usart2_node_init();
    usart2_node_rx_disarm();
    if (usb_device_init(clk) == 0) {
        for (;;) { __asm volatile ("nop"); }
    }
    usb_drop_baseline = usb_device_diagnostics.management_rx_drop_count;
    usb_error_baseline = usb_device_diagnostics.error_count;
    usb_bus_reset_baseline = usb_device_diagnostics.bus_reset_count;
    __asm volatile ("cpsie i" ::: "memory");
    for (;;) {
        service_usb();
        /* Thread-mode only; no GPIO0/EN and no USART2 TX. */
        __asm volatile ("nop");
    }
}
#endif /* DEUS_ESP016_PROBE_HOST_MOCK: test-only omission of ARM ISR */
