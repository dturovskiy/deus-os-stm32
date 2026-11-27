#include <stdint.h>
#include "kernel/time.h"
#include "drivers/ssd1306.h"
#include "drivers/iwdg.h"
#include "drivers/i2c1.h"
#include "drivers/status_led.h"
#include "drivers/stm32f103_clock.h"
#include "drivers/usart1.h"
#include "drivers/usart2_node.h"
#include "kernel/node_transport.h"
#include "kernel/esp_stm32_owner_v1.h"
#include "deus_node_link.h"
#include "drivers/usb_device.h"
#include "gfx/mono_fb.h"
#include "gfx/font5x7.h"
#include "gfx/text_renderer.h"
#include "kernel/oled_console.h"
#include "kernel/oled_status_bar.h"
#include "kernel/oled_ui_layout.h"
#include "kernel/scheduler.h"
#include "kernel/scheduler_diagnostics.h"
#include "kernel/command_service.h"
#include "kernel/application_runtime.h"
#include "kernel/application_runtime_bridge.h"
#include "kernel/application_commands.h"
#include "kernel/asset_persistence.h"
#include "kernel/binary_frame.h"
#include "kernel/binary_rpc.h"
#include "kernel/usb_management.h"
#include "kernel/system_identity.h"
#include "kernel/system_service_state.h"

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define OLED_GLYPH_ADVANCE 6u

#ifdef DEUS_NODE_RAM_CLIENT_V0_ENABLE
/* Actual ARM14 callback graph: 952 B C path before saved context.
 * Reserve an additional 512 B in the distributed candidate only. */
#define PRODUCTION_CONSOLE_STACK_WORDS 384u
#else
#define PRODUCTION_CONSOLE_STACK_WORDS 256u
#endif
#define PRODUCTION_CONSOLE_STACK_BYTES \
    (PRODUCTION_CONSOLE_STACK_WORDS * 4u)
#define PRODUCTION_CONSOLE_MIN_MARGIN_BYTES 256u
#define PRODUCTION_HEARTBEAT_STACK_WORDS 128u
#define PRODUCTION_HEARTBEAT_STACK_BYTES \
    (PRODUCTION_HEARTBEAT_STACK_WORDS * 4u)
#define PRODUCTION_HEARTBEAT_MIN_MARGIN_BYTES 256u
#define PRODUCTION_HEARTBEAT_PERIOD_MS 500u
#define PRODUCTION_IWDG_PRESCALER IWDG_PRESCALER_DIV256
#define PRODUCTION_IWDG_RELOAD 1249u
#define PRODUCTION_IWDG_SPIN_LIMIT 1000000u
#define PRODUCTION_UART_RX_EVENT           (1u << 0)
#define PRODUCTION_ESP_RX_EVENT            (1u << 1)
#define PRODUCTION_USB_MANAGEMENT_RX_EVENT (1u << 2)
#define PRODUCTION_CONSOLE_RX_EVENTS       \
    (PRODUCTION_UART_RX_EVENT | \
     PRODUCTION_ESP_RX_EVENT | \
     PRODUCTION_USB_MANAGEMENT_RX_EVENT)
#define BOOT_DESKTOP_UI_SPLASH_MIN_MS 1000u
#define BOOT_DESKTOP_UI_POLL_MS       250u

typedef enum
{
    BOOT_DESKTOP_UI_SPLASH = 0,
    BOOT_DESKTOP_UI_HOME = 1
} boot_desktop_ui_state_t;

typedef struct
{
    uint8_t state;
    uint8_t system_indicator;
    uint8_t usb_indicator;
    uint8_t network_indicator;
    uint32_t total_minutes;
} boot_desktop_ui_snapshot_t;

/* Cortex-M3 SysTick */
#define SYST_CSR        REG32(0xE000E010u)
#define SYST_RVR        REG32(0xE000E014u)
#define SYST_CVR        REG32(0xE000E018u)

#define SYST_ENABLE     (1u << 0)
#define SYST_TICKINT    (1u << 1)
#define SYST_CLKSOURCE  (1u << 2)

/* Cortex-M3 System Control Block */
#define SCB_ICSR        REG32(0xE000ED04u)
#define SCB_VTOR        REG32(0xE000ED08u)
#define SCB_SHCSR       REG32(0xE000ED24u)
#define SCB_CFSR        REG32(0xE000ED28u)
#define SCB_HFSR        REG32(0xE000ED2Cu)
#define SCB_DFSR        REG32(0xE000ED30u)
#define SCB_MMFAR       REG32(0xE000ED34u)
#define SCB_BFAR        REG32(0xE000ED38u)
#define SCB_AFSR        REG32(0xE000ED3Cu)

#define SHCSR_MEMFAULTENA (1u << 16)
#define SHCSR_BUSFAULTENA (1u << 17)
#define SHCSR_USGFAULTENA (1u << 18)

#define SRAM_START      0x20000000u
#define SRAM_END        0x20005000u
#define FAULT_MAGIC     0xFA17FA17u

extern uint32_t _smsp_stack;
extern uint32_t _emsp_guard;
extern uint32_t _estack;

#define MSP_STACK_RESERVED_BYTES 2048u
#define MSP_STACK_GUARD_BYTES      64u
#define MSP_STACK_CAPACITY_BYTES (MSP_STACK_RESERVED_BYTES - MSP_STACK_GUARD_BYTES)
#define MSP_STACK_FILL_PATTERN   0xA5A5A5A5u
#define MSP_STACK_GUARD_PATTERN  0xD15EA5E5u

typedef struct
{
    uint32_t magic;
    uint32_t exception_number;
    uint32_t exc_return;
    uint32_t stacked_sp;
    uint32_t stack_valid;

    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r12;
    uint32_t lr;
    uint32_t pc;
    uint32_t xpsr;

    uint32_t icsr;
    uint32_t vtor;
    uint32_t shcsr;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t dfsr;
    uint32_t mmfar;
    uint32_t bfar;
    uint32_t afsr;
} fault_record_t;

volatile uint32_t kernel_ticks;
volatile fault_record_t fault_record;

static uint8_t oled_framebuffer[SSD1306_FRAMEBUFFER_BYTES];
static mono_fb_t oled_surface;
static oled_console_t oled_console_state;
static oled_status_bar_t boot_desktop_ui_status;

static uint32_t production_console_stack
    [PRODUCTION_CONSOLE_STACK_WORDS]
    __attribute__((aligned(8)));

static uint32_t production_console_task_cookie;
static volatile uint32_t production_console_task_started;
static volatile uint32_t production_console_wait_count;
static volatile uint32_t production_console_wake_count;
static volatile uint32_t production_console_wake_events;
static volatile uint32_t production_console_command_count;
static volatile uint32_t production_console_fault;

static uint32_t production_heartbeat_stack
    [PRODUCTION_HEARTBEAT_STACK_WORDS]
    __attribute__((aligned(8)));

static uint32_t production_heartbeat_task_cookie;
static volatile uint32_t production_heartbeat_task_started;
static volatile uint32_t production_heartbeat_count;
static volatile uint32_t production_heartbeat_led_on;
static volatile uint32_t production_heartbeat_fault;
static volatile uint32_t production_watchdog_active;
static volatile uint32_t production_watchdog_reload_count;
static uint32_t production_reset_flags;
static uint32_t production_iwdg_reset;

static boot_desktop_ui_state_t boot_desktop_ui_state;
static kernel_time_ms_t boot_desktop_ui_splash_started_at;
static uint32_t boot_desktop_ui_splash_visible;
static uint32_t boot_desktop_ui_initialized;
static uint32_t boot_desktop_ui_snapshot_valid;
static uint32_t boot_desktop_ui_panel_initialized;
static uint32_t boot_desktop_ui_layout_revision;
static boot_desktop_ui_snapshot_t boot_desktop_ui_last_snapshot;

static command_service_status_t console_execute_request(
    const command_service_request_t *request,
    command_service_context_t *context,
    void *handler_context);

kernel_time_ms_t kernel_time_now(void)
{
    return kernel_ticks;
}

int kernel_time_reached(kernel_time_ms_t now, kernel_time_ms_t deadline)
{
    return (int32_t)(now - deadline) >= 0;
}

int kernel_time_elapsed(kernel_time_ms_t start, kernel_time_ms_t duration)
{
    return (kernel_time_ms_t)(kernel_time_now() - start) >= duration;
}

static void production_reset_cause_capture(void)
{
    production_reset_flags = stm32f103_reset_flags_capture_and_clear();
    production_iwdg_reset =
        (stm32f103_reset_was_iwdg(production_reset_flags) != 0) ? 1u : 0u;
}

static void production_watchdog_reload(void)
{
    if (production_watchdog_active != 0u)
    {
        iwdg_reload();
        ++production_watchdog_reload_count;
    }
}

static int console_uart_write_byte(void *context, uint8_t byte)
{
    (void)context;
    return usart1_write_byte(byte);
}



static int binary_rpc_management_send_wire(
    void *context,
    const uint8_t *data,
    uint32_t length)
{
    (void)context;
    return usb_management_write_span_atomic(data, length);
}

static binary_rpc_workspace_t production_binary_rpc_workspace;

static const binary_rpc_binding_t usb_management_binary_rpc_binding =
{
    binary_rpc_management_send_wire,
    (void *)0,
    console_execute_request,
    (void *)0,
    PRODUCTION_USB_MANAGEMENT_RX_EVENT,
    BINARY_RPC_CAPABILITY_FLAGS_MANAGEMENT
};

static void console_write(
    command_service_context_t *context,
    const char *text)
{
    (void)command_service_write(context, text);
}

static void console_write_line(
    command_service_context_t *context,
    const char *text)
{
    (void)command_service_write_line(context, text);
}

static void console_write_hex32(
    command_service_context_t *context,
    uint32_t value)
{
    (void)command_service_write_hex32(context, value);
}

static int uart_try_getc(char *c)
{
    return usart1_try_read(c);
}

void USART1_IRQHandler(void)
{
    if (usart1_irq_service() != 0)
    {
        scheduler_event_signal(PRODUCTION_UART_RX_EVENT);
    }
}

void USART2_IRQHandler(void)
{
    if (usart2_node_irq_service(kernel_ticks) != 0)
    {
        scheduler_event_signal(PRODUCTION_ESP_RX_EVENT);
    }
}


static void usb_management_rx_event_notify(void)
{
    scheduler_event_signal(PRODUCTION_USB_MANAGEMENT_RX_EVENT);
}

static void uart_emergency_write(const char *text)
{
    while (*text != '\0')
    {
        if (usart1_write_byte((uint8_t)*text) == 0)
        {
            return;
        }
        ++text;
    }
}

static void uart_emergency_write_hex32(uint32_t value)
{
    static const char hex[] = "0123456789ABCDEF";

    uart_emergency_write("0x");

    for (uint32_t shift = 28u;; shift -= 4u)
    {
        if (usart1_write_byte((uint8_t)hex[(value >> shift) & 0xFu]) == 0)
        {
            return;
        }

        if (shift == 0u)
        {
            break;
        }
    }
}

static void uart_emergency_write_line(const char *text)
{
    uart_emergency_write(text);
    uart_emergency_write("\r\n");
}

static void uart_boot_banner(uint32_t core_clock_hz)
{
    uart_emergency_write_line("STM32 OS");
    uart_emergency_write_line("BOOT OK");

    uart_emergency_write("SYSCLK=");
    uart_emergency_write_hex32(core_clock_hz);
    uart_emergency_write("\r\n");

    uart_emergency_write("TICK_HZ=");
    uart_emergency_write_hex32(1000u);
    uart_emergency_write("\r\n");

    uart_emergency_write("FAULTREC=");
    uart_emergency_write_hex32((uint32_t)&fault_record);
    uart_emergency_write("\r\n");
}

typedef struct
{
    char data[COMMAND_SERVICE_LINE_CAPACITY];
    uint32_t length;
    command_service_context_t context;
} console_command_state_t;

