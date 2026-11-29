# Repository build and test scripts

This directory contains reproducible product build, package creation, recovery and offline PowerShell regression tooling.

- `build_firmware.ps1`, `build_bootloader.ps1`, `output_directory_safety.ps1`: ARM toolchain build and output safety.
- `create_firmware_update_package.ps1`, `create_bootloader_recovery_bundle.ps1`: package and bootloader recovery-format tooling. The latter preserves the original baseline-v1/update-v2 qualification format, not a current signed recovery package.
- `stm32_bootloader_recovery.ps1`, `stm32_readonly_flash_preflight.ps1`: scoped recovery-format validation/inspection; not run on hardware by CI. The obsolete standalone 54-KiB Asset recovery scripts are not part of the current checkout.
- `tests/public_sanitization_power_shell_offline.ps1`: offline synthetic regression.

A fresh public checkout must not require private operator tools. Generated files, one-shot diagnostic scripts, machine-specific configuration and protected artifacts belong outside the source checkout. CI tests software only; hardware operations and protected signing require independent admission.

See [current product state](../docs/CURRENT_STATE.md).
