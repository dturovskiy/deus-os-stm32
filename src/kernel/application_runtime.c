#include <stdint.h>
#include "kernel/application_runtime.h"
#ifdef DEUS_NODE_RAM_CLIENT_V0_ENABLE
#include "kernel/node_transport.h"
#endif

typedef char application_event_size_must_be_12[
    (sizeof(application_event_t) == 12u) ? 1 : -1];
typedef char application_view_rows_must_be_three[
    (APPLICATION_VIEW_ROWS == 3u) ? 1 : -1];
typedef char application_view_columns_must_be_twenty_one[
    (APPLICATION_VIEW_COLUMNS == 21u) ? 1 : -1];
typedef char application_lifecycle_values_must_match[
    ((APPLICATION_STATE_REGISTERED == 0) &&
     (APPLICATION_STATE_STOPPED == 1) &&
     (APPLICATION_STATE_STARTING == 2) &&
     (APPLICATION_STATE_RUNNING == 3) &&
     (APPLICATION_STATE_BLOCKED == 4) &&
     (APPLICATION_STATE_STOPPING == 5) &&
     (APPLICATION_STATE_FAILED == 6)) ? 1 : -1];

static int application_builtin_init(void)
{
    return 1;
}

static int application_builtin_start(
    const application_service_snapshot_t *services)
{
    return services != (const application_service_snapshot_t *)0;
}

static uint32_t application_builtin_event(
    const application_event_t *event,
    const application_service_snapshot_t *services)
{
    if ((event == (const application_event_t *)0) ||
        (services == (const application_service_snapshot_t *)0))
    {
        return 0u;
    }

    return 0u;
}

static int application_system_home_render(
    application_view_t *view,
    const application_service_snapshot_t *services)
{
    if ((view == (application_view_t *)0) ||
        (services == (const application_service_snapshot_t *)0))
    {
        return 0;
    }

    application_view_clear(view);

    return
        (application_view_set_row(view, 0u, "DEUS OS") != 0) &&
        (application_view_set_row(view, 1u, "DESKTOP") != 0) &&
        (application_view_set_row(view, 2u, "READY") != 0);
}

static int application_device_info_render(
    application_view_t *view,
    const application_service_snapshot_t *services)
{
    if ((view == (application_view_t *)0) ||
        (services == (const application_service_snapshot_t *)0))
    {
        return 0;
    }

    application_view_clear(view);

    return
        (application_view_set_row(view, 0u, "DEUS OS") != 0) &&
        (application_view_set_row(view, 1u, "DEVICE INFO") != 0) &&
        (application_view_set_row(view, 2u, "STM32F103") != 0);
}

static int application_builtin_stop(
    const application_service_snapshot_t *services)
{
    return services != (const application_service_snapshot_t *)0;
}

#ifdef DEUS_NODE_RAM_CLIENT_V0_ENABLE
/* Explicit system application, not a background job. The single ESP RAM
 * object is BENCH scratch. appstart 3 clears it only after accepted CAPS.
 * At most one request per service pass; no mirrored 1 KiB or retry. */
static uint8_t ramtest_phase; /* 0 failed/stopped, 1 caps, 2 clear, 3 append, 4 crc, 5 read, 6 pass, 7 awaiting existing PING */
static uint16_t ramtest_offset;
static uint32_t ramtest_sent;
static int ramtest_send(uint8_t phase,uint8_t op,const uint8_t *p,
                       uint8_t n,uint32_t now)
{
    ramtest_phase=0u;
    if(node_transport_ram_request(op,p,n,now)){
        ramtest_sent=now;ramtest_phase=phase;
    }
    return 1; /* unavailable remote node must not kill the local application */
}
static int ramtest_start(const application_service_snapshot_t *s)
{
    ramtest_offset=0u;
    if(node_transport_ram_waiting_ping()){
        ramtest_phase=7u;ramtest_sent=s->uptime_ms;return 1;
    }
    return ramtest_send(1u,DEUS_RAM_CAPS,0,0,s->uptime_ms);
}
static int ramtest_stop(const application_service_snapshot_t *s)
{
    (void)s;ramtest_phase=0u;return 1;
}
static int ramtest_render(application_view_t *v,const application_service_snapshot_t *s)
{
    (void)s;
    return application_view_set_row(v,0u,"ESP RAM TEST") &&
           application_view_set_row(v,1u,"1024 B REMOTE") &&
           application_view_set_row(v,2u,ramtest_phase==6u?"PASS CRC B70B4C26":
               ramtest_phase?"RUNNING":"FAILED / OFFLINE");
}
/* Transport validates the full reply shape, offsets, length and correlation.
 * Verify exact test content as well as remote-computed IEEE CRC32.
 * No automatic new HELLO, retry or UART ownership transfer. */
