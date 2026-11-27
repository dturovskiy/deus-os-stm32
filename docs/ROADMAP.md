# Roadmap

Current priority: establish a working Wi-Fi service through STM32 without sacrificing full Deus OS functionality.

## Active ESP01-016 sequence

1. Reuse the signed, offline-qualified Maintenance37 / Normal38 / Recovery39 candidates. Qualify the owner-scoped physical operator; do not rebuild accepted unchanged inputs.
2. Install the exact diagnostic ESP app through the STM32-controlled app-only maintenance path. Verify all blocks and final MD5. Return to normal runtime using a verified transition; preserve first-fault diagnostics if it fails.
3. Establish NodeLink, read baseline trace status, execute one new RF scan and capture bounded post-failure diagnostics if necessary. Diagnose the actual failing SDK step/reset reason before changing the RF configuration.
4. After physical scan success, explicitly select an authorized open test AP, verify association/DHCP and typed IP/mask/gateway, leave and verify radio state. Keep credential-bearing WPA flows out of the current CRC-only protocol.
5. Implement safe bounded NodeLink session renewal (including exhausted sequence and RAM/AP ownership semantics), then qualify OLED IP presentation and application-level network service.

## Product constraints

Preserve published USB, transport, bootloader/update, application runtime, scheduler, OLED, asset/persistence and Host foundations. Maintain the existing Flash/SRAM/stack limits, independent recovery path, pin ownership and no-replay safety. ESP handles resource services; the STM32 normal image remains the control plane. See [CURRENT_STATE.md](CURRENT_STATE.md), [ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md) and the full functional preservation budget.

Formal migration/production acceptance remains separately scoped. Do not add new enterprise infrastructure to ordinary BENCH work. Historical detailed roadmaps and original acceptance records are preserved outside the public repository.
