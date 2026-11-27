/* ESP01-016 fixed board-local callback source identity.
 * PHYSICAL=1 source coverage is NOT physical evidence or authorization.
 * Until separately qualified owner+recovery+electrical sources exist,
 * every predicate is a hard DENY. No USB/host mutable state.
 */
#ifndef ESP016_BOARD_LOCAL_AUTHORITY_V0_H
#define ESP016_BOARD_LOCAL_AUTHORITY_V0_H
#include "kernel/esp016_local_rom_admission_v0.h"
const esp016_local_rom_qualifiers_v0_t *
esp016_board_local_authority_v0_fixed(void);
#endif
