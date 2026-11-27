/* Trust boundary: independently authenticated LOCAL one-shot owner intent.
 * This is NOT a software switch, USB opcode, session tag, GPIO readback,
 * precompiled token or acceptance of external unsigned host state.
 * No qualified physical owner-intent source currently exists: DENY.
 */
#ifndef ESP016_BOARD_LOCAL_INTENT_V0_H
#define ESP016_BOARD_LOCAL_INTENT_V0_H
/* 0 no independently attested intent, 1 one genuine scoped physical
 * event from a future qualified local hardware mechanism, <0 fault.
 * Current actual product backend unconditionally returns 0. */
int esp016_board_local_intent_v0_poll(void);
#endif