static console_command_state_t uart_command_state =
{
    { 0 },
    0u,
    {
        console_uart_write_byte,
        (void *)0,
        PRODUCTION_UART_RX_EVENT,
        0u
    }
};

static void oled_fb_draw_char_1x(uint32_t x, uint32_t y, char c)
{
    const mono_font_metrics_t *metrics = font5x7_metrics();
    const uint8_t *glyph = font5x7_glyph(c);
    uint32_t column;
    uint32_t row;

    for (column = 0u; column < metrics->glyph_width; ++column)
    {
        uint8_t bits = glyph[column];

        for (row = 0u; row < metrics->glyph_height; ++row)
        {
            int value =
                (bits & (uint8_t)(1u << row)) != 0u;

            mono_fb_set_pixel(
                &oled_surface,
                (int32_t)(x + column),
                (int32_t)(y + row),
                value);
        }
    }
}

static void oled_fb_draw_text_1x(uint32_t x, uint32_t y, const char *text)
{
    while ((*text != '\0') && (x < SSD1306_WIDTH))
    {
        oled_fb_draw_char_1x(x, y, *text);
        x += OLED_GLYPH_ADVANCE;
        ++text;
    }
}

static int ssd1306_show_text_demo(void)
{
    if (ssd1306_init() == 0)
    {
        return 0;
    }

    mono_fb_clear(&oled_surface);
    mono_fb_rect(
        &oled_surface,
        0,
        0,
        (int32_t)SSD1306_WIDTH,
        (int32_t)SSD1306_HEIGHT,
        1);
    oled_fb_draw_text_1x(43u, 12u, "DEUS OS");

    if (ssd1306_present_full(oled_framebuffer) == 0)
    {
        return 0;
    }

    return ssd1306_display_on();
}

static void console_oled_text(command_service_context_t *context)
{
    if (ssd1306_show_text_demo() != 0)
    {
        console_write_line(context, "OLED_TEXT_OK");
    }
    else
    {
        console_write_line(context, "OLED_TEXT_ERR");
    }
}

static void oled_renderer_write(
    mono_rect_t clip,
    int32_t x,
    int32_t y,
    const char *text)
{
    while (*text != '\0')
    {
        text_renderer_draw_cell(
            &oled_surface,
            clip,
            x,
            y,
            *text);

        x += 6;
        ++text;
    }
}

static int ssd1306_show_generic_renderer_test(void)
{
    static const mono_rect_t clip =
    {
        1,
        1,
        126,
        30
    };

    if (ssd1306_init() == 0)
    {
        return 0;
    }

    mono_fb_clear(&oled_surface);
    mono_fb_rect(
        &oled_surface,
        0,
        0,
        (int32_t)SSD1306_WIDTH,
        (int32_t)SSD1306_HEIGHT,
        1);

    /*
     * All rows go through the same generic per-pixel path.
     * There is deliberately no page-aligned renderer optimization.
     */
    oled_renderer_write(clip, 8, 8, "GENERIC");
    oled_renderer_write(clip, 8, 16, "OPAQUE");
    oled_renderer_write(clip, 8, 24, "EDGE");

    /*
     * Opaque overwrite test.
     * The final cell must contain only I. Any remaining M pixels indicate
     * that background/spacer pixels were not deterministically overwritten.
     */
    text_renderer_draw_cell(&oled_surface, clip, 80, 16, 'M');
    text_renderer_draw_cell(&oled_surface, clip, 80, 16, 'I');

    /*
     * Right-edge clip test.
     * R occupies x=122..126. Its spacer column would be x=127, which belongs
     * to the frame and is outside the clip rectangle.
     */
    text_renderer_draw_cell(&oled_surface, clip, 122, 8, 'R');

    /*
     * Bottom-edge clip test.
     * EDGE glyph pixels occupy y=24..30. Cell spacer row y=31 belongs to the
     * frame and is outside the clip rectangle.
     */

    if (ssd1306_present_full(oled_framebuffer) == 0)
    {
        return 0;
    }

    return ssd1306_display_on();
}

static void console_oled_render(command_service_context_t *context)
{
    if (text_renderer_fast_path_self_test() == 0)
    {
        console_write_line(context, "OLED_RENDER_EQ_ERR");
        return;
    }

    console_write_line(context, "OLED_RENDER_EQ_OK");

    if (ssd1306_show_generic_renderer_test() != 0)
    {
        console_write_line(context, "OLED_RENDER_OK");
    }
    else
    {
        console_write_line(context, "OLED_RENDER_ERR");
    }
}

static void oled_ui_fill_console_proof(void)
{
    oled_console_clear(&oled_console_state);

    oled_console_write(
        &oled_console_state,
        "ABCDEFGHIJKLMNOPQRSTU");

    oled_console_write_line(
        &oled_console_state,
        "ROW2 OPAQUE");

    oled_console_write(
        &oled_console_state,
        "ROW3 BOTTOM");

    /*
     * Leave the cursor in the pending-next-line state.
     * Do not inject hidden text: Slice 5 makes that state scrollable.
     */
    oled_console_putc(
        &oled_console_state,
        '\n');
}

static int ssd1306_show_ui_layout(
    const oled_ui_layout_t *layout)
{
    oled_status_bar_t status;

    if (
        (layout == (const oled_ui_layout_t *)0) ||
        (oled_ui_layout_validate(layout) == 0)
    ) {
        return 0;
    }

    if (ssd1306_init() == 0)
    {
        return 0;
    }

    mono_fb_clear(&oled_surface);
    mono_fb_mark_all_dirty(&oled_surface);

    oled_status_bar_init(&status);
    oled_status_bar_set_time(
        &status,
        0u,
        0u);

    oled_status_bar_render(
        &status,
        &oled_surface,
        layout->status_rect);

    oled_ui_fill_console_proof();

    oled_console_render(
        &oled_console_state,
        &oled_surface,
        layout->console_rect);

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    return ssd1306_display_on();
}

static int ssd1306_show_console_test(void)
{
    return ssd1306_show_ui_layout(
        oled_ui_layout_default());
}

static void oled_ui_fill_scroll_proof(void)
{
    oled_console_clear(&oled_console_state);

    oled_console_write_line(
        &oled_console_state,
        "SCROLL ONE");

    oled_console_write_line(
        &oled_console_state,
        "SCROLL TWO");

    oled_console_write_line(
        &oled_console_state,
        "SCROLL THREE");

    oled_console_write_line(
        &oled_console_state,
        "SCROLL FOUR");
}

static int ssd1306_show_scroll_test(void)
{
    const oled_ui_layout_t *layout;
    oled_status_bar_t status;

    layout = oled_ui_layout_default();

    if (
        (layout == (const oled_ui_layout_t *)0) ||
        (oled_ui_layout_validate(layout) == 0)
    ) {
        return 0;
    }

    if (ssd1306_init() == 0)
    {
        return 0;
    }

    mono_fb_clear(&oled_surface);
    mono_fb_mark_all_dirty(&oled_surface);

    oled_status_bar_init(&status);
    oled_status_bar_set_time(
        &status,
        0u,
        0u);

    oled_status_bar_render(
        &status,
        &oled_surface,
        layout->status_rect);

    oled_ui_fill_scroll_proof();

    oled_console_render(
        &oled_console_state,
        &oled_surface,
        layout->console_rect);

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    return ssd1306_display_on();
}

static void console_oled_scroll(command_service_context_t *context)
{
    if (oled_console_scroll_self_test() == 0)
    {
        console_write_line(context, "OLED_SCROLL_STATE_ERR");
        console_write_line(context, "OLED_SCROLL_ERR");
        return;
    }

    console_write_line(context, "OLED_SCROLL_STATE_OK");

    if (ssd1306_show_scroll_test() != 0)
    {
        console_write_line(context, "OLED_SCROLL_OK");
    }
    else
    {
        console_write_line(context, "OLED_SCROLL_ERR");
    }
}

static int ssd1306_show_dirty_present_test(
    command_service_context_t *context)
{
    const oled_ui_layout_t *layout;
    oled_status_bar_t status;
    ssd1306_present_stats_t stats;
    uint32_t min_x;
    uint32_t max_x;
    uint32_t payload_bytes;

    if (context == (command_service_context_t *)0)
    {
        return 0;
    }

    if (mono_fb_dirty_region_self_test() == 0)
    {
        return 0;
    }

    layout = oled_ui_layout_default();

    if (
        (layout == (const oled_ui_layout_t *)0) ||
        (oled_ui_layout_validate(layout) == 0)
    ) {
        return 0;
    }

    if (ssd1306_init() == 0)
    {
        return 0;
    }

    /*
     * Full-width compatibility baseline: four pages, each one exact
     * 0..127 span. This is the historical 572-payload-byte refresh cost.
     */
    mono_fb_clear(&oled_surface);
    mono_fb_mark_all_dirty(&oled_surface);

    if (mono_fb_dirty_pages(&oled_surface) != 0x0Fu)
    {
        return 0;
    }

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    ssd1306_present_stats_get(&stats);
    payload_bytes =
        stats.window_payload_bytes +
        stats.data_payload_bytes;

    if (
        (payload_bytes != 572u) ||
        (stats.window_payload_bytes != 28u) ||
        (stats.data_payload_bytes != 544u) ||
        (stats.i2c_write_count != 36u) ||
        (stats.presented_pages != 4u) ||
        (mono_fb_dirty_pages(&oled_surface) != 0u)
    ) {
        return 0;
    }

    command_service_write_hex_line(context, "OLED_DIRTY_BASELINE_PAYLOAD=", payload_bytes);

    command_service_write_hex_line(context, "OLED_DIRTY_BASELINE_WRITES=", stats.i2c_write_count);

    /* Clean present must perform no I2C transaction at all. */
    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    ssd1306_present_stats_get(&stats);

    if (
        (stats.window_payload_bytes != 0u) ||
        (stats.data_payload_bytes != 0u) ||
        (stats.i2c_write_count != 0u) ||
        (stats.presented_pages != 0u)
    ) {
        return 0;
    }

    console_write_line(context, "OLED_DIRTY_IDLE_ZERO_IO_OK");

    /* One changed framebuffer byte must transfer one exact column only. */
    mono_fb_set_pixel(
        &oled_surface,
        40,
        16,
        1);

    if (
        (mono_fb_dirty_pages(&oled_surface) != 0x04u) ||
        (mono_fb_dirty_span(
            &oled_surface,
            2u,
            &min_x,
            &max_x) == 0) ||
        (min_x != 40u) ||
        (max_x != 40u)
    ) {
        return 0;
    }

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    ssd1306_present_stats_get(&stats);
    payload_bytes =
        stats.window_payload_bytes +
        stats.data_payload_bytes;

    if (
        (payload_bytes != 9u) ||
        (stats.i2c_write_count != 2u) ||
        (stats.presented_pages != 1u) ||
        (mono_fb_dirty_pages(&oled_surface) != 0u)
    ) {
        return 0;
    }

    command_service_write_hex_line(context, "OLED_DIRTY_NARROW_PAYLOAD=", payload_bytes);

    /*
     * Establish exact status reference 00:00, then prove 00:00 -> 00:01
     * touches only the final 3-pixel digit region.
     */
    mono_fb_clear(&oled_surface);
    mono_fb_mark_all_dirty(&oled_surface);
    oled_status_bar_init(&status);
    oled_status_bar_render(
        &status,
        &oled_surface,
        layout->status_rect);

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    oled_status_bar_set_time(&status, 0u, 1u);
    oled_status_bar_render(
        &status,
        &oled_surface,
        layout->status_rect);

    if (
        (mono_fb_dirty_pages(&oled_surface) != 0x01u) ||
        (mono_fb_dirty_span(
            &oled_surface,
            0u,
            &min_x,
            &max_x) == 0) ||
        (min_x < 123u) ||
        (max_x > 125u)
    ) {
        return 0;
    }

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    ssd1306_present_stats_get(&stats);
    payload_bytes =
        stats.window_payload_bytes +
        stats.data_payload_bytes;

    if (
        (payload_bytes > 11u) ||
        (stats.i2c_write_count != 2u) ||
        (stats.presented_pages != 1u)
    ) {
        return 0;
    }

    command_service_write_hex_line(context, "OLED_DIRTY_TIME_MIN_X=", min_x);
    command_service_write_hex_line(context, "OLED_DIRTY_TIME_MAX_X=", max_x);
    command_service_write_hex_line(context, "OLED_DIRTY_TIME_PAYLOAD=", payload_bytes);

    /* Default reference USB is FILLED; change only USB to RING. */
    oled_status_bar_set_indicators(
        &status,
        OLED_STATUS_INDICATOR_FILLED,
        OLED_STATUS_INDICATOR_RING,
        OLED_STATUS_INDICATOR_RING);
    oled_status_bar_render(
        &status,
        &oled_surface,
        layout->status_rect);

    if (
        (mono_fb_dirty_pages(&oled_surface) != 0x01u) ||
        (mono_fb_dirty_span(
            &oled_surface,
            0u,
            &min_x,
            &max_x) == 0) ||
        (min_x < 8u) ||
        (max_x > 12u)
    ) {
        return 0;
    }

    if (ssd1306_present(&oled_surface) == 0)
    {
        return 0;
    }

    ssd1306_present_stats_get(&stats);
    payload_bytes =
        stats.window_payload_bytes +
        stats.data_payload_bytes;

    if (
        (payload_bytes > 13u) ||
        (stats.i2c_write_count != 2u) ||
        (stats.presented_pages != 1u)
    ) {
        return 0;
    }

    command_service_write_hex_line(context, "OLED_DIRTY_USB_MIN_X=", min_x);
    command_service_write_hex_line(context, "OLED_DIRTY_USB_MAX_X=", max_x);
    command_service_write_hex_line(context, "OLED_DIRTY_USB_PAYLOAD=", payload_bytes);

    return ssd1306_display_on();
}

