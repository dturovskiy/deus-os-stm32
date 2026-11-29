# Development and validation

The repository is self-contained product source. See [build and test scripts](../scripts/README.md), [architecture](ARCHITECTURE.md), [current product state](CURRENT_STATE.md) and [roadmap](ROADMAP.md).

## Reproducible software verification

- Use the declared ARM toolchain and linker layout for STM32. Build the exact candidate, retain build warnings/errors, check Flash/SRAM budgets and stack bounds, and compare the image and source identities. The ESP8266 toolchain is pinned separately.
- Run the deterministic source tests for the changed subsystem. Host projects use the SDK and locked dependencies declared in the Host tree. From `host/`, restore the solution in locked mode, build Release and run the Core and Transport tests through Microsoft.Testing.Platform. See the [CI workflow](../.github/workflows/ci.yml) for the executable commands and additional ROM-transport regressions.
- Validate USB/RPC and NodeLink frame bounds, session/request correlation, duplicate handling, timeout and failure behavior. Preserve local scheduling, watchdog, OLED and normal application functions. See the [OLED validation guide](OLED_CONSOLE_VALIDATION.md) for display-specific checks.
- Separate offline host tests, target compilation/link and real device measurements. A native host test is not a hardware result. Public CI uses no device, production key or private tooling.

## Hardware and firmware safety

Confirm the real target and electrical ownership before any device operation. Use the published [wiring contract](ESP01_STM32_FULL_OWNERSHIP_WIRING_V1.md) and [firmware update protocol](FIRMWARE_UPDATE_BOOTLOADER_PROTOCOL_V1.md). Check authenticated update format, image size, version floor and an independent recovery path before an update. Keep signing material protected. Never infer successful device mutation from a lost or ambiguous response; reconcile state before a new authorized operation.

Generated binaries, secret material, signed deployment artifacts, host-specific configuration, original execution evidence and internal planning and acceptance records do not belong in the public source repository.