static int ramtest_service(uint32_t now)
{
    node_transport_ram_result_t r;
    uint8_t p[24],n,op,phase=ramtest_phase;
    if(phase==0u||phase==6u)return 0;
    /* Admission wait only: no CAPS or RAM mutation has been sent yet. */
    if(phase==7u){
        if((uint32_t)(now-ramtest_sent)>900u)goto failed;
        if(node_transport_ram_waiting_ping())return 0;
        return ramtest_send(1u,DEUS_RAM_CAPS,0,0,now) && !ramtest_phase;
    }
    if(!node_transport_ram_result_get(&r)){
        if((uint32_t)(now-ramtest_sent)<=900u)return 0;
        goto failed;
    }
    if(r.error)return (ramtest_phase=0u,1);
    switch(phase){
    case 1u:
        if(r.type!=0xB0u)goto failed;
        return ramtest_send(2u,DEUS_RAM_CLEAR,0,0,now) && !ramtest_phase;
    case 2u:
        if(r.type!=0xB1u)goto failed;
        break;
    case 3u:
        if(r.type!=0xB2u)goto failed;
        ramtest_offset=(uint16_t)(r.payload[0]|((uint16_t)r.payload[1]<<8));
        if(ramtest_offset==1024u)
            return ramtest_send(4u,DEUS_RAM_CRC32,0,0,now) && !ramtest_phase;
        break;
    case 4u:
        if(r.type!=0xB4u||r.payload[0]!=0u||r.payload[1]!=4u||
           r.payload[2]!=0x26u||r.payload[3]!=0x4cu||
           r.payload[4]!=0x0bu||r.payload[5]!=0xb7u)goto failed;
        ramtest_offset=0u;
        break;
    case 5u:
        if(r.type!=0xB3u)goto failed;
        n=r.payload[2];
        for(uint8_t i=0;i<n;++i)
            if(r.payload[3u+i]!=(uint8_t)(ramtest_offset+i))goto failed;
        ramtest_offset=(uint16_t)(ramtest_offset+n);
        if(ramtest_offset==1024u){ramtest_phase=6u;return 1;}
        break;
    default:goto failed;
    }
    if(ramtest_offset>=1024u)goto failed;
    p[0]=(uint8_t)ramtest_offset;p[1]=(uint8_t)(ramtest_offset>>8);
    n=phase<4u?22u:21u;
    if(n>1024u-ramtest_offset)n=(uint8_t)(1024u-ramtest_offset);
    if(phase<4u){
        for(uint8_t i=0;i<n;++i)p[2u+i]=(uint8_t)(ramtest_offset+i);
        n=(uint8_t)(n+2u);op=DEUS_RAM_APPEND;phase=3u;
    }else{
        p[2]=n;n=3u;op=DEUS_RAM_READ;phase=5u;
    }
    ramtest_send(phase,op,p,n,now);
    return !ramtest_phase;
failed:
    ramtest_phase=0u;return 1;
}
#endif

static const application_descriptor_t application_registry[] =
{
    {
        APPLICATION_ID_SYSTEM_HOME,
        APPLICATION_RUNTIME_ABI_VERSION,
        APPLICATION_FLAG_SYSTEM,
        "system.home",
        application_builtin_init,
        application_builtin_start,
        application_builtin_event,
        application_system_home_render,
        application_builtin_stop
    },
    {
        APPLICATION_ID_DEVICE_INFO,
        APPLICATION_RUNTIME_ABI_VERSION,
        APPLICATION_FLAG_SYSTEM,
        "device.info",
        application_builtin_init,
        application_builtin_start,
        application_builtin_event,
        application_device_info_render,
        application_builtin_stop
    }
#ifdef DEUS_NODE_RAM_CLIENT_V0_ENABLE
    ,{APPLICATION_ID_NODE_RAMTEST,APPLICATION_RUNTIME_ABI_VERSION,
      APPLICATION_FLAG_SYSTEM,"node.ramtest",application_builtin_init,
      ramtest_start,application_builtin_event,ramtest_render,ramtest_stop}
#endif
};

