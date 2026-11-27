#ifndef KERNEL_COMMAND_SERVICE_H
#define KERNEL_COMMAND_SERVICE_H

#include <stdint.h>

#define COMMAND_SERVICE_FOUNDATION_VERSION 3u
#define COMMAND_SERVICE_LINE_CAPACITY       32u
#define COMMAND_SERVICE_MAX_ARGS             4u

typedef enum
{
    COMMAND_SERVICE_STATUS_OK = 0,
    COMMAND_SERVICE_STATUS_NOT_FOUND,
    COMMAND_SERVICE_STATUS_BAD_ARGS,
    COMMAND_SERVICE_STATUS_BUSY,
    COMMAND_SERVICE_STATUS_INTERNAL_ERROR
} command_service_status_t;

typedef enum
{
    COMMAND_SERVICE_CLASS_SAFE = 0,
    COMMAND_SERVICE_CLASS_DIAGNOSTIC,
    COMMAND_SERVICE_CLASS_DESTRUCTIVE
} command_service_class_t;

typedef enum
{
    COMMAND_SERVICE_RPC_PING = 0x0001u,
    COMMAND_SERVICE_RPC_UPTIME = 0x0002u,
    COMMAND_SERVICE_RPC_HEALTH = 0x0003u,
    COMMAND_SERVICE_RPC_RXSTAT = 0x0004u,
    COMMAND_SERVICE_RPC_CDCSTAT = 0x0005u,
    COMMAND_SERVICE_RPC_MSPSTAT = 0x0006u,
    COMMAND_SERVICE_RPC_SCHEDPROD = 0x0007u,
    COMMAND_SERVICE_RPC_SCHEDTIMED = 0x0008u,
    COMMAND_SERVICE_RPC_SCHEDPRIO = 0x0009u,
    COMMAND_SERVICE_RPC_FAULT = 0x000Au,
    COMMAND_SERVICE_RPC_I2CSCAN = 0x000Bu,
    COMMAND_SERVICE_RPC_OLEDPING = 0x000Cu,
    COMMAND_SERVICE_RPC_OLEDTEST = 0x000Du,
    COMMAND_SERVICE_RPC_OLEDTEXT = 0x000Eu,
    COMMAND_SERVICE_RPC_OLEDRENDER = 0x000Fu,
    COMMAND_SERVICE_RPC_OLEDCONSOLE = 0x0010u,
    COMMAND_SERVICE_RPC_OLEDSCROLL = 0x0011u,
    COMMAND_SERVICE_RPC_OLEDDIRTY = 0x0012u,
    COMMAND_SERVICE_RPC_OLEDUIUPDATE = 0x0013u,
    COMMAND_SERVICE_RPC_UIRUNTIME = 0x0014u,
    COMMAND_SERVICE_RPC_OLEDSTATUS = 0x0015u,
    COMMAND_SERVICE_RPC_SCHEDTEST = 0x0016u,
    COMMAND_SERVICE_RPC_SCHEDCOOP = 0x0017u,
    COMMAND_SERVICE_RPC_SCHEDPREEMPT = 0x0018u,
    COMMAND_SERVICE_RPC_SCHEDSTACK = 0x0019u,
    COMMAND_SERVICE_RPC_SCHEDWORKLOAD = 0x001Au,
    COMMAND_SERVICE_RPC_SCHEDCONSOLEPROBE = 0x001Bu,
    COMMAND_SERVICE_RPC_SCHEDWAITWAKE = 0x001Cu,
    COMMAND_SERVICE_RPC_SCHEDISOLATE = 0x001Du,
    COMMAND_SERVICE_RPC_WDOGTRIP = 0x001Eu,
    COMMAND_SERVICE_RPC_HELP = 0x001Fu,
    COMMAND_SERVICE_RPC_RPCINFO = 0x0020u,
    COMMAND_SERVICE_RPC_APPLIST = 0x0021u,
    COMMAND_SERVICE_RPC_APPSTART = 0x0022u,
    COMMAND_SERVICE_RPC_APPSTOP = 0x0023u,
    COMMAND_SERVICE_RPC_SYSINFO = 0x0024u,
    COMMAND_SERVICE_RPC_NODESTART = 0x0025u,
    COMMAND_SERVICE_RPC_NODECRC = 0x0026u,
    COMMAND_SERVICE_RPC_NODESTAT = 0x0027u,
    COMMAND_SERVICE_RPC_NODEWIFI = 0x0028u,
    COMMAND_SERVICE_RPC_ESPAPPRESET = 0x0029u
} command_service_rpc_id_t;