static void console_oled_dirty(command_service_context_t *context)
{
    if (ssd1306_show_dirty_present_test(context) != 0)
    {
        console_write_line(context, "OLED_DIRTY_MASK_OK");
        console_write_line(context, "OLED_DIRTY_CLEAR_OK");
        console_write_line(context, "OLED_DIRTY_IDLE_OK");
        console_write_line(context, "OLED_DIRTY_REGION_OK");
        console_write_line(context, "OLED_DIRTY_TIME_OK");
        console_write_line(context, "OLED_DIRTY_USB_OK");
        console_write_line(context, "OLED_DIRTY_OK");
    }
    else
    {
        console_write_line(context, "OLED_DIRTY_ERR");
    }
}

static int boot_desktop_ui_runtime_ready(void)
{
    return
        (scheduler_is_active() != 0) &&
        (production_console_task_started != 0u) &&
        (production_heartbeat_task_started != 0u) &&
        (production_watchdog_active != 0u) &&
        (production_console_fault == 0u) &&
        (production_heartbeat_fault == 0u);
}

static void boot_desktop_ui_initialize(void)
{
    boot_desktop_ui_state = BOOT_DESKTOP_UI_SPLASH;
    boot_desktop_ui_splash_started_at = 0u;
    boot_desktop_ui_splash_visible = 0u;
    boot_desktop_ui_snapshot_valid = 0u;
    boot_desktop_ui_panel_initialized = 0u;
    boot_desktop_ui_layout_revision = oled_ui_layout_revision();
    system_service_state_reset();
    oled_status_bar_init(&boot_desktop_ui_status);
    boot_desktop_ui_initialized = 1u;
}

static void boot_desktop_ui_update_state(void)
{
    if (
        (boot_desktop_ui_initialized != 0u) &&
        (boot_desktop_ui_state == BOOT_DESKTOP_UI_SPLASH) &&
        (boot_desktop_ui_splash_visible != 0u) &&
        (boot_desktop_ui_runtime_ready() != 0) &&
        (kernel_time_elapsed(
            boot_desktop_ui_splash_started_at,
            BOOT_DESKTOP_UI_SPLASH_MIN_MS) != 0)
    ) {
        boot_desktop_ui_state = BOOT_DESKTOP_UI_HOME;
    }
}

static void system_service_state_refresh(void)
{
    system_service_state_update(
        kernel_time_now(),
        (uint8_t)(boot_desktop_ui_runtime_ready() != 0),
        (uint8_t)(usb_management_is_configured() != 0),
        0u);
}

static void boot_desktop_ui_snapshot_build(
    boot_desktop_ui_snapshot_t *snapshot)
{
    system_service_state_snapshot_t service_state;

    if (snapshot == (boot_desktop_ui_snapshot_t *)0)
    {
        return;
    }

    system_service_state_snapshot_get(&service_state);

    snapshot->state = boot_desktop_ui_state;
    snapshot->system_indicator =
        (service_state.system_healthy != 0u) ?
            OLED_STATUS_INDICATOR_FILLED :
            OLED_STATUS_INDICATOR_RING;
    snapshot->usb_indicator =
        (service_state.usb_configured != 0u) ?
            OLED_STATUS_INDICATOR_FILLED :
            OLED_STATUS_INDICATOR_RING;
    snapshot->network_indicator =
        (service_state.network_online != 0u) ?
            OLED_STATUS_INDICATOR_FILLED :
            OLED_STATUS_INDICATOR_RING;
    snapshot->total_minutes = service_state.displayed_minute;
}

static int boot_desktop_ui_snapshot_equal(
    const boot_desktop_ui_snapshot_t *left,
    const boot_desktop_ui_snapshot_t *right)
{
    if (
        (left == (const boot_desktop_ui_snapshot_t *)0) ||
        (right == (const boot_desktop_ui_snapshot_t *)0)
    ) {
        return 0;
    }

    return
        (left->state == right->state) &&
        (left->system_indicator == right->system_indicator) &&
        (left->usb_indicator == right->usb_indicator) &&
        (left->network_indicator == right->network_indicator) &&
        (left->total_minutes == right->total_minutes);
}

static void boot_desktop_ui_application_snapshot_build(
    application_service_snapshot_t *application_snapshot)
{
    system_service_state_snapshot_t service_state;

    if (application_snapshot == (application_service_snapshot_t *)0)
    {
        return;
    }

    system_service_state_snapshot_get(&service_state);
    application_snapshot->uptime_ms = service_state.uptime_ms;
    application_snapshot->displayed_minute = service_state.displayed_minute;
    application_snapshot->system_healthy = service_state.system_healthy;
    application_snapshot->usb_configured = service_state.usb_configured;
    application_snapshot->network_online = service_state.network_online;
    application_snapshot->reserved = 0u;
}

static int boot_desktop_ui_application_service(
    const boot_desktop_ui_snapshot_t *ui_snapshot)
{
    application_service_snapshot_t current;

    if (ui_snapshot == (const boot_desktop_ui_snapshot_t *)0)
    {
        return 0;
    }

    if (ui_snapshot->state != BOOT_DESKTOP_UI_HOME)
    {
        return 1;
    }

    boot_desktop_ui_application_snapshot_build(&current);

    return application_runtime_bridge_service(&current);
}

static int boot_desktop_ui_application_snapshot_current(
    application_service_snapshot_t *snapshot)
{
    if (
        (snapshot == (application_service_snapshot_t *)0) ||
        (boot_desktop_ui_state != BOOT_DESKTOP_UI_HOME) ||
        (application_runtime_bridge_is_initialized() == 0)
    ) {
        return 0;
    }

    system_service_state_refresh();
    boot_desktop_ui_application_snapshot_build(snapshot);
    return 1;
}

static int boot_desktop_ui_render(int force)
{
    const oled_ui_layout_t *layout;
    boot_desktop_ui_snapshot_t snapshot;
    uint32_t hours;
    uint32_t minutes;
    uint32_t display_enable_required = 0u;
    uint32_t full_compose = 0u;

    if (boot_desktop_ui_initialized == 0u)
    {
        boot_desktop_ui_initialize();
    }

    boot_desktop_ui_update_state();
    system_service_state_refresh();
    boot_desktop_ui_snapshot_build(&snapshot);

    if (boot_desktop_ui_application_service(&snapshot) == 0)
    {
        return 0;
    }

    if (
        (force == 0) &&
        (boot_desktop_ui_snapshot_valid != 0u) &&
        (application_runtime_bridge_view_dirty() == 0) &&
        (boot_desktop_ui_layout_revision == oled_ui_layout_revision()) &&
        (boot_desktop_ui_snapshot_equal(
            &snapshot,
            &boot_desktop_ui_last_snapshot) != 0)
    ) {
        return 1;
    }

    layout = oled_ui_layout_active();

    if (
        (layout == (const oled_ui_layout_t *)0) ||
        (oled_ui_layout_validate(layout) == 0)
    ) {
        return 0;
    }

    if (boot_desktop_ui_panel_initialized == 0u)
    {
        if (ssd1306_init() == 0)
        {
            return 0;
        }

        boot_desktop_ui_panel_initialized = 1u;
        display_enable_required = 1u;
        full_compose = 1u;
    }

    if (
        (force != 0) ||
        (boot_desktop_ui_snapshot_valid == 0u) ||
        (
            (boot_desktop_ui_snapshot_valid != 0u) &&
            (snapshot.state != boot_desktop_ui_last_snapshot.state)
        )
    ) {
        full_compose = 1u;
    }

    hours = snapshot.total_minutes / 60u;
    minutes = snapshot.total_minutes % 60u;

    oled_status_bar_set_indicators(
        &boot_desktop_ui_status,
        snapshot.system_indicator,
        snapshot.usb_indicator,
        snapshot.network_indicator);
    oled_status_bar_set_time(
        &boot_desktop_ui_status,
        hours,
        minutes);

    if (full_compose != 0u)
    {
        mono_fb_clear(&oled_surface);
        mono_fb_mark_all_dirty(&oled_surface);
        oled_status_bar_mark_all_dirty(&boot_desktop_ui_status);
    }

    oled_status_bar_render(
        &boot_desktop_ui_status,
        &oled_surface,
        layout->status_rect);

    if (
        (snapshot.state == BOOT_DESKTOP_UI_SPLASH) &&
        (full_compose != 0u)
    ) {
        oled_console_clear(&oled_console_state);
        oled_console_write_line(
            &oled_console_state,
            "DEUS OS");
        oled_console_write_line(
            &oled_console_state,
            "STARTING");
        oled_console_write(
            &oled_console_state,
            "PLEASE WAIT");

        oled_console_render(
            &oled_console_state,
            &oled_surface,
            layout->console_rect);

        if (oled_console_state.dirty_rows != 0u)
        {
            boot_desktop_ui_snapshot_valid = 0u;
            return 0;
        }
    }
    else if (
        (snapshot.state == BOOT_DESKTOP_UI_HOME) &&
        (
            (full_compose != 0u) ||
            (application_runtime_bridge_view_dirty() != 0)
        )
    ) {
        if (application_runtime_bridge_apply_view(
                &oled_console_state,
                full_compose) == 0)
        {
            boot_desktop_ui_snapshot_valid = 0u;
            return 0;
        }

        oled_console_render(
            &oled_console_state,
            &oled_surface,
            layout->console_rect);

        if (oled_console_state.dirty_rows != 0u)
        {
            boot_desktop_ui_snapshot_valid = 0u;
            return 0;
        }
    }

    if (ssd1306_present(&oled_surface) == 0)
    {
        boot_desktop_ui_panel_initialized = 0u;
        boot_desktop_ui_snapshot_valid = 0u;
        return 0;
    }

    if (mono_fb_dirty_pages(&oled_surface) != 0u)
    {
        boot_desktop_ui_snapshot_valid = 0u;
        return 0;
    }

    if (
        (display_enable_required != 0u) &&
        (ssd1306_display_on() == 0)
    ) {
        boot_desktop_ui_panel_initialized = 0u;
        boot_desktop_ui_snapshot_valid = 0u;
        return 0;
    }

    if (snapshot.state == BOOT_DESKTOP_UI_HOME)
    {
        application_runtime_bridge_view_consumed();
    }

    if (
        (snapshot.state == BOOT_DESKTOP_UI_SPLASH) &&
        (boot_desktop_ui_splash_visible == 0u)
    ) {
        boot_desktop_ui_splash_started_at = kernel_time_now();
        boot_desktop_ui_splash_visible = 1u;
    }

    boot_desktop_ui_last_snapshot = snapshot;
    boot_desktop_ui_layout_revision = oled_ui_layout_revision();
    boot_desktop_ui_snapshot_valid = 1u;

    return 1;
}