typedef char application_registry_count_must_match[
    ((sizeof(application_registry) / sizeof(application_registry[0])) ==
     APPLICATION_RUNTIME_REGISTRY_COUNT) ? 1 : -1];

static void application_counter_increment(uint32_t *counter)
{
    if ((counter != (uint32_t *)0) && (*counter != 0xFFFFFFFFu))
    {
        ++(*counter);
    }
}

static int application_runtime_index_from_id(
    uint16_t id,
    uint32_t *index_out)
{
    uint32_t index;

    if ((id == 0u) || (index_out == (uint32_t *)0))
    {
        return 0;
    }

    for (index = 0u; index < application_runtime_registry_count(); ++index)
    {
        if (application_registry[index].id == id)
        {
            *index_out = index;
            return 1;
        }
    }

    return 0;
}

static int application_view_equal(
    const application_view_t *left,
    const application_view_t *right)
{
    uint32_t row;
    uint32_t column;

    if ((left == (const application_view_t *)0) ||
        (right == (const application_view_t *)0))
    {
        return 0;
    }

    for (row = 0u; row < APPLICATION_VIEW_ROWS; ++row)
    {
        for (column = 0u; column < APPLICATION_VIEW_STORAGE_COLUMNS; ++column)
        {
            if (left->rows[row][column] != right->rows[row][column])
            {
                return 0;
            }
        }
    }

    return 1;
}

static void application_view_copy(
    application_view_t *destination,
    const application_view_t *source)
{
    uint32_t row;
    uint32_t column;

    if ((destination == (application_view_t *)0) ||
        (source == (const application_view_t *)0))
    {
        return;
    }

    for (row = 0u; row < APPLICATION_VIEW_ROWS; ++row)
    {
        for (column = 0u; column < APPLICATION_VIEW_STORAGE_COLUMNS; ++column)
        {
            destination->rows[row][column] = source->rows[row][column];
        }
    }
}

static int application_runtime_render_active(
    application_runtime_t *runtime,
    const application_service_snapshot_t *services)
{
    application_view_t *candidate;
    const application_descriptor_t *descriptor;
    uint32_t index;

    if ((runtime == (application_runtime_t *)0) ||
        (services == (const application_service_snapshot_t *)0) ||
        (runtime->active_id == 0u) ||
        (application_runtime_index_from_id(runtime->active_id, &index) == 0))
    {
        return 0;
    }

    descriptor = &application_registry[index];

    if ((runtime->states[index] != (uint8_t)APPLICATION_STATE_RUNNING) ||
        (descriptor->render == (application_render_callback_t)0))
    {
        return 0;
    }

    candidate = &runtime->staging_view;
    application_view_clear(candidate);

    if (descriptor->render(candidate, services) == 0)
    {
        if (runtime->render_pending == 0u)
        {
            application_counter_increment(&runtime->fault_count);
        }

        runtime->render_pending = 1u;
        return 0;
    }

    runtime->render_pending = 0u;

    if (application_view_equal(&runtime->view, candidate) == 0)
    {
        application_view_copy(&runtime->view, candidate);
        runtime->view_dirty = 1u;
        application_counter_increment(&runtime->view_revision);
    }

    return 1;
}

