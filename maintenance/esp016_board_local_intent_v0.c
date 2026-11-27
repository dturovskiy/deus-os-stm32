/* ESP01-016 owner-intent source: default permanently DENY.
 * External measured board electronics / independent recovery-floor and
 * an actual owner-scoped physical GO have NOT been established.
 * The USB host must not be able to manufacture this predicate.
 * This is intentionally NOT a test-injectable signed production switch.
 */
#include "kernel/esp016_board_local_intent_v0.h"
int esp016_board_local_intent_v0_poll(void)
{
 return 0;
}
