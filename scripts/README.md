# Repository build and test scripts

This directory contains reproducible product build, package creation, recovery and offline PowerShell regression tooling.

- `build_firmware.ps1`, `build_bootloader.ps1`, `output_directory_safety.ps1`: ARM toolchain build and output safety.
- `create_firmware_update_package.ps1`, `create_asset_recovery_bundle.ps1`, `create_bootloader_recovery_bundle.ps1`: package/recovery format tooling.
- `stm32_asset_recovery.ps1`, `stm32_bootloader_recovery.ps1`, `stm32_readonly_flash_preflight.ps1`: scoped recovery and inspection; not run by CI.
- `tests/public_sanitization_power_shell_offline.ps1`: offline synthetic regression.

A fresh public checkout must not require private operator tools. Generated files, one-shot diagnostic scripts, machine-specific configuration and protected artifacts belong outside the source checkout. CI tests software only; hardware operations and protected signing require independent admission.

See [current product state](../docs/CURRENT_STATE.md).