static int application_runtime_start_home_fallback(
    application_runtime_t *runtime,
    const application_service_snapshot_t *services)
{
    uint32_t home_index;
    const application_descriptor_t *home;

    if ((runtime == (application_runtime_t *)0) ||
        (services == (const application_service_snapshot_t *)0) ||
        (application_runtime_index_from_id(
            APPLICATION_ID_SYSTEM_HOME,
            &home_index) == 0))
    {
        return 0;
    }

    home = &application_registry[home_index];

    if (runtime->states[home_index] == (uint8_t)APPLICATION_STATE_FAILED)
    {
        runtime->active_id = 0u;
        return 0;
    }

    runtime->states[home_index] = (uint8_t)APPLICATION_STATE_STARTING;

    if ((home->start == (application_start_callback_t)0) ||
        (home->start(services) == 0))
    {
        runtime->states[home_index] = (uint8_t)APPLICATION_STATE_FAILED;
        runtime->active_id = 0u;
        application_counter_increment(&runtime->fault_count);
        return 0;
    }

    runtime->states[home_index] = (uint8_t)APPLICATION_STATE_RUNNING;
    runtime->active_id = APPLICATION_ID_SYSTEM_HOME;
    (void)application_runtime_render_active(runtime, services);

    return 1;
}

void application_view_clear(application_view_t *view)
{
    uint32_t row;
    uint32_t column;

    if (view == (application_view_t *)0)
    {
        return;
    }

    for (row = 0u; row < APPLICATION_VIEW_ROWS; ++row)
    {
        for (column = 0u; column < APPLICATION_VIEW_STORAGE_COLUMNS; ++column)
        {
            view->rows[row][column] = '\0';
        }
    }
}

int application_view_set_row(
    application_view_t *view,
    uint32_t row,
    const char *text)
{
    uint32_t column = 0u;

    if ((view == (application_view_t *)0) ||
        (text == (const char *)0) ||
        (row >= APPLICATION_VIEW_ROWS))
    {
        return 0;
    }

    while ((text[column] != '\0') && (column < APPLICATION_VIEW_COLUMNS))
    {
        view->rows[row][column] = text[column];
        ++column;
    }

    if (text[column] != '\0')
    {
        return 0;
    }

    while (column < APPLICATION_VIEW_STORAGE_COLUMNS)
    {
        view->rows[row][column] = '\0';
        ++column;
    }

    return 1;
}

void application_runtime_reset(application_runtime_t *runtime)
{
    uint32_t index;

    if (runtime == (application_runtime_t *)0)
    {
        return;
    }

    application_view_clear(&runtime->view);
    application_view_clear(&runtime->staging_view);
    runtime->fault_count = 0u;
    runtime->event_count = 0u;
    runtime->view_revision = 0u;
    runtime->last_event_value0 = 0u;
    runtime->last_event_value1 = 0u;
    runtime->active_id = 0u;
    runtime->last_event_type = 0u;
    runtime->last_event_source = 0u;

    for (index = 0u; index < APPLICATION_RUNTIME_REGISTRY_COUNT; ++index)
    {
        runtime->states[index] = (uint8_t)APPLICATION_STATE_REGISTERED;
    }

    runtime->initialized = 0u;
    runtime->view_dirty = 0u;
    runtime->render_pending = 0u;
    runtime->reserved = 0u;
}

int application_runtime_initialize(application_runtime_t *runtime)
{
    uint32_t index;
    uint32_t home_index;

    if (runtime == (application_runtime_t *)0)
    {
        return 0;
    }

    if (runtime->initialized != 0u)
    {
        return 1;
    }

    for (index = 0u; index < APPLICATION_RUNTIME_REGISTRY_COUNT; ++index)
    {
        runtime->states[index] = (uint8_t)APPLICATION_STATE_REGISTERED;

        if ((application_registry[index].init == (application_init_callback_t)0) ||
            (application_registry[index].init() == 0))
        {
            runtime->states[index] = (uint8_t)APPLICATION_STATE_FAILED;
            application_counter_increment(&runtime->fault_count);
        }
        else
        {
            runtime->states[index] = (uint8_t)APPLICATION_STATE_STOPPED;
        }
    }

    runtime->initialized = 1u;

    if (application_runtime_index_from_id(
            APPLICATION_ID_SYSTEM_HOME,
            &home_index) == 0)
    {
        return 0;
    }

    return runtime->states[home_index] ==
        (uint8_t)APPLICATION_STATE_STOPPED;
}

uint32_t application_runtime_registry_count(void)
{
    return (uint32_t)(
        sizeof(application_registry) /
        sizeof(application_registry[0]));
}

const application_descriptor_t *application_runtime_registry_at(uint32_t index)
{
    if (index >= application_runtime_registry_count())
    {
        return (const application_descriptor_t *)0;
    }

    return &application_registry[index];
}