typedef enum
{
    COMMAND_SERVICE_METHOD_PING = 0,
    COMMAND_SERVICE_METHOD_UPTIME,
    COMMAND_SERVICE_METHOD_HEALTH,
    COMMAND_SERVICE_METHOD_RXSTAT,
    COMMAND_SERVICE_METHOD_CDCSTAT,
    COMMAND_SERVICE_METHOD_MSPSTAT,
    COMMAND_SERVICE_METHOD_SCHEDPROD,
    COMMAND_SERVICE_METHOD_SCHEDTIMED,
    COMMAND_SERVICE_METHOD_SCHEDPRIO,
    COMMAND_SERVICE_METHOD_FAULT,
    COMMAND_SERVICE_METHOD_I2CSCAN,
    COMMAND_SERVICE_METHOD_OLEDPING,
    COMMAND_SERVICE_METHOD_OLEDTEST,
    COMMAND_SERVICE_METHOD_OLEDTEXT,
    COMMAND_SERVICE_METHOD_OLEDRENDER,
    COMMAND_SERVICE_METHOD_OLEDCONSOLE,
    COMMAND_SERVICE_METHOD_OLEDSCROLL,
    COMMAND_SERVICE_METHOD_OLEDDIRTY,
    COMMAND_SERVICE_METHOD_OLEDUIUPDATE,
    COMMAND_SERVICE_METHOD_UIRUNTIME,
    COMMAND_SERVICE_METHOD_OLEDSTATUS,
    COMMAND_SERVICE_METHOD_SCHEDTEST,
    COMMAND_SERVICE_METHOD_SCHEDCOOP,
    COMMAND_SERVICE_METHOD_SCHEDPREEMPT,
    COMMAND_SERVICE_METHOD_SCHEDSTACK,
    COMMAND_SERVICE_METHOD_SCHEDWORKLOAD,
    COMMAND_SERVICE_METHOD_SCHEDCONSOLEPROBE,
    COMMAND_SERVICE_METHOD_SCHEDWAITWAKE,
    COMMAND_SERVICE_METHOD_SCHEDISOLATE,
    COMMAND_SERVICE_METHOD_WDOGTRIP,
    COMMAND_SERVICE_METHOD_HELP,
    COMMAND_SERVICE_METHOD_RPCINFO,
    COMMAND_SERVICE_METHOD_APPLIST,
    COMMAND_SERVICE_METHOD_APPSTART,
    COMMAND_SERVICE_METHOD_APPSTOP,
    COMMAND_SERVICE_METHOD_SYSINFO,
    COMMAND_SERVICE_METHOD_NODESTART,
    COMMAND_SERVICE_METHOD_NODECRC,
    COMMAND_SERVICE_METHOD_NODESTAT,
    COMMAND_SERVICE_METHOD_NODEWIFI,
    COMMAND_SERVICE_METHOD_ESPAPPRESET,
    COMMAND_SERVICE_METHOD_COUNT
} command_service_method_id_t;

typedef int (*command_service_write_byte_t)(void *context, uint8_t byte);

typedef struct
{
    command_service_write_byte_t write_byte;
    void *write_context;
    uint32_t source_rx_event_mask;
    uint32_t write_failed;
} command_service_context_t;

typedef struct
{
    const char *name;
    uint16_t rpc_id;
    command_service_method_id_t method_id;
    command_service_class_t command_class;
    uint8_t min_args;
    uint8_t max_args;
} command_service_descriptor_t;

typedef struct
{
    const command_service_descriptor_t *descriptor;
    uint32_t argc;
    const char *argv[COMMAND_SERVICE_MAX_ARGS];
} command_service_request_t;

typedef command_service_status_t (*command_service_handler_t)(
    const command_service_request_t *request,
    command_service_context_t *context,
    void *handler_context);

uint32_t command_service_registry_count(void);
const command_service_descriptor_t *command_service_registry_at(uint32_t index);
const command_service_descriptor_t *command_service_find(const char *name);
const command_service_descriptor_t *command_service_find_rpc_id(uint16_t rpc_id);
const char *command_service_class_name(command_service_class_t command_class);
command_service_status_t command_service_parse_line(
    char *line,
    command_service_request_t *request);
command_service_status_t command_service_write_byte(
    command_service_context_t *context,
    uint8_t byte);
command_service_status_t command_service_write(
    command_service_context_t *context,
    const char *text);
command_service_status_t command_service_write_line(
    command_service_context_t *context,
    const char *text);
command_service_status_t command_service_write_hex32(
    command_service_context_t *context,
    uint32_t value);
/* Preserve original three independent writes even after a failed sink byte. */
void command_service_write_hex_line(
    command_service_context_t *context,
    const char *label,
    uint32_t value);
/* Compact equivalent of label+hex and prefix+suffix label+hex.
 * Split label is one logical write; hex/CRLF attempts stay independent. */
void command_service_write_hex_field(command_service_context_t *context,
    const char *label,uint32_t value);
void command_service_write_prefixed_hex_field(command_service_context_t *context,
    const char *prefix,const char *suffix,uint32_t value);
void command_service_write_prefixed_hex_line(command_service_context_t *context,
    const char *prefix,const char *suffix,uint32_t value);
command_service_status_t command_service_execute_help(
    const command_service_request_t *request,
    command_service_context_t *context);

command_service_status_t command_service_execute(
    const command_service_request_t *request,
    command_service_context_t *context,
    command_service_handler_t handler,
    void *handler_context);

#endif