static int oled_runtime_ui_show(void)
{
    return boot_desktop_ui_render(1);
}

static void boot_desktop_ui_service(void)
{
    (void)boot_desktop_ui_render(0);
}


static void console_oled_runtime(command_service_context_t *context)
{
    if (oled_runtime_ui_show() != 0)
    {
        console_write_line(context, "OLED_RUNTIME_UI_OK");
    }
    else
    {
        console_write_line(context, "OLED_RUNTIME_UI_ERR");
    }
}
static void console_oled_ui_update(command_service_context_t *context)
{
    const oled_ui_layout_t *layout;
    oled_status_bar_t status;
    uint8_t row_mask;
    int proof_ok = 0;

    layout = oled_ui_layout_default();

    if (
        (layout == (const oled_ui_layout_t *)0) ||
        (oled_ui_layout_validate(layout) == 0)
    ) {
        console_write_line(context, "OLED_UI_LAYOUT_PATH_ERR");
        return;
    }

    if (ssd1306_init() == 0)
    {
        console_write_line(context, "OLED_UI_INIT_ERR");
        return;
    }

    mono_fb_clear(&oled_surface);
    mono_fb_mark_all_dirty(&oled_surface);

    oled_status_bar_init(&status);
    oled_status_bar_set_time(
        &status,
        0u,
        0u);

    oled_status_bar_render(
        &status,
        &oled_surface,
        layout->status_rect);

    oled_console_clear(&oled_console_state);

    oled_console_write_line(
        &oled_console_state,
        "UI PATH ONE");

    oled_console_write_line(
        &oled_console_state,
        "UI PATH TWO");

    oled_console_write(
        &oled_console_state,
        "UI PATH THREE");

    oled_console_render(
        &oled_console_state,
        &oled_surface,
        layout->console_rect);

    if (oled_console_state.dirty_rows != 0u)
    {
        console_write_line(context, "OLED_UI_BASE_CONSOLE_DIRTY_ERR");
        goto display_on;
    }

    if (mono_fb_dirty_pages(&oled_surface) != 0x0Fu)
    {
        console_write(context, "OLED_UI_BASE_MASK=");
        console_write_hex32(context,
            (uint32_t)mono_fb_dirty_pages(&oled_surface));
        console_write_line(context, "");
        console_write_line(context, "OLED_UI_BASE_MASK_ERR");
        goto display_on;
    }

    if (ssd1306_present(&oled_surface) == 0)
    {
        console_write_line(context, "OLED_UI_BASE_PRESENT_ERR");
        goto display_on;
    }

    if (mono_fb_dirty_pages(&oled_surface) != 0u)
    {
        console_write_line(context, "OLED_UI_BASE_CLEAR_ERR");
        goto display_on;
    }

    oled_console_state.cursor_x = 0u;
    oled_console_state.cursor_y = 1u;

    oled_console_write(
        &oled_console_state,
        "DIRTY PAGE2 UPDATE   ");

    if (oled_console_state.dirty_rows != 0x02u)
    {
        console_write(context, "OLED_UI_CONSOLE_MASK=");
        console_write_hex32(context,
            (uint32_t)oled_console_state.dirty_rows);
        console_write_line(context, "");
        console_write_line(context, "OLED_UI_CONSOLE_MASK_ERR");
        goto display_on;
    }

    oled_console_render(
        &oled_console_state,
        &oled_surface,
        layout->console_rect);

    if (oled_console_state.dirty_rows != 0u)
    {
        console_write_line(context, "OLED_UI_CONSOLE_CONSUME_ERR");
        goto display_on;
    }

    console_write_line(context, "OLED_UI_CONSOLE_DIRTY_OK");

    row_mask = mono_fb_dirty_pages(&oled_surface);

    console_write(context, "OLED_UI_ROW_MASK=");
    console_write_hex32(context, (uint32_t)row_mask);
    console_write_line(context, "");

    /*
     * Present the actual dirty set before validating it. Even if a future
     * regression widens the mask, the panel is still restored and left on.
     */
    if (ssd1306_present(&oled_surface) == 0)
    {
        console_write_line(context, "OLED_UI_ROW_PRESENT_ERR");
        goto display_on;
    }

    if (mono_fb_dirty_pages(&oled_surface) != 0u)
    {
        console_write_line(context, "OLED_UI_ROW_CLEAR_ERR");
        goto display_on;
    }

    console_write_line(context, "OLED_UI_DIRTY_PRESENT_OK");

    if (row_mask != 0x04u)
    {
        console_write_line(context, "OLED_UI_DIRTY_RENDER_ERR");
        goto display_on;
    }

    console_write_line(context, "OLED_UI_DIRTY_RENDER_OK");
    proof_ok = 1;

display_on:
    if (ssd1306_display_on() == 0)
    {
        console_write_line(context, "OLED_UI_DISPLAY_ON_ERR");
        return;
    }

    console_write_line(context, "OLED_UI_DISPLAY_ON_OK");

    if (proof_ok != 0)
    {
        console_write_line(context, "OLED_UI_UPDATE_OK");
    }
    else
    {
        console_write_line(context, "OLED_UI_UPDATE_ERR");
    }
}

static void console_oled_console(command_service_context_t *context)
{
    if (ssd1306_show_console_test() != 0)
    {
        console_write_line(context, "OLED_CONSOLE_OK");
    }
    else
    {
        console_write_line(context, "OLED_CONSOLE_ERR");
    }
}

static int ssd1306_show_status_test(void)
{
    return ssd1306_show_ui_layout(
        oled_ui_layout_default());
}

static void console_oled_status(command_service_context_t *context)
{
    if (oled_ui_layout_self_test() == 0)
    {
        console_write_line(context, "OLED_UI_LAYOUT_ERR");
        console_write_line(context, "OLED_STATUS_ERR");
        return;
    }

    console_write_line(context, "OLED_UI_LAYOUT_OK");

    if (oled_status_bar_self_test() == 0)
    {
        console_write_line(context, "OLED_STATUS_REFERENCE_ERR");
        console_write_line(context, "OLED_STATUS_ERR");
        return;
    }

    console_write_line(context, "OLED_STATUS_REFERENCE_OK");

    if (ssd1306_show_status_test() != 0)
    {
        console_write_line(context, "OLED_STATUS_OK");
    }
    else
    {
        console_write_line(context, "OLED_STATUS_ERR");
    }
}







static void console_oled_test(command_service_context_t *context)
{
    if (ssd1306_show_checkerboard() != 0)
    {
        console_write_line(context, "OLED_TEST_OK");
    }
    else
    {
        console_write_line(context, "OLED_TEST_ERR");
    }
}

static void console_oled_ping(command_service_context_t *context)
{
    if (ssd1306_ping() != 0)
    {
        console_write_line(context, "OLED_CMD_OK");
    }
    else
    {
        console_write_line(context, "OLED_CMD_ERR");
    }
}

static void console_i2c_scan(command_service_context_t *context)
{
    uint32_t address;
    uint32_t count = 0u;

    console_write_line(context, "I2C_SCAN");

    for (address = 0x08u; address <= 0x77u; ++address)
    {
        int result = i2c1_probe((uint8_t)address);

        if (result < 0)
        {
            console_write_line(context, "I2C_BUS_ERR");
            return;
        }

        if (result != 0)
        {
            command_service_write_hex_line(context, "ADDR=", address);
            ++count;
        }
    }

    command_service_write_hex_line(context, "COUNT=", count);
}

static void console_write_fault(command_service_context_t *context)
{
    command_service_write_hex_line(context, "FAULTREC=", (uint32_t)&fault_record);

    console_write(context, "MAGIC=");
    console_write_hex32(context, fault_record.magic);
    command_service_write_hex_line(context, " EXC=", fault_record.exception_number);

    console_write(context, "SP=");
    console_write_hex32(context, fault_record.stacked_sp);
    command_service_write_hex_line(context, " VALID=", fault_record.stack_valid);

    console_write(context, "PC=");
    console_write_hex32(context, fault_record.pc);
    command_service_write_hex_line(context, " LR=", fault_record.lr);

    console_write(context, "CFSR=");
    console_write_hex32(context, SCB_CFSR);
    console_write(context, " HFSR=");
    console_write_hex32(context, SCB_HFSR);
    command_service_write_hex_line(context, " SHCSR=", SCB_SHCSR);
}

static void console_uart_rx_stats(command_service_context_t *context)
{
    usart1_diagnostics_t diagnostics;

    usart1_diagnostics_get(&diagnostics);

    command_service_write_prefixed_hex_line(context, "RX_", "CAPACITY=", diagnostics.capacity);

    command_service_write_prefixed_hex_line(context, "RX_", "IRQ_COUNT=", diagnostics.irq_count);

    command_service_write_prefixed_hex_line(context, "RX_", "BYTE_COUNT=", diagnostics.byte_count);

    command_service_write_prefixed_hex_line(context, "RX_", "DROP_COUNT=", diagnostics.drop_count);

    command_service_write_prefixed_hex_line(context, "RX_", "ERROR_COUNT=", diagnostics.error_count);

    command_service_write_prefixed_hex_line(context, "RX_", "HIGH_WATER=", diagnostics.high_water);

    command_service_write_prefixed_hex_line(context, "RX_", "DEPTH=", diagnostics.depth);

    if (
        (diagnostics.irq_count != 0u) &&
        (diagnostics.byte_count != 0u) &&
        (diagnostics.drop_count == 0u) &&
        (diagnostics.error_count == 0u) &&
        (diagnostics.high_water != 0u) &&
        (diagnostics.high_water <= diagnostics.capacity) &&
        (diagnostics.depth <= diagnostics.capacity))
    {
        console_write_line(context, "RX_IRQ_RING_OK");
    }
    else
    {
        console_write_line(context, "RX_IRQ_RING_ERR");
    }
}

static uint32_t msp_stack_reserved_bytes(void)
{
    return (uint32_t)(
        (uintptr_t)&_estack -
        (uintptr_t)&_smsp_stack);
}

static uint32_t msp_stack_capacity_bytes(void)
{
    return (uint32_t)(
        (uintptr_t)&_estack -
        (uintptr_t)&_emsp_guard);
}

static int msp_stack_canary_intact(void)
{
    volatile const uint32_t *word =
        (volatile const uint32_t *)&_smsp_stack;
    volatile const uint32_t *end =
        (volatile const uint32_t *)&_emsp_guard;

    while (word < end)
    {
        if (*word != MSP_STACK_GUARD_PATTERN)
        {
            return 0;
        }

        ++word;
    }

    return 1;
}

static uint32_t msp_stack_high_water_bytes(void)
{
    volatile const uint32_t *word =
        (volatile const uint32_t *)&_emsp_guard;
    volatile const uint32_t *top =
        (volatile const uint32_t *)&_estack;

    while ((word < top) && (*word == MSP_STACK_FILL_PATTERN))
    {
        ++word;
    }

    return (uint32_t)(
        (uintptr_t)&_estack -
        (uintptr_t)word);
}

