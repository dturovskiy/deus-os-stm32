# Roadmap

Current priority: establish a working Wi-Fi service through STM32 without sacrificing full Deus OS functionality.

## Active ESP01-016 sequence

1. Completed: Maintenance37 installed, exact diagnostic ESP app uploaded, final MD5 accepted, automatic RETURN and signed Normal38 update physically succeeded. Recovery39 remains available.
2. Completed: NodeLink HELLO, CAPS and baseline RTC diagnostic STATUS. One scan failed closed and immediate diagnostic HELLO timed out.
3. Completed: delayed logical HELLO recovered without commanded reset; retained RTC record identifies ESP_RST_WDT at esp_wifi_init. Localize internal driver/PHY/UART/supplicant subphase before changing RF configuration. The subphase image and Maintenance40 app-only profile passed native Xtensa/link, C#/C lifecycle and ARM14 checks. Windows native signing and original signed-evidence verification passed. The scoped physical operator passed native build and offline preflight. Maintenance40, SUBTRACE427 app MD5, automatic RETURN, Normal41 and first physical Wi-Fi scan passed. The prior watchdog did not recur in this run; the exact internal cause remains unknown. Preserve the working image. No watchdog suppression or blind retry.
4. Next: explicitly select an authorized open test AP from a new correlated scan, verify association/DHCP and typed IP/mask/gateway, leave and verify radio state. No new Flash is needed. Keep credential-bearing WPA flows out of the current CRC-only protocol.
5. Implement safe bounded NodeLink session renewal (including exhausted sequence and RAM/AP ownership semantics), then qualify OLED IP presentation and application-level network service.

## Product constraints

Preserve published USB, transport, bootloader/update, application runtime, scheduler, OLED, asset/persistence and Host foundations. Maintain the existing Flash/SRAM/stack limits, independent recovery path, pin ownership and no-replay safety. ESP handles resource services; the STM32 normal image remains the control plane. See [CURRENT_STATE.md](CURRENT_STATE.md), [ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md) and the full functional preservation budget.

Formal migration/production acceptance remains separately scoped. Do not add new enterprise infrastructure to ordinary BENCH work. Historical detailed roadmaps and original acceptance records are preserved outside the public repository.
