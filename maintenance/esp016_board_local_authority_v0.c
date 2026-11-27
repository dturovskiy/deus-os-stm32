/* ESP01-016 embedded fixed-authority, source-only fail CLOSED.
 * Owner/recovery/floor/rail/straps/NodeLink/physical pad evidence is
 * not available in this isolated image. No GPIO/UART occurs here.
 * No fake physical proof, USB authorization or software bypass.
 */
#include "kernel/esp016_board_local_authority_v0.h"
static int owner_not_attested(void *ctx){(void)ctx;return 0;}
static int signed_floor_not_attested(void *ctx){(void)ctx;return 0;}
static int rail_not_attested(void *ctx){(void)ctx;return 0;}
static int strap_not_attested(void *ctx){(void)ctx;return 0;}
static int nodelink_owner_not_attested(void *ctx){(void)ctx;return 0;}
static int physical_pads_not_attested(void *ctx){(void)ctx;return 0;}
/* Pinned static table: callers cannot substitute arbitrary callbacks
 * in the real PHYSICAL=1 build, even if a host submits such bytes. */
static const esp016_local_rom_qualifiers_v0_t fixed_local={
 (void*)0,owner_not_attested,signed_floor_not_attested,
 rail_not_attested,strap_not_attested,nodelink_owner_not_attested,
 physical_pads_not_attested
};
const esp016_local_rom_qualifiers_v0_t *
esp016_board_local_authority_v0_fixed(void)
{
 return &fixed_local;
}