const application_descriptor_t *application_runtime_find(uint16_t id)
{
    uint32_t index;

    if (application_runtime_index_from_id(id, &index) == 0)
    {
        return (const application_descriptor_t *)0;
    }

    return &application_registry[index];
}

const char *application_runtime_state_name(application_lifecycle_state_t state)
{
    switch (state)
    {
        case APPLICATION_STATE_REGISTERED:
            return "REGISTERED";
        case APPLICATION_STATE_STOPPED:
            return "STOPPED";
        case APPLICATION_STATE_STARTING:
            return "STARTING";
        case APPLICATION_STATE_RUNNING:
            return "RUNNING";
        case APPLICATION_STATE_BLOCKED:
            return "BLOCKED";
        case APPLICATION_STATE_STOPPING:
            return "STOPPING";
        case APPLICATION_STATE_FAILED:
            return "FAILED";
        default:
            return "UNKNOWN";
    }
}

const application_view_t *application_runtime_view_get(
    const application_runtime_t *runtime)
{
    if ((runtime == (const application_runtime_t *)0) ||
        (runtime->active_id == 0u))
    {
        return (const application_view_t *)0;
    }

    return &runtime->view;
}

void application_runtime_view_consumed(application_runtime_t *runtime)
{
    if (runtime != (application_runtime_t *)0)
    {
        runtime->view_dirty = 0u;
    }
}

static int application_runtime_stop_owner(
    application_runtime_t *runtime,
    uint32_t current_index,
    application_stop_callback_t stop,
    const application_service_snapshot_t *services)
{
    runtime->states[current_index] =
        (uint8_t)APPLICATION_STATE_STOPPING;

    if ((stop == (application_stop_callback_t)0) ||
        (stop(services) == 0))
    {
        runtime->states[current_index] =
            (uint8_t)APPLICATION_STATE_FAILED;
        application_counter_increment(&runtime->fault_count);
        return 0;
    }

    runtime->states[current_index] =
        (uint8_t)APPLICATION_STATE_STOPPED;
    runtime->active_id = 0u;
    return 1;
}

static int application_runtime_failing_stop(
    const application_service_snapshot_t *services)
{
    (void)services;
    return 0;
}

int application_runtime_stop_failure_self_test(void)
{
    application_runtime_t runtime;
    application_service_snapshot_t services = { 0 };

    application_runtime_reset(&runtime);
    runtime.initialized = 1u;
    runtime.active_id = APPLICATION_ID_DEVICE_INFO;
    runtime.states[0] = (uint8_t)APPLICATION_STATE_RUNNING;
    runtime.states[1] = (uint8_t)APPLICATION_STATE_RUNNING;

    if (application_runtime_stop_owner(
            &runtime,
            1u,
            application_runtime_failing_stop,
            &services) != 0)
    {
        return 0;
    }

    if ((runtime.active_id != APPLICATION_ID_DEVICE_INFO) ||
        (runtime.states[1] != (uint8_t)APPLICATION_STATE_FAILED) ||
        (runtime.states[0] != (uint8_t)APPLICATION_STATE_RUNNING) ||
        (runtime.fault_count != 1u))
    {
        return 0;
    }

    runtime.states[0] = (uint8_t)APPLICATION_STATE_STOPPED;
    if (application_runtime_start(
            &runtime,
            APPLICATION_ID_SYSTEM_HOME,
            &services) != 0)
    {
        return 0;
    }

    return
        (runtime.active_id == APPLICATION_ID_DEVICE_INFO) &&
        (runtime.states[1] == (uint8_t)APPLICATION_STATE_FAILED) &&
        (runtime.states[0] == (uint8_t)APPLICATION_STATE_STOPPED) &&
        (runtime.fault_count == 1u);
}

