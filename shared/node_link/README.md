# Deus Node Link v0 — portable C11 codec

The shared module provides transport-independent CRC16 CCITT-FALSE, IEEE CRC32, wire encoding/decoding, a bounded incremental stream parser and controller/worker reference state machines. It has no dynamic allocation, MCU registers or hardware I/O.

- `include/deus_node_link.h` — public API.
- `src/deus_node_link.c` — codec and bounded state.
- `tests/node_link_tests.c` — deterministic frames and malformed/sequence/session/correlation/retry tests.

STM32 keeps compatibility compilation paths `OS/include/deus_node_link.h` and `OS/src/drivers/deus_node_link.c` that include this canonical implementation. ESP SDK uses the same shared source. New source-locked packs must include both canonical shared C/header inputs and the relevant bridge paths; never modify an already sealed historical pack. Host CI checks preprocessed equivalence and both compile paths.

## Wire limits

Frame magic D5 4E, major 1, node 1, little-endian sequence (1..65535), payload 0..24, session ID u32 at offset 10, CRC16 over bytes 2..13+N. Total 16+N, maximum 40 bytes. HELLO carries zero session and a nonzero challenge. HELLO_ACK and subsequent traffic correlate to that challenge. A controller accepts only matching outstanding replies; identical duplicates do not re-execute work. The parser uses fixed storage and a partial-frame deadline. Controller deadlines are values, not a hardware scheduling guarantee.

## Host test

Run from this directory, writing outputs outside the checkout:

```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
  -I include src/deus_node_link.c tests/node_link_tests.c \
  -o /tmp/deus_node_link_host_tests
/tmp/deus_node_link_host_tests
```

Do not commit binaries. Host tests do not prove physical transport timing. See [distributed runtime architecture](../../docs/ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md) and [current state](../../docs/CURRENT_STATE.md) for current integration.
