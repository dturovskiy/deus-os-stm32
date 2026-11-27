# ESP01-016 — full Deus OS functionality preservation and integration budget

## Non-regression boundary

Preserve full normal scheduler/context switching, SVC, watchdog, OLED/UI/fonts, command ABI, application runtime, asset transfer/persistence, USB management, NodeLink and Wi-Fi client. Do not remove features or reduce stack/recovery reserves to fit an uploader.

## Measured additive experiment (ARM14)

| Metric | Full normal | Full normal + retained maintenance | Budget |
|---|---:|---:|---:|
| Flash loadable section bytes | 52,372 | 69,536 (failed link) | 53,248 |
| RAM data + bss excluding MSP | 6,652 | 9,508 | — |
| RAM including reserved 2,048-byte MSP | 8,700 | 11,556 | 11,264 |
| Flash remaining | 876 | -16,288 | >=0 |
| RAM remaining | 2,564 | -292 | >=0 |

The experiment retained the normal source set and additionally forced the maintenance context and service code into the image. It failed the actual linker size constraint. It was not an integrated runtime or an impossibility theorem. The authenticated block table accounts for 6,976 bytes; deleting verification would still not close the measured deficit and is prohibited.

## Architecture decision

Use compact normal clients and ESP-side services, with a separate recoverable maintenance profile. Preserve block authentication, immutable whole-image preflight and final MD5; do not claim simultaneous full OS/upload functionality. Future optimization must be justified by actual complete target link, stack graph and functional tests, not unreachable code elimination.
