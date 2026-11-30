/* BENCH pairing: public keys only on NodeLink, physically trusted wire.
 * No automatic RF, private key/PSK on wire, or persistent credentials. */
#ifndef DEUS_WEB_PAIR_V0_H
#define DEUS_WEB_PAIR_V0_H
#include <stdint.h>
#include <stddef.h>
#define DEUS_WEB_PAIR_WORDS 8u
#define DEUS_WEB_PAIR_KEY_BYTES 32u
#define DEUS_WEB_PAIR_TIMEOUT_MS 60000u
typedef enum {
 DEUS_PAIR_IDLE=0, DEUS_PAIR_COLLECT=1, DEUS_PAIR_PREPARING=2,
 DEUS_PAIR_READY=3, DEUS_PAIR_STARTING=4, DEUS_PAIR_ACTIVE=5,
 DEUS_PAIR_CLOSED=6, DEUS_PAIR_FAULT=7
} deus_web_pair_state_t;
typedef struct {
 void *context;
 int (*prepare)(void *,uint32_t);
 /* 0 pending, 1 entropy-ready, negative fault. */
 int (*ready)(void *,uint32_t);
 /* Ephemeral X25519/KX: 32-byte public peer/local keys, 32 ASCII PSK bytes.
    Backend must wipe private scalars, intermediate and rejected outputs. */
 int (*derive)(void *,const uint8_t *,uint8_t *,uint8_t *);
 int (*start)(void *,const uint8_t *,size_t,uint32_t);
 int (*stop)(void *);
 /* 0 pending, 1 active, 2 clean closed, negative fault. */
 int (*status)(void *,uint32_t *);
} deus_web_pair_ops_t;
typedef struct {
 deus_web_pair_ops_t ops;
 uint32_t since,ipv4;
 uint8_t peer[32],pub[32],psk[DEUS_WEB_PAIR_KEY_BYTES];
 uint8_t state,words,read_mask,claimed;
} deus_web_pair_v0_t;
void deus_web_pair_init(deus_web_pair_v0_t *,const deus_web_pair_ops_t *);
int deus_web_pair_put(deus_web_pair_v0_t *,uint8_t,uint32_t,uint32_t);
int deus_web_pair_prepare(deus_web_pair_v0_t *,uint32_t);
int deus_web_pair_get(deus_web_pair_v0_t *,uint8_t,uint32_t *);
int deus_web_pair_start(deus_web_pair_v0_t *,uint32_t);
int deus_web_pair_stop(deus_web_pair_v0_t *);
void deus_web_pair_poll(deus_web_pair_v0_t *,uint32_t);
void deus_web_pair_session_changed(deus_web_pair_v0_t *);
#endif
