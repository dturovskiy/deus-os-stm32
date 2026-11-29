# ESP8266 maintenance bridge

The bounded bridge is part of the separately admitted STM32 maintenance/update path, not a normal unrestricted UART service. Keep session/sequence and replay checks, explicit ROM ownership, uncertain-write fail-closed behavior, image verification and authenticated return to normal firmware.

Public source and deterministic regression tests reside here. Physical operators, exact image inputs and original evidence are separate private artifacts. See [bridge design](../../../docs/ESP01_FLASH_BRIDGE_MAINTENANCE_V0_DESIGN.md) and [current state](../../../docs/CURRENT_STATE.md). Offline tests do not authorize hardware access or prove a physical update.