static uint32_t msp_stack_current_used_bytes(void)
{
    uint32_t current_msp;

    __asm volatile ("mrs %0, msp" : "=r" (current_msp));

    if (current_msp >= (uint32_t)(uintptr_t)&_estack)
    {
        return 0u;
    }

    if (current_msp <= (uint32_t)(uintptr_t)&_smsp_stack)
    {
        return MSP_STACK_RESERVED_BYTES;
    }

    return (uint32_t)(
        (uintptr_t)&_estack -
        (uintptr_t)current_msp);
}

static void console_msp_stack_stats(command_service_context_t *context)
{
    const uint32_t reserved = msp_stack_reserved_bytes();
    const uint32_t capacity = msp_stack_capacity_bytes();
    const uint32_t used = msp_stack_high_water_bytes();
    const uint32_t current = msp_stack_current_used_bytes();
    const uint32_t margin = (used < capacity) ? (capacity - used) : 0u;
    const uint32_t canary = (msp_stack_canary_intact() != 0) ? 1u : 0u;

    command_service_write_prefixed_hex_line(context, "MSP_", "RESERVED=", reserved);

    command_service_write_prefixed_hex_line(context, "MSP_", "GUARD=", MSP_STACK_GUARD_BYTES);

    command_service_write_prefixed_hex_line(context, "MSP_", "CAPACITY=", capacity);

    command_service_write_prefixed_hex_line(context, "MSP_", "USED=", used);

    command_service_write_prefixed_hex_line(context, "MSP_", "MARGIN=", margin);

    command_service_write_prefixed_hex_line(context, "MSP_", "CURRENT=", current);

    command_service_write_prefixed_hex_line(context, "MSP_", "CANARY=", canary);

    if (
        (reserved == MSP_STACK_RESERVED_BYTES) &&
        (capacity == MSP_STACK_CAPACITY_BYTES) &&
        (used > 0u) &&
        (used < capacity) &&
        (current > 0u) &&
        (current < capacity) &&
        (canary != 0u))
    {
        console_write_line(context, "MSP_STACK_OK");
    }
    else
    {
        console_write_line(context, "MSP_STACK_ERR");
    }
}

static void console_usb_cdc_stats(command_service_context_t *context)
{
    /* Legacy RPC 0x0005: CDC is absent; preserve the historical fields. */
    console_write(context, "USB_CDC_CONFIGURED=00000000 CONFIGURATION=");
    console_write_hex32(context, usb_device_diagnostics.configuration);
    console_write(context,
        " RX_PACKETS=00000000 RX_BYTES=00000000"
        " RX_DROPS=00000000 RX_HIGH_WATER=00000000"
        " TX_PACKETS=00000000 TX_BYTES=00000000"
        " TX_DROPS=00000000 TX_HIGH_WATER=00000000"
        " CONTROL=00000000 BAUD=00000000"
        " STOP=00000000 PARITY=00000000 DATA_BITS=00000000\r\n");
}

static command_service_status_t console_execute_application_method(
    const command_service_request_t *request,
    command_service_context_t *context)
{
    application_service_snapshot_t services;
    const application_service_snapshot_t *services_ptr =
        (const application_service_snapshot_t *)0;

    if (
        (request->descriptor->method_id == COMMAND_SERVICE_METHOD_APPSTART) ||
        (request->descriptor->method_id == COMMAND_SERVICE_METHOD_APPSTOP)
    ) {
        if (boot_desktop_ui_application_snapshot_current(&services) != 0)
        {
            services_ptr = &services;
        }
    }

    return application_commands_execute(
        request,
        context,
        services_ptr);
}

static uint32_t cpu_control_get(void)
{
    uint32_t value;

    __asm volatile (
        "mrs %0, control"
        : "=r" (value));

    return value;
}

static uint32_t cpu_psp_get(void)
{
    uint32_t value;

    __asm volatile (
        "mrs %0, psp"
        : "=r" (value));

    return value;
}

/* Shared serial writer for production scheduler diagnostics.
 * Semantics of command_service_write_hex_line must remain exact:
 * abort label on first failed byte, but still attempt hex and CRLF.
 * The prefix and suffix form ONE logical label, not two independent
 * writes for failure recovery purposes. */
static void console_schedprod_hex_line(
    command_service_context_t *context,
    const char *suffix,
    uint32_t value)
{
    if (command_service_write(context, "SCHED_PROD_") ==
        COMMAND_SERVICE_STATUS_OK)
    {
        (void)command_service_write(context, suffix);
    }
    (void)command_service_write_hex32(context, value);
    (void)command_service_write(context, "\r\n");
}

static void console_production_scheduler_stats(command_service_context_t *context)
{
    const scheduler_task_t *task0 = scheduler_task_get(0u);
    const scheduler_task_t *task1 = scheduler_task_get(1u);
    const uint32_t active =
        (scheduler_is_active() != 0) ? 1u : 0u;
    const uint32_t control = cpu_control_get();
    const uint32_t psp = cpu_psp_get();
    const uint32_t thread_psp =
        ((control & 0x2u) != 0u) ? 1u : 0u;
    const uint32_t console_capacity =
        scheduler_stack_capacity_bytes(0u);
    const uint32_t console_used =
        scheduler_stack_high_water_bytes(0u);
    const uint32_t console_margin =
        (console_used < console_capacity) ?
            (console_capacity - console_used) :
            0u;
    const uint32_t console_canary =
        (scheduler_stack_canary_intact(0u) != 0) ?
            1u :
            0u;
    const uint32_t heartbeat_capacity =
        scheduler_stack_capacity_bytes(1u);
    const uint32_t heartbeat_used =
        scheduler_stack_high_water_bytes(1u);
    const uint32_t heartbeat_margin =
        (heartbeat_used < heartbeat_capacity) ?
            (heartbeat_capacity - heartbeat_used) :
            0u;
    const uint32_t heartbeat_canary =
        (scheduler_stack_canary_intact(1u) != 0) ?
            1u :
            0u;
    const uint32_t idle_waits =
        scheduler_idle_wait_count_get();
    const uint32_t preempt_switches =
        scheduler_preempt_switch_count_get();
    uint32_t psp_in_range = 0u;
    uint32_t task0_state = 0xFFFFFFFFu;
    uint32_t task0_priority = 0xFFFFFFFFu;
    uint32_t task0_wait_events = 0u;
    uint32_t task0_wake_events = 0u;
    uint32_t task1_state = 0xFFFFFFFFu;
    uint32_t task1_priority = 0xFFFFFFFFu;
    int passed;

    if (task0 != (const scheduler_task_t *)0)
    {
        const uint32_t low =
            (uint32_t)(uintptr_t)task0->stack_low;
        const uint32_t high =
            (uint32_t)(uintptr_t)task0->stack_high;

        task0_state = (uint32_t)task0->state;
        task0_priority = task0->priority;
        task0_wait_events = task0->wait_events;
        task0_wake_events = task0->wake_events;

        if ((psp >= low) && (psp <= high))
        {
            psp_in_range = 1u;
        }
    }

    if (task1 != (const scheduler_task_t *)0)
    {
        task1_state = (uint32_t)task1->state;
        task1_priority = task1->priority;
    }

    console_schedprod_hex_line(context, "ACTIVE=", active);

    console_write_line(context, "SCHED_PROD_MODE=COOPERATIVE");

    console_schedprod_hex_line(context, "THREAD_PSP=", thread_psp);

    console_schedprod_hex_line(context, "CONTROL=", control);

    console_schedprod_hex_line(context, "PSP=", psp);

    console_schedprod_hex_line(context, "PSP_IN_RANGE=", psp_in_range);

    console_schedprod_hex_line(context, "TASK0_STATE=", task0_state);

    console_schedprod_hex_line(context, "TASK0_PRIORITY=", task0_priority);

    console_schedprod_hex_line(context, "TASK0_WAIT_EVENTS=", task0_wait_events);

    console_schedprod_hex_line(context, "TASK0_WAKE_EVENTS=", task0_wake_events);

    console_schedprod_hex_line(context, "TASK1_STATE=", task1_state);

    console_schedprod_hex_line(context, "TASK1_PRIORITY=", task1_priority);

    console_schedprod_hex_line(context, "CONSOLE_CAPACITY=", console_capacity);

    console_schedprod_hex_line(context, "CONSOLE_USED=", console_used);

    console_schedprod_hex_line(context, "CONSOLE_MARGIN=", console_margin);

    console_schedprod_hex_line(context, "CONSOLE_CANARY=", console_canary);

    console_schedprod_hex_line(context, "HEARTBEAT_STARTED=", production_heartbeat_task_started);

    console_schedprod_hex_line(context, "HEARTBEAT_COUNT=", production_heartbeat_count);

    console_schedprod_hex_line(context, "HEARTBEAT_LED_ON=", production_heartbeat_led_on);

    console_schedprod_hex_line(context, "HEARTBEAT_FAULT=", production_heartbeat_fault);

    console_schedprod_hex_line(context, "HEARTBEAT_CAPACITY=", heartbeat_capacity);

    console_schedprod_hex_line(context, "HEARTBEAT_USED=", heartbeat_used);

    console_schedprod_hex_line(context, "HEARTBEAT_MARGIN=", heartbeat_margin);

    console_schedprod_hex_line(context, "HEARTBEAT_CANARY=", heartbeat_canary);

    console_schedprod_hex_line(context, "IDLE_WAITS=", idle_waits);

    console_schedprod_hex_line(context, "WAIT_COUNT=", production_console_wait_count);

    console_schedprod_hex_line(context, "WAKE_COUNT=", production_console_wake_count);

    console_schedprod_hex_line(context, "WAKE_EVENTS=", production_console_wake_events);

    console_schedprod_hex_line(context, "COMMAND_COUNT=", production_console_command_count);

    console_schedprod_hex_line(context, "DIAG_BUSY_COUNT=", scheduler_diagnostics_busy_count());

    console_schedprod_hex_line(context, "PREEMPT_SWITCHES=", preempt_switches);

    console_schedprod_hex_line(context, "FAULT=", production_console_fault);

    passed =
        (active != 0u) &&
        (production_console_task_started != 0u) &&
        (production_heartbeat_task_started != 0u) &&
        (thread_psp != 0u) &&
        (psp_in_range != 0u) &&
        (task0 != (const scheduler_task_t *)0) &&
        (task1 != (const scheduler_task_t *)0) &&
        (task0->state == SCHEDULER_TASK_READY) &&
        (task0->priority == SCHEDULER_PRIORITY_DEFAULT) &&
        (
            (task1->state == SCHEDULER_TASK_READY) ||
            (task1->state == SCHEDULER_TASK_BLOCKED)
        ) &&
        (task1->priority == SCHEDULER_PRIORITY_LOWEST) &&
        (console_capacity == PRODUCTION_CONSOLE_STACK_BYTES) &&
        (console_margin >= PRODUCTION_CONSOLE_MIN_MARGIN_BYTES) &&
        (console_canary != 0u) &&
        (heartbeat_capacity == PRODUCTION_HEARTBEAT_STACK_BYTES) &&
        (heartbeat_margin >= PRODUCTION_HEARTBEAT_MIN_MARGIN_BYTES) &&
        (heartbeat_canary != 0u) &&
        (preempt_switches == 0u) &&
        (production_console_fault == 0u) &&
        (production_heartbeat_fault == 0u);

    if (passed != 0)
    {
        console_write_line(context, "SCHED_PROD_OK");
    }
    else
    {
        console_write_line(context, "SCHED_PROD_ERR");
    }
}

/* Controlled Node Link V0 commands, task0 only. The HELLO challenge must be
 * provided by a caller that guarantees non-reuse across STM32 reboots.
 * An 8-digit hex string is not authentication, nor a hardware RNG.
 */
