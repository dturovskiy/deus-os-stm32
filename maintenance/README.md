# ESP01-016 — isolated STM32 maintenance profile

This is a separate engineering profile for controlled STM32-owned ESP app provisioning, not the full normal OS. Normal firmware retains its independent source set and recovery path. The maintenance coordinator, USB40 framing, ROM reply/TX gates, UART adapter, block/whole-image validation and boot-return sources reside in the product tree; owner-specific image selection, native authoring, signing and physical operators are outside Git.

The product source intentionally fails closed when board authority, image identity, session ownership or transport conditions are not qualified. Use exact authenticated floor and signed maintenance/normal recovery packages, immutable expected image/blocks, final physical MD5 and a verified bootloader transition. Never use an unqualified source profile as an installable image. Mock and native link tests are offline only. The newest isolated diagnostic candidate adds first-fault retention and stable observed GPIO verification; real RETURN is not yet proven.

See [the active state](../docs/CURRENT_STATE.md), [the architecture decision](../docs/ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md) and [development and validation guidance](../docs/DEVELOPMENT.md). Public test sources remain in the repository; local test wrappers are outside Git.
