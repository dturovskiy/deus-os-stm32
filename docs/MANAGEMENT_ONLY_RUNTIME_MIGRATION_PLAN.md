# Management-only runtime USB — technical contract

The Management-only runtime removes USB CDC ACM and retains the independent USART1 diagnostic console, authenticated bootloader, application and persistence ownership. The historical composite runtime was 1209:000C with CDC IF0/1 and vendor Management IF2. Management-only uses test identity 1209:000E, vendor IF0 FF/00/00, bulk OUT 0x04 / IN 0x84, 64-byte packets; configuration descriptor 32 B, BOS 33 B, MS OS 2.0 descriptor set 178 B. Device class/subclass/protocol 00/00/00. No CDC IAD, EP1/2/3, CDC buffers or hidden virtual-COM emulation. EP4 PMA RX 0x180, TX 0x1C0. The existing Management interface GUID is {C8B05EDE-1683-5002-81F0-95636B89CEC6}. MS OS 2.0 vendor request 0x20, bmRequestType 0xC0, wValue 0, wIndex 0x0007, WINUSB compatible ID and matching DeviceInterfaceGUIDs REG_MULTI_SZ. The separate bootloader 1209:000D remains vendor IF0, bulk 0x01/0x81, distinct GUID and existing update ABI. Test identity is not a release/manufacturing identity.

Preserve EP0 standard/vendor handling, SET_CONFIGURATION, reset/re-enumeration, PMA and IRQ ownership. WinUSB/libusb Host support distinct 000C/IF2 and 000E/IF0 profiles, checking VID/PID/interface and endpoints. A discovery locator or GUID is not physical identity authentication. Keep the binary frame/RPC ABI and request correlation, service 3 and existing method IDs; the original migration preserved 36 methods, the current registry has subsequently evolved (see [current state](CURRENT_STATE.md)). CRC and CLASS_SAFE do not establish authentication or a read-only access boundary.

## Legacy cdcstat

RPC 0x0005, zero arguments, one CRLF-terminated response line, success status. The 15 32-bit hexadecimal fields retain exact order:

`USB_CDC_CONFIGURED CONFIGURATION RX_PACKETS RX_BYTES RX_DROPS RX_HIGH_WATER TX_PACKETS TX_BYTES TX_DROPS TX_HIGH_WATER CONTROL BAUD STOP PARITY DATA_BITS`.

USB_CDC_CONFIGURED is always 0. CONFIGURATION is the shared USB configured state (0 or 1), consistent with GET_CONFIGURATION. All thirteen other CDC-only fields are zero. No hidden CDC state or traffic is fabricated.

## Validation and security

Keep bounded typed read-only operations separate from app start/stop, configuration writes, generic RPC and active probes. The historical bounded diagnostic IDs are uptime 0x0002, rxstat 0x0004, cdcstat 0x0005, mspstat 0x0006, schedprod 0x0007, fault 0x000A. Do not expose arbitrary caller-selected RPC as remote management. Local USB is a physically trusted interface; LAN access requires its own authentication and authorization.

Flash ceiling 53,248 B; engineering static SRAM ceiling 11,264 B. Verify actual linked descriptors, source/target identity, native Host tests, runtime USB enumeration/driver binding, IWDG, UART/OLED, intact stack canaries and measured MSP/console/heartbeat margin; historical qualification required at least 256 B measured margin on each, not a worst-case nested-stack proof. Authenticated update and recovery remain separate, with verified version floor. See [firmware protocol](FIRMWARE_UPDATE_BOOTLOADER_PROTOCOL_V1.md), [USB identity policy](USB_IDENTITY_POLICY.md), [development](DEVELOPMENT.md) and [current state](CURRENT_STATE.md). Historical formal acceptance does not follow from bench installation.