static int node_nonce_arg_parse(const char *text, uint32_t *value)
{
    uint32_t parsed = 0u;
    uint32_t i;
    if (text == (const char *)0 || value == (uint32_t *)0) return 0;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        text += 2;
    for (i = 0u; i < 8u; ++i) {
        uint32_t digit;
        char ch = text[i];
        if (ch >= '0' && ch <= '9') digit = (uint32_t)(ch - '0');
        else if (ch >= 'a' && ch <= 'f')
            digit = (uint32_t)(ch - 'a') + 10u;
        else if (ch >= 'A' && ch <= 'F')
            digit = (uint32_t)(ch - 'A') + 10u;
        else return 0;
        parsed = (parsed << 4) | digit;
    }
    if (text[8] != '\0' || parsed == 0u) return 0;
    *value = parsed;
    return 1;
}

static command_service_status_t node_command_crc(
    const command_service_request_t *request,
    command_service_context_t *context)
{
    const char *text = request->argv[0];
    uint8_t length = 0u;
    if (text == (const char *)0) return COMMAND_SERVICE_STATUS_BAD_ARGS;
    while (text[length] != '\0') {
        /* Text-only V0 command. Full 0..16 binary job support stays in
         * node_transport_submit_crc32; the CLI allows visible 1..16 ASCII. */
        if (length >= DNL_MAX_JOB_BYTES ||
            (uint8_t)text[length] < 0x21u ||
            (uint8_t)text[length] > 0x7eu)
            return COMMAND_SERVICE_STATUS_BAD_ARGS;
        ++length;
    }
    if (length == 0u) return COMMAND_SERVICE_STATUS_BAD_ARGS;
    if (node_transport_submit_crc32(
            (const uint8_t *)text, length, kernel_ticks) == 0)
        return COMMAND_SERVICE_STATUS_BUSY;
    console_write_line(context, "NODE_CRC_QUEUED");
    return COMMAND_SERVICE_STATUS_OK;
}

/* Compact diagnostics: packed label strings + local snapshot offsets.
 * Bit0 selects a 32-bit scalar; bit1 terminates the existing output line. */
#define SNAP_FIELD(t,f,b) ((uint16_t)(4u*offsetof(t,f)+(b)))
static __attribute__((noinline,noclone)) void node_write_snapshot_fields(
    command_service_context_t *ctx,const void *snapshot,const char *prefix,
    const char *labels,const uint16_t *offsets,uint8_t count)
{
    const uint8_t *base=(const uint8_t *)snapshot;
    while(count--){
        uint16_t spec=*offsets++;
        const uint8_t *p=base+(spec>>2);
        uint32_t value=*p;
        if(spec&1u)__builtin_memcpy(&value,p,4u);
        if(prefix)command_service_write_prefixed_hex_field(ctx,prefix,labels,value);
        else command_service_write_hex_field(ctx,labels,value);
        if(spec&2u)(void)command_service_write(ctx,"\r\n");
        while(*labels++){}
    }
}
typedef struct {
    node_transport_diagnostics_t s;
    usb_management_esp_bridge_diagnostics_t e;
    usart2_node_diagnostics_t u;
    uint32_t boot[3];
} node_status_snapshot_t;
static void node_command_status(command_service_context_t *context)
{
    node_status_snapshot_t snap;
    static const uint16_t offsets[]={
        SNAP_FIELD(node_status_snapshot_t,s.ready,0u),
        SNAP_FIELD(node_status_snapshot_t,s.pending,0u),
        SNAP_FIELD(node_status_snapshot_t,s.jobs_verified,1u),
        SNAP_FIELD(node_status_snapshot_t,s.jobs_bad_crc,1u),
        SNAP_FIELD(node_status_snapshot_t,s.last_job_crc32,1u),
        SNAP_FIELD(node_status_snapshot_t,s.last_job_valid,2u),
        SNAP_FIELD(node_status_snapshot_t,e.active,0u),
        SNAP_FIELD(node_status_snapshot_t,e.faulted,0u),
        SNAP_FIELD(node_status_snapshot_t,e.uart_attempted,0u),
        SNAP_FIELD(node_status_snapshot_t,e.last_open_reason,0u),
        SNAP_FIELD(node_status_snapshot_t,e.node_maintenance_owned,0u),
        SNAP_FIELD(node_status_snapshot_t,e.firmware_update_reset_pending,0u),
        SNAP_FIELD(node_status_snapshot_t,e.split_adapter_profile,2u),
        SNAP_FIELD(node_status_snapshot_t,u.tx_bytes,1u),
        SNAP_FIELD(node_status_snapshot_t,u.tx_frames,1u),
        SNAP_FIELD(node_status_snapshot_t,u.rx_bytes,1u),
        SNAP_FIELD(node_status_snapshot_t,u.errors,1u),
        SNAP_FIELD(node_status_snapshot_t,u.dropped,3u),
        SNAP_FIELD(node_status_snapshot_t,s.frames,1u),
        SNAP_FIELD(node_status_snapshot_t,s.dropped,1u),
        SNAP_FIELD(node_status_snapshot_t,s.hello_acks,1u),
        SNAP_FIELD(node_status_snapshot_t,s.hello_timeouts,3u),
        SNAP_FIELD(node_status_snapshot_t,boot[0],1u),
        SNAP_FIELD(node_status_snapshot_t,boot[1],1u),
        SNAP_FIELD(node_status_snapshot_t,boot[2],3u),
        SNAP_FIELD(node_status_snapshot_t,u.rom_sync_tx,1u),
        SNAP_FIELD(node_status_snapshot_t,u.rom_sync_rx,3u)
    };
    usart2_node_diagnostics_get(&snap.u);
    node_transport_diagnostics_get(&snap.s);
    usb_management_esp_bridge_diagnostics_get(&snap.e);
    snap.boot[0]=esp_stm32_owner_v1_boot_state();
    snap.boot[1]=esp_stm32_owner_v1_app_reset_count();
    snap.boot[2]=esp_stm32_owner_v1_rom_pin_trace();
    node_write_snapshot_fields(context,&snap,0,
        "NODE_READY=\0 NODE_PENDING=\0 JOBS_VERIFIED=\0 JOBS_BAD_CRC=\0 LAST_CRC32=\0 VALID=\0ESP_BRIDGE_ACTIVE=\0 FAULTED=\0 UART_ATTEMPTED=\0 LAST_OPEN_REASON=\0 MAINTENANCE_OWNED=\0 FW_RESET_PENDING=\0 SPLIT_PROFILE=\0UART2_TX_BYTES=\0 TX_FRAMES=\0 RX_BYTES=\0 RX_ERRORS=\0 RX_DROPPED=\0NODE_FRAMES=\0 NODE_DROPPED=\0 HELLO_ACKS=\0 HELLO_TIMEOUTS=\0ESP_BOOT_STATE=\0 APP_RESETS=\0 ROM_PIN_TRACE=\0ROM_SYNC_TX=\0 ROM_SYNC_RX=",
        offsets,sizeof(offsets)/sizeof(offsets[0]));
}

/* Candidate normal10: explicit optional Wi-Fi commands over already-open
 * NodeLink session. No boot-time scan or HELLO. `nodewifi result` only
 * copies task0 state; it NEVER touches ESP radio or USART2.
 */
static int node_wifi_text_eq(const char *a,const char *b)
{
    if(!a || !b)return 0;
    while(*a && *b) {
        if(*a!=*b)return 0;
        ++a;++b;
    }
    return *a=='\0' && *b=='\0';
}
static int node_wifi_decimal(const char *text,uint8_t max,uint8_t *out)
{
    uint32_t v=0u,n=0u;
    if(!text || !out)return 0;
    for(;*text;++text) {
        if(*text<'0' || *text>'9' || ++n>2u)return 0;
        v=v*10u+(uint32_t)(*text-'0');
        if(v>max)return 0;
    }
    if(n==0u)return 0;
    *out=(uint8_t)v;
    return 1;
}
/* A single logical text write: abort suffix on prefix failure.
 * Every attempted UART byte and failed-sink behavior matches the
 * original console_write(ctx, " WIFI_...") calls. */
static void node_wifi_write_prefixed_label(
    command_service_context_t *ctx,
    const char *suffix)
{
    if (command_service_write(ctx, " WIFI_") ==
        COMMAND_SERVICE_STATUS_OK)
    {
        (void)command_service_write(ctx, suffix);
    }
}

/* Pack field labels and byte offsets rather than generating repeated
 * call sequences. Exact scan result ABI stays unchanged. Only scalar
 * members of this local snapshot are addressed; no remote pointers. */
#define WIFI_U8(f) SNAP_FIELD(node_transport_wifi_snapshot_t,f,0u)
#define WIFI_U32(f) SNAP_FIELD(node_transport_wifi_snapshot_t,f,1u)
static void node_wifi_write_result(command_service_context_t *ctx)
{
    node_transport_wifi_snapshot_t r;
    const deus_wifi_ext_result_v0_t *w;
    uint32_t i;
    static const char alphabet[]="0123456789ABCDEF";
    static const uint16_t common_offsets[]={
        WIFI_U8(result.type),WIFI_U8(remote_error),WIFI_U32(result.generation),
        WIFI_U8(result.state),WIFI_U8(result.count),WIFI_U8(result.truncated),
        WIFI_U32(result.last_error)};
    static const uint16_t scan_offsets[]={
        WIFI_U8(result.max_aps),WIFI_U8(result.max_ssid),WIFI_U8(result.max_page),
        WIFI_U8(result.ap_index),WIFI_U8(result.ssid_offset),WIFI_U8(result.ssid_length),
        WIFI_U8(result.page_length),WIFI_U8(result.channel),WIFI_U8(result.rssi_dbm),
        WIFI_U8(result.authmode)};
    node_transport_wifi_snapshot_get(&r);
    command_service_write_prefixed_hex_field(ctx,"WIFI_","READY=",r.ready);
    command_service_write_prefixed_hex_field(ctx," WIFI_","PENDING=",r.pending);
    command_service_write_prefixed_hex_field(ctx," WIFI_","VALID=",r.valid);
    if(r.valid==0u){console_write_line(ctx,"");return;}
    w=&r.result;
    node_write_snapshot_fields(ctx,&r," WIFI_","REPLY_TYPE=\0ERROR=\0GENERATION=\0STATE=\0COUNT=\0TRUNCATED=\0LAST_ERROR=",
        common_offsets,sizeof(common_offsets)/sizeof(common_offsets[0]));
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    if(w->type==DEUS_WIFI_REPLY_CAPS)
        command_service_write_prefixed_hex_field(ctx," WIFI_","FLAGS=",w->flags);
    if(w->type==DEUS_WIFI_REPLY_STA_STATUS){
        static const uint16_t sta_offsets[]={WIFI_U32(result.sta_ipv4),
            WIFI_U32(result.sta_netmask),WIFI_U32(result.sta_gateway)};
        node_write_snapshot_fields(ctx,&r," WIFI_","IPV4=\0NETMASK=\0GATEWAY=",sta_offsets,sizeof(sta_offsets)/sizeof(sta_offsets[0]));
        console_write_line(ctx,"");return;
    }
#endif
    node_write_snapshot_fields(ctx,&r," WIFI_","MAX_APS=\0MAX_SSID=\0PAGE_MAX=\0AP_INDEX=\0SSID_OFFSET=\0SSID_LENGTH=\0PAGE_LENGTH=\0CHANNEL=\0RSSI_U8=\0AUTHMODE=",
        scan_offsets,sizeof(scan_offsets)/sizeof(scan_offsets[0]));
    node_wifi_write_prefixed_label(ctx,"SSID_HEX=");
    for(i=0u;i<(uint32_t)w->page_length &&
              i<DEUS_WIFI_EXT_PAGE_MAX;++i) {
        const uint8_t v=w->page[i];
        (void)command_service_write_byte(ctx,(uint8_t)alphabet[(v>>4)&15u]);
        (void)command_service_write_byte(ctx,(uint8_t)alphabet[v&15u]);
    }
    console_write_line(ctx,"");
}
#undef WIFI_U8
#undef WIFI_U32
#undef SNAP_FIELD
static command_service_status_t node_command_wifi(
    const command_service_request_t *request,
    command_service_context_t *context)
{
    uint8_t opcode=0u,index=0u,offset=0u;
    uint32_t generation=0u;
    if(request->argc==1u &&
       node_wifi_text_eq(request->argv[0],"result")) {
        node_wifi_write_result(context);
        return COMMAND_SERVICE_STATUS_OK;
    }
    if(request->argc==1u &&
       node_wifi_text_eq(request->argv[0],"caps"))
        opcode=DEUS_WIFI_CMD_CAPS;
    else if(request->argc==1u &&
       node_wifi_text_eq(request->argv[0],"scan"))
        opcode=DEUS_WIFI_CMD_SCAN_START;
    else if(request->argc==1u &&
       node_wifi_text_eq(request->argv[0],"status"))
        opcode=DEUS_WIFI_CMD_SCAN_STATUS;
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    else if(request->argc==1u &&
        node_wifi_text_eq(request->argv[0],"ip"))
        opcode=DEUS_WIFI_CMD_STA_STATUS;
    else if(request->argc==1u &&
        node_wifi_text_eq(request->argv[0],"leave"))
        opcode=DEUS_WIFI_CMD_STA_DISCONNECT;
    else if(request->argc==3u &&
        node_wifi_text_eq(request->argv[0],"join")) {
        if(!node_nonce_arg_parse(request->argv[1],&generation) ||
           !node_wifi_decimal(request->argv[2],3u,&index))
            return COMMAND_SERVICE_STATUS_BAD_ARGS;
        opcode=DEUS_WIFI_CMD_STA_OPEN_JOIN;
    }
#endif
    else if(request->argc==4u &&
        node_wifi_text_eq(request->argv[0],"page")) {
        if(!node_nonce_arg_parse(request->argv[1],&generation) ||
           !node_wifi_decimal(request->argv[2],3u,&index) ||
           !node_wifi_decimal(request->argv[3],32u,&offset))
            return COMMAND_SERVICE_STATUS_BAD_ARGS;
        opcode=DEUS_WIFI_CMD_SCAN_AP_PAGE;
    } else return COMMAND_SERVICE_STATUS_BAD_ARGS;
    if(node_transport_wifi_request(opcode,generation,index,
                                   offset,kernel_ticks)==0)
        return COMMAND_SERVICE_STATUS_BUSY;
    console_write(context,"NODE_WIFI_QUEUED=");
    console_write_hex32(context,(uint32_t)opcode);
    console_write_line(context,"");
    return COMMAND_SERVICE_STATUS_OK;
}

