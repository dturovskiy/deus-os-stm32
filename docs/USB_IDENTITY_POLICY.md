# STM32 OS — USB Development Identity Policy

Status: **PRIVATE DEVELOPMENT/TESTING POLICY — NOT A PRODUCT IDENTITY**

The Management-only 1209:000E/IF0 runtime is the last verified bench profile; see [CURRENT_STATE.md](CURRENT_STATE.md). Earlier composite and core profiles remain historical. The Test PID restriction is unchanged.

## Development profiles

The published native USB Device core foundation uses the historical profile:

```text
Boundary  NATIVE_USB_DEVICE_CORE_FOUNDATION
VID       0x1209
PID       0x000A
Product   Deus OS USB Core
Status    published / historical core profile
```

The published CDC ACM console boundary uses a distinct profile:

```text
Boundary  USB_CDC_ACM_CONSOLE_FOUNDATION
VID       0x1209
PID       0x000B
Product   Deus OS CDC Console
Status    published CDC profile / private-test identity
```

`0x000A`, `0x000B`, `0x000C`, `0x000D` and proposed `0x000E` are pid.codes private **Test PID** reservations under VID `0x1209`. They may be used only for private in-house testing and never for redistributed, sold or manufactured devices; they are not globally unique product identifiers. Naming an experimental PID here **does not** constitute Gate-0 approval or authorization to flash it.

Authoritative allocation references:

- `https://pid.codes/1209/000A/`
- `https://pid.codes/1209/` (Test PID list including `0x000B`, `0x000C`, `0x000D` and `0x000E`)
- `https://pid.codes/1209/000E/` (official private Test PID confirmation for the proposed Management-only candidate)

USB-IF remains the authority for USB Vendor IDs. This project does not claim ownership of VID `0x1209`; it uses only the private-test permission granted by that VID owner for these Test PIDs.

## Why the CDC boundary uses a different PID

The CDC ACM descriptor/class topology and Windows driver binding differ materially from the published vendor-specific core profile. Reusing `1209:000A` could cause host-side device-node/descriptor/driver cache ambiguity during development. `1209:000B` gives the CDC profile a clean private-test identity while preserving the published `000A` evidence unchanged.

## USB management-device development profile

The `USB_MANAGEMENT_DEVICE_FOUNDATION` uses a third, distinct private-test topology identity:

```text
Boundary  USB_MANAGEMENT_DEVICE_FOUNDATION
VID       0x1209
PID       0x000C
Product   Deus OS Device
Status    private-test composite CDC + WinUSB management profile
```

The new PID is required because the host-visible topology changes from CDC-only to a composite device with a vendor-specific WinUSB management interface. Reusing `0x000B` would risk Windows device-node/driver-cache ambiguity.

The stable management device-interface GUID is not the USB product identity. It is a host discovery ABI for the WinUSB management interface:

`{C8B05EDE-1683-5002-81F0-95636B89CEC6}`

## Management-only Test PID profile

VID:PID 1209:000E, vendor Management IF0 FF/00/00, bulk OUT 0x04 / IN 0x84, 64-byte packets, no CDC ACM interfaces or IAD. It preserves the Management GUID {C8B05EDE-1683-5002-81F0-95636B89CEC6} and uses MS OS 2.0 WINUSB function subset IF0. Host discovery distinguishes historical 000C/IF2, current 000E/IF0 and separate bootloader 000D/IF0 by topology, identity and endpoints.

[1209/000E](https://pid.codes/1209/000E/) is a Test PID reserved for private in-house experiments, not an assigned release identity. The [Test PID usage restriction](https://pid.codes/pids/) excludes manufactured, redistributed and sold devices. See [Management-only USB contract](MANAGEMENT_ONLY_RUNTIME_MIGRATION_PLAN.md).

## Bootloader development profile

`FIRMWARE_UPDATE_BOOTLOADER_FOUNDATION` froze and now publishes a fourth private-test identity because the bootloader topology is a single vendor/bulk interface rather than the runtime composite device:

```text
Boundary  FIRMWARE_UPDATE_BOOTLOADER_FOUNDATION
VID       0x1209
PID       0x000D
Product   Deus OS Bootloader
Status    published Firmware Update / Bootloader private-test vendor-bulk profile
```

Using a distinct PID prevents the runtime `000C` composite CDC/management descriptor and Windows function-binding history from being reused for the bootloader's different interface-0 topology. Windows bootloader binding is WinUSB through its own Microsoft OS 2.0 descriptor; Linux uses libusb.

The stable bootloader device-interface GUID is a separate host discovery ABI from the runtime management IF2 GUID:

`{F08907B7-BEC4-5FCF-BC4C-B446ED345D87}`

The bootloader Microsoft OS 2.0 descriptor set publishes that value through the `DeviceInterfaceGUIDs` `REG_MULTI_SZ` property for interface 0. Windows bootloader discovery and the descriptor must match exactly.

## Hard restrictions

- private bench/development testing only;
- no redistribution of firmware/devices configured with these Test PIDs as a product identity;
- no sale or manufacturing with these identities;
- no claim that any private-test profile is globally unique;
- no use of ST, ST-LINK, Arduino, or unrelated third-party VID/PID values;
- production/release identity requires a separately authorized VID/PID before release.

## Descriptor policy

VID/PID constants must be centralized in the native USB descriptor/policy source and match the active boundary documented here exactly.

Product strings are development identifiers, not stable public product identities.

A boundary that changes USB class topology in a way that changes host binding should use an explicitly documented development profile rather than silently reusing a previous profile.

## Scope

These experimental identities are not authorization to install firmware or distribute a device. Current observed status is maintained in CURRENT_STATE.md. A production identity requires separate authorization.