int application_runtime_start(
    application_runtime_t *runtime,
    uint16_t id,
    const application_service_snapshot_t *services)
{
    uint32_t target_index;
    uint32_t current_index;
    const application_descriptor_t *target;

    if ((runtime == (application_runtime_t *)0) ||
        (services == (const application_service_snapshot_t *)0) ||
        (runtime->initialized == 0u) ||
        (application_runtime_index_from_id(id, &target_index) == 0))
    {
        return 0;
    }

    if ((runtime->active_id == id) &&
        (runtime->states[target_index] == (uint8_t)APPLICATION_STATE_RUNNING))
    {
        return 1;
    }

    if (runtime->states[target_index] == (uint8_t)APPLICATION_STATE_FAILED)
    {
        return 0;
    }

    if (runtime->active_id != 0u)
    {
        const application_descriptor_t *current;

        if (application_runtime_index_from_id(
                runtime->active_id,
                &current_index) == 0)
        {
            return 0;
        }

        current = &application_registry[current_index];

        if (runtime->states[current_index] == (uint8_t)APPLICATION_STATE_FAILED)
        {
            return 0;
        }

        if (application_runtime_stop_owner(
                runtime,
                current_index,
                current->stop,
                services) == 0)
        {
            return 0;
        }
    }

    target = &application_registry[target_index];
    runtime->states[target_index] = (uint8_t)APPLICATION_STATE_STARTING;

    if ((target->start == (application_start_callback_t)0) ||
        (target->start(services) == 0))
    {
        runtime->states[target_index] = (uint8_t)APPLICATION_STATE_FAILED;
        application_counter_increment(&runtime->fault_count);

        if (id != APPLICATION_ID_SYSTEM_HOME)
        {
            (void)application_runtime_start_home_fallback(runtime, services);
        }

        return 0;
    }

    runtime->states[target_index] = (uint8_t)APPLICATION_STATE_RUNNING;
    runtime->active_id = id;
    (void)application_runtime_render_active(runtime, services);

    return 1;
}

int application_runtime_stop(
    application_runtime_t *runtime,
    const application_service_snapshot_t *services)
{
    if ((runtime == (application_runtime_t *)0) ||
        (services == (const application_service_snapshot_t *)0) ||
        (runtime->initialized == 0u))
    {
        return 0;
    }

    if (runtime->active_id == APPLICATION_ID_SYSTEM_HOME)
    {
        return 1;
    }

    return application_runtime_start(
        runtime,
        APPLICATION_ID_SYSTEM_HOME,
        services);
}

int application_runtime_dispatch_event(
    application_runtime_t *runtime,
    const application_event_t *event,
    const application_service_snapshot_t *services)
{
    uint32_t index;
    uint32_t effects;
    const application_descriptor_t *descriptor;

    if ((runtime == (application_runtime_t *)0) ||
        (event == (const application_event_t *)0) ||
        (services == (const application_service_snapshot_t *)0) ||
        (runtime->initialized == 0u) ||
        (runtime->active_id == 0u) ||
        (application_runtime_index_from_id(runtime->active_id, &index) == 0))
    {
        return 0;
    }

    descriptor = &application_registry[index];

    if ((runtime->states[index] != (uint8_t)APPLICATION_STATE_RUNNING) ||
        (descriptor->event == (application_event_callback_t)0))
    {
        return 0;
    }

    runtime->last_event_type = event->type;
    runtime->last_event_source = event->source;
    runtime->last_event_value0 = event->value0;
    runtime->last_event_value1 = event->value1;
    application_counter_increment(&runtime->event_count);

    effects = descriptor->event(event, services);

    if ((effects & ~APPLICATION_EFFECT_VIEW_DIRTY) != 0u)
    {
        application_counter_increment(&runtime->fault_count);
        effects &= APPLICATION_EFFECT_VIEW_DIRTY;
    }

    if ((effects & APPLICATION_EFFECT_VIEW_DIRTY) != 0u)
    {
        return application_runtime_render_active(runtime, services);
    }

    return 1;
}

int application_runtime_service(
    application_runtime_t *runtime,
    const application_service_snapshot_t *services)
{
    if ((runtime == (application_runtime_t *)0) ||
        (services == (const application_service_snapshot_t *)0) ||
        (runtime->initialized == 0u))
    {
        return 0;
    }

#ifdef DEUS_NODE_RAM_CLIENT_V0_ENABLE
    if(runtime->active_id==APPLICATION_ID_NODE_RAMTEST &&
       ramtest_service(services->uptime_ms))
        runtime->render_pending=1u;
#endif
    if (runtime->render_pending != 0u)
    {
        return application_runtime_render_active(runtime, services);
    }

    return 1;
}