static command_service_status_t console_execute_safe_method(
    const command_service_request_t *request,
    command_service_context_t *context)
{
    switch (request->descriptor->method_id)
    {
        case COMMAND_SERVICE_METHOD_NODESTART:
        {
            uint32_t nonce;
            if (request->argc != 1u ||
                node_nonce_arg_parse(request->argv[0], &nonce) == 0)
                return COMMAND_SERVICE_STATUS_BAD_ARGS;
            if (node_transport_start(nonce, kernel_ticks) == 0)
                return COMMAND_SERVICE_STATUS_BUSY;
            console_write_line(context, "NODE_HELLO_QUEUED");
            return COMMAND_SERVICE_STATUS_OK;
        }
        case COMMAND_SERVICE_METHOD_NODECRC:
            return node_command_crc(request, context);
        case COMMAND_SERVICE_METHOD_NODESTAT:
            node_command_status(context);
            return COMMAND_SERVICE_STATUS_OK;
        case COMMAND_SERVICE_METHOD_NODEWIFI:
            return node_command_wifi(request,context);
        case COMMAND_SERVICE_METHOD_RPCINFO:
        case COMMAND_SERVICE_METHOD_APPLIST:
        case COMMAND_SERVICE_METHOD_APPSTART:
        case COMMAND_SERVICE_METHOD_APPSTOP:
            return console_execute_application_method(request, context);

        case COMMAND_SERVICE_METHOD_SYSINFO:
            return system_identity_write(context);

        case COMMAND_SERVICE_METHOD_SCHEDPROD:
            console_production_scheduler_stats(context);
            return COMMAND_SERVICE_STATUS_OK;

        case COMMAND_SERVICE_METHOD_SCHEDTIMED:
            return scheduler_diagnostics_execute_timed(context);

        case COMMAND_SERVICE_METHOD_SCHEDPRIO:
            return scheduler_diagnostics_execute_priority(context);

        case COMMAND_SERVICE_METHOD_PING:
            console_write_line(context, "PONG");
            break;

        case COMMAND_SERVICE_METHOD_UPTIME:
            command_service_write_hex_line(context, "UPTIME_MS=", kernel_time_now());
            break;

        case COMMAND_SERVICE_METHOD_HEALTH:
            console_write(context, "HEALTH TICK=");
            console_write_hex32(context, kernel_time_now());
            console_write(context, " PC13=");
            console_write_hex32(context, status_led_raw_level());
            console_write(context, " WDOG_ACTIVE=");
            console_write_hex32(context, production_watchdog_active);
            console_write(context, " WDOG_RELOAD_COUNT=");
            console_write_hex32(context, production_watchdog_reload_count);
            console_write(context, " RESET_FLAGS=");
            console_write_hex32(context, production_reset_flags);
            command_service_write_hex_line(context, " IWDG_RESET=", production_iwdg_reset);
            break;

        case COMMAND_SERVICE_METHOD_RXSTAT:
            console_uart_rx_stats(context);
            break;

        case COMMAND_SERVICE_METHOD_CDCSTAT:
            console_usb_cdc_stats(context);
            break;

        case COMMAND_SERVICE_METHOD_MSPSTAT:
            console_msp_stack_stats(context);
            break;

        case COMMAND_SERVICE_METHOD_FAULT:
            console_write_fault(context);
            break;

        case COMMAND_SERVICE_METHOD_I2CSCAN:
            console_i2c_scan(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDPING:
            console_oled_ping(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDTEST:
            console_oled_test(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDTEXT:
            console_oled_text(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDRENDER:
            console_oled_render(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDCONSOLE:
            console_oled_console(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDSCROLL:
            console_oled_scroll(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDDIRTY:
            console_oled_dirty(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDUIUPDATE:
            console_oled_ui_update(context);
            break;

        case COMMAND_SERVICE_METHOD_UIRUNTIME:
            console_oled_runtime(context);
            break;

        case COMMAND_SERVICE_METHOD_OLEDSTATUS:
            console_oled_status(context);
            break;

        case COMMAND_SERVICE_METHOD_HELP:
            return command_service_execute_help(request, context);

        default:
            return COMMAND_SERVICE_STATUS_INTERNAL_ERROR;
    }

    return COMMAND_SERVICE_STATUS_OK;
}

static command_service_status_t console_execute_scheduler_diagnostic(
    const command_service_request_t *request,
    command_service_context_t *context)
{
    static const scheduler_diagnostics_bindings_t bindings =
    {
        console_execute_request,
        oled_runtime_ui_show,
        uart_try_getc,
        production_console_stack,
        PRODUCTION_CONSOLE_STACK_WORDS,
        production_heartbeat_stack,
        PRODUCTION_HEARTBEAT_STACK_WORDS,
        PRODUCTION_CONSOLE_MIN_MARGIN_BYTES,
        PRODUCTION_UART_RX_EVENT
    };

    return scheduler_diagnostics_execute_diagnostic(
        request,
        context,
        &bindings);
}

static void console_watchdog_trip(command_service_context_t *context)
{
    if (production_watchdog_active == 0u)
    {
        console_write_line(context, "WDOG_TRIP_ERR_INACTIVE");
        return;
    }

    if (command_service_write_line(context, "WDOG_TRIP_ARMED") !=
        COMMAND_SERVICE_STATUS_OK)
    {
        return;
    }

    for (;;)
    {
        __asm volatile ("nop");
    }
}

static command_service_status_t console_execute_request(
    const command_service_request_t *request,
    command_service_context_t *context,
    void *handler_context)
{
    (void)handler_context;
    if (
        (request == (const command_service_request_t *)0) ||
        (request->descriptor == (const command_service_descriptor_t *)0)
    ) {
        return COMMAND_SERVICE_STATUS_INTERNAL_ERROR;
    }

    switch (request->descriptor->command_class)
    {
        case COMMAND_SERVICE_CLASS_SAFE:
            return console_execute_safe_method(request, context);

        case COMMAND_SERVICE_CLASS_DIAGNOSTIC:
            /* Node control methods share the bounded task0 command handlers.
             * They are DIAGNOSTIC registry entries, not scheduler tests.
             * Preserve the accepted scheduler diagnostic dispatch unchanged. */
            if (request->descriptor->method_id == COMMAND_SERVICE_METHOD_NODESTART ||
                (request->descriptor->method_id == COMMAND_SERVICE_METHOD_NODECRC ||
                  request->descriptor->method_id == COMMAND_SERVICE_METHOD_NODEWIFI))
            {
                return console_execute_safe_method(request, context);
            }
            return console_execute_scheduler_diagnostic(request, context);

        case COMMAND_SERVICE_CLASS_DESTRUCTIVE:
            if (request->descriptor->method_id == COMMAND_SERVICE_METHOD_ESPAPPRESET)
            {
                /* A raw USART1 text command must never pulse ESP EN.
                 * USB Management also requires the explicit destructive flag. */
                if (context == (command_service_context_t *)0 ||
                    context->source_rx_event_mask !=
                        PRODUCTION_USB_MANAGEMENT_RX_EVENT)
                    return COMMAND_SERVICE_STATUS_BAD_ARGS;
                if (esp_stm32_owner_v1_reset_app(kernel_ticks) == 0)
                    return COMMAND_SERVICE_STATUS_BUSY;
                console_write_line(context, "ESP_APP_RESET_QUEUED");
                return COMMAND_SERVICE_STATUS_OK;
            }
            if (request->descriptor->method_id != COMMAND_SERVICE_METHOD_WDOGTRIP)
            {
                return COMMAND_SERVICE_STATUS_INTERNAL_ERROR;
            }

            console_watchdog_trip(context);
            return COMMAND_SERVICE_STATUS_OK;

        default:
            return COMMAND_SERVICE_STATUS_INTERNAL_ERROR;
    }
}

static void console_execute_state(console_command_state_t *state)
{
    command_service_request_t request;
    command_service_status_t status;

    if ((state == (console_command_state_t *)0) || (state->length == 0u))
    {
        return;
    }

    state->data[state->length] = '\0';
    state->context.write_failed = 0u;

    if (production_console_task_started != 0u)
    {
        ++production_console_command_count;
    }

    status = command_service_parse_line(state->data, &request);
    if (status == COMMAND_SERVICE_STATUS_OK)
    {
        status =
            command_service_execute(
                &request,
                &state->context,
                console_execute_request,
                (void *)0);
    }

    if (
        (status == COMMAND_SERVICE_STATUS_NOT_FOUND) ||
        (status == COMMAND_SERVICE_STATUS_BAD_ARGS) ||
        ((status == COMMAND_SERVICE_STATUS_INTERNAL_ERROR) &&
         (state->context.write_failed == 0u))
    ) {
        (void)command_service_write_line(&state->context, "ERR");
    }

    state->length = 0u;
}

static void console_feed_char(
    console_command_state_t *state,
    char c)
{
    if (state == (console_command_state_t *)0)
    {
        return;
    }

    if ((c == '\r') || (c == '\n'))
    {
        if (state->length != 0u)
        {
            console_execute_state(state);
        }

        return;
    }

    if ((c == '\b') || ((uint8_t)c == 0x7Fu))
    {
        if (state->length != 0u)
        {
            --state->length;
        }

        return;
    }

    if (state->length < (COMMAND_SERVICE_LINE_CAPACITY - 1u))
    {
        state->data[state->length] = c;
        ++state->length;
    }
    else
    {
        state->length = 0u;
        state->context.write_failed = 0u;
        (void)command_service_write_line(&state->context, "ERR");
    }
}

static void console_drain_uart_rx(void)
{
    char c;

    while (uart_try_getc(&c) != 0)
    {
        console_feed_char(&uart_command_state, c);
    }
}


/* This callback is invoked only between complete I2C transfers. The
 * same PSP task owns both OLED rendering and Node Link parsing; cooperative
 * progress avoids long uninterrupted OLED blocks while IRQ38 publishes RX.
 */
static void production_oled_progress_hook(void)
{
    if (scheduler_is_active() != 0)
    {
        node_transport_service(kernel_ticks);
    }
}

static void production_console_task(void *argument)
{
    uint32_t events;

    if (argument != (void *)&production_console_task_cookie)
    {
        production_console_fault = 1u;
        return;
    }

    production_console_task_started = 1u;

    if (application_runtime_bridge_initialize() == 0)
    {
        production_console_fault = 1u;
        return;
    }

    uart_emergency_write_line("SCHED_PROD_CONSOLE_ONLINE");

    for (;;)
    {
        console_drain_uart_rx();
        node_transport_service(kernel_ticks);
        production_console_command_count +=
            usb_management_runtime_service(
                &usb_management_binary_rpc_binding);
        production_watchdog_reload();
        boot_desktop_ui_service();

        ++production_console_wait_count;

        events =
            scheduler_wait_events_timeout(
                PRODUCTION_CONSOLE_RX_EVENTS,
                BOOT_DESKTOP_UI_POLL_MS);

        production_console_wake_events |= events;
        ++production_console_wake_count;

        if ((events & ~PRODUCTION_CONSOLE_RX_EVENTS) != 0u)
        {
            production_console_fault = 1u;
            return;
        }
    }
}

static void production_heartbeat_task(void *argument)
{
    if (argument != (void *)&production_heartbeat_task_cookie)
    {
        production_heartbeat_fault = 1u;
        return;
    }

    production_heartbeat_task_started = 1u;

    for (;;)
    {
        if (
            scheduler_sleep_ms(
                PRODUCTION_HEARTBEAT_PERIOD_MS) == 0
        ) {
            production_heartbeat_fault = 1u;
            return;
        }

        production_heartbeat_led_on ^= 1u;

        status_led_set(production_heartbeat_led_on);

        ++production_heartbeat_count;
        production_watchdog_reload();
    }
}

__attribute__((noreturn))
static void production_fail_closed(
    const char *reason)
{
    uart_emergency_write_line(reason);
    uart_emergency_write_line("SCHED_PROD_FATAL");

    for (;;)
    {
        __asm volatile ("wfi");
    }
}

static void faults_init(void)
{
    SCB_SHCSR |=
        SHCSR_MEMFAULTENA |
        SHCSR_BUSFAULTENA |
        SHCSR_USGFAULTENA;
}

static void systick_init(uint32_t core_clock_hz)
{
    SYST_RVR = (core_clock_hz / 1000u) - 1u;
    SYST_CVR = 0u;
    SYST_CSR = SYST_CLKSOURCE | SYST_TICKINT | SYST_ENABLE;
}

static void panic_delay(void)
{
    for (volatile uint32_t i = 0u; i < 900000u; ++i)
    {
        __asm volatile ("nop");
    }
}

__attribute__((noreturn))
void fault_capture(
    uint32_t *stack,
    uint32_t exc_return,
    uint32_t exception_number)
{
    uint32_t stack_address = (uint32_t)stack;
    uint32_t valid =
        ((stack_address & 0x3u) == 0u) &&
        (stack_address >= SRAM_START) &&
        (stack_address <= (SRAM_END - (8u * sizeof(uint32_t))));

    __asm volatile ("cpsid i");

    fault_record.magic = FAULT_MAGIC;
    fault_record.exception_number = exception_number;
    fault_record.exc_return = exc_return;
    fault_record.stacked_sp = stack_address;
    fault_record.stack_valid = valid;

    fault_record.icsr  = SCB_ICSR;
    fault_record.vtor  = SCB_VTOR;
    fault_record.shcsr = SCB_SHCSR;
    fault_record.cfsr  = SCB_CFSR;
    fault_record.hfsr  = SCB_HFSR;
    fault_record.dfsr  = SCB_DFSR;
    fault_record.mmfar = SCB_MMFAR;
    fault_record.bfar  = SCB_BFAR;
    fault_record.afsr  = SCB_AFSR;

    if (valid != 0u)
    {
        fault_record.r0   = stack[0];
        fault_record.r1   = stack[1];
        fault_record.r2   = stack[2];
        fault_record.r3   = stack[3];
        fault_record.r12  = stack[4];
        fault_record.lr   = stack[5];
        fault_record.pc   = stack[6];
        fault_record.xpsr = stack[7];
    }
    else
    {
        fault_record.r0   = 0u;
        fault_record.r1   = 0u;
        fault_record.r2   = 0u;
        fault_record.r3   = 0u;
        fault_record.r12  = 0u;
        fault_record.lr   = 0u;
        fault_record.pc   = 0u;
        fault_record.xpsr = 0u;
    }

    for (;;)
    {
        for (uint32_t i = 0u; i < exception_number; ++i)
        {
            status_led_set(1u);
            panic_delay();
            status_led_set(0u);
            panic_delay();
        }

        for (uint32_t i = 0u; i < 4u; ++i)
        {
            panic_delay();
        }
    }
}

void SysTick_Handler(void)
{
    ++kernel_ticks;
    scheduler_tick(kernel_ticks);
}

void kernel_main(void)
{
    uint32_t core_clock_hz;
    const scheduler_task_t *task0;
    const scheduler_task_t *task1;
    int task0_bind_result;
    int task0_priority_result;
    int task0_prepare_result;
    int task1_bind_result;
    int task1_priority_result;
    int task1_prepare_result;
    int iwdg_start_result;
    int start_result;

    production_reset_cause_capture();
    status_led_init();
    core_clock_hz = stm32f103_clock_init_72mhz();
    if (core_clock_hz == 0u)
    {
        status_led_set(1u);
        for (;;)
        {
            __asm volatile ("wfi");
        }
    }

    usart1_init();
    i2c1_init();
    mono_fb_init(
        &oled_surface,
        oled_framebuffer,
        SSD1306_WIDTH,
        SSD1306_HEIGHT);
    oled_console_init(&oled_console_state);
    asset_persistence_init();
    application_runtime_bridge_reset();
    if (application_runtime_stop_failure_self_test() == 0)
    {
        production_fail_closed("APP_STOP_SELFTEST_ERR");
    }
    faults_init();
    if (usb_device_init(core_clock_hz) == 0)
    {
        production_fail_closed(
            "USB_CORE_INIT_ERR");
    }

    systick_init(core_clock_hz);

    uart_boot_banner(core_clock_hz);

    if (oled_runtime_ui_show() != 0)
    {
        uart_emergency_write_line("OLED_RUNTIME_UI_OK");
    }
    else
    {
        uart_emergency_write_line("OLED_RUNTIME_UI_ERR");
    }

    /*
     * Normal boot transfers application runtime ownership to two cooperative
     * PSP tasks with disjoint responsibilities.
     *
     * Task 0 owns the production console/runtime path. USART1 IRQ remains the
     * sole USART DR reader, while the USB device IRQ owns CDC and
     * management endpoint/PMA service. IRQ paths publish bytes to independent
     * bounded RX rings before signalling transport-specific scheduler events.
     * Task 0 drains all authoritative transport rings before each combined
     * event wait; management parsing/RPC execution therefore remains Thread/PSP.
     *
     * Task 1 owns normal-runtime PC13 heartbeat policy. It sleeps on the
     * scheduler clock and performs one short GPIO update per wake. SysTick
     * owns timekeeping only and never performs normal heartbeat GPIO writes.
     *
     * The fatal fault path intentionally remains an out-of-band PC13 blinker;
     * it is not part of normal production ownership.
     *
     * When both tasks are BLOCKED, the scheduler host owns Thread/MSP and
     * parks with WFE.
     */
    if (scheduler_init() == 0)
    {
        production_fail_closed(
            "SCHED_PROD_INIT_ERR");
    }

    node_transport_init(kernel_ticks);
    usart2_node_init();
    ssd1306_set_progress_hook(production_oled_progress_hook);
    usb_management_set_rx_notify(usb_management_rx_event_notify);

    uart_command_state.length = 0u;
    uart_command_state.context.write_failed = 0u;

    if (usb_management_runtime_init(
            &production_binary_rpc_workspace) == 0)
    {
        production_fail_closed(
            "USB_MANAGEMENT_RUNTIME_INIT_ERR");
    }

    production_console_task_started = 0u;
    production_console_wait_count = 0u;
    production_console_wake_count = 0u;
    production_console_wake_events = 0u;
    production_console_command_count = 0u;
    production_console_fault = 0u;

    production_heartbeat_task_started = 0u;
    production_heartbeat_count = 0u;
    production_heartbeat_led_on = 0u;
    production_heartbeat_fault = 0u;

    production_watchdog_active = 0u;
    production_watchdog_reload_count = 0u;

    task0_bind_result =
        scheduler_task_stack_bind(
            0u,
            production_console_stack,
            PRODUCTION_CONSOLE_STACK_WORDS);

    task0_priority_result =
        scheduler_task_priority_set(
            0u,
            SCHEDULER_PRIORITY_DEFAULT);

    task0_prepare_result =
        scheduler_task_prepare(
            0u,
            production_console_task,
            (void *)&production_console_task_cookie);

    task1_bind_result =
        scheduler_task_stack_bind(
            1u,
            production_heartbeat_stack,
            PRODUCTION_HEARTBEAT_STACK_WORDS);

    task1_priority_result =
        scheduler_task_priority_set(
            1u,
            SCHEDULER_PRIORITY_LOWEST);

    task1_prepare_result =
        scheduler_task_prepare(
            1u,
            production_heartbeat_task,
            (void *)&production_heartbeat_task_cookie);

    task0 = scheduler_task_get(0u);
    task1 = scheduler_task_get(1u);

    if (
        (task0_bind_result == 0) ||
        (task0_priority_result == 0) ||
        (task0_prepare_result == 0) ||
        (task1_bind_result == 0) ||
        (task1_priority_result == 0) ||
        (task1_prepare_result == 0) ||
        (task0 == (const scheduler_task_t *)0) ||
        (task1 == (const scheduler_task_t *)0) ||
        (task0->state != SCHEDULER_TASK_READY) ||
        (task1->state != SCHEDULER_TASK_READY) ||
        (task0->priority != SCHEDULER_PRIORITY_DEFAULT) ||
        (task1->priority != SCHEDULER_PRIORITY_LOWEST)
    ) {
        production_fail_closed(
            "SCHED_PROD_PREPARE_ERR");
    }

    iwdg_debug_freeze_enable();

    iwdg_start_result =
        iwdg_start(
            PRODUCTION_IWDG_PRESCALER,
            PRODUCTION_IWDG_RELOAD,
            PRODUCTION_IWDG_SPIN_LIMIT);

    if (iwdg_start_result == 0)
    {
        production_fail_closed(
            "IWDG_START_ERR");
    }

    production_watchdog_active = 1u;
    uart_emergency_write_line("IWDG_ACTIVE");
    uart_emergency_write_line("SCHED_PROD_PREPARE_OK");
    uart_emergency_write_line("SCHED_PROD_START");

    start_result = scheduler_start();

    uart_emergency_write("SCHED_PROD_RETURN=");
    uart_emergency_write_hex32((uint32_t)start_result);
    uart_emergency_write("\r\n");

    production_fail_closed(
        "SCHED_PROD_UNEXPECTED_RETURN");
}
