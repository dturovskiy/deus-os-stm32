# Deus OS — Desktop Published Asset Inspector Plan

**Accepted follow-up (2026-10-16):** the published implementation's real **read-only compiled-default fallback UI Gate 3b** was accepted through the owner's temporary Windows native-USB connection, actual WinUSB + CLI read results and an operator-attested Avalonia `READY` / manual asset Refresh view. `PHYSICAL_DESKTOP_UI=OPERATOR_ATTESTED_PASS` for this fallback slice; evidence ZIP CRC and 32/32 file hashes independently checked (full artifact ID retained privately). A positive physical read of previously **committed** OLED layout stays `NOT_VERIFIED`. This is neither a write acceptance nor a permanent topology change. Earlier `NOT_VERIFIED` text below is the historical source-publication checkpoint, not the current Gate 3b disposition.


## Need and reuse

**Pre-implementation baseline:** Avalonia Desktop showed system identity, health and applications but did not show published asset status or OLED layout. The new inspector was subsequently implemented and hosted-CI accepted at `4729341e732ffd61e7fe2b0e48973f2c98726a5d` (87 Core / 24 Transport PASS). Connected UI acceptance was still unverified at the earlier source-publication checkpoint; the fallback UI path subsequently passed on 2026-10-16. CLI already has `config-status` / `config-read`; Core `ManagementServiceOperations.AssetStatusAsync` and `ReadOledUiLayoutAsync` already enforce `AssetAccessPolicy.PublishedOnly`. This is a concrete UI consumer and does **not** justify a new `HostManagementRuntime`, service executable, duplicate USB client, transport, parser or RPC contract.


## Frozen implementation — Gate 1 source accepted/published

Only **three** existing tracked source/test files may change:

1. `host/src/DeusOs.Control.Desktop/DesktopController.cs`: compose existing `ManagementServiceOperations` over the existing private `DeusDeviceSession`, exposing only `AssetStatusAsync` and `ReadOledUiLayoutAsync` for the new UI. No new ownership, discovery or protocol logic.
2. `host/src/DeusOs.Control.Desktop/MainWindow.cs`: one explicitly triggered **Refresh published asset** button and read-only status/layout text. Display asset committed generation, payload size and CRC32; when a committed layout exists display validated console rectangle through `OledUiLayoutConfigV1.Deserialize`; otherwise clearly show compiled-default fallback. Never write asset/config or change existing application controls.
3. `host/tests/DeusOs.Control.Core.Tests/ManagementServiceOperationTests.cs`: new **actually executed** synthetic Core test cases for the published asset status/read facade, including no-record fallback and/or capability rejection. Existing 84 Core and 24 Transport tests remain; test-count increase is verified from actual run, not assumed.

No `.csproj`, `packages.lock.json`, `host/DeusOs.Control.sln`, CI workflow, Core implementation, bootloader, target firmware, network listener or private material changes.

## Interaction, safety and lifecycle

- A separate Refresh button is disabled until `ConnectionState.Ready` and `SystemCapability.AssetConfigurationTransfer`; no asset polling or automatic requests on startup/connection. No transport I/O from constructor. Read runs only on explicit user action.
- Use existing session serialization; do **not** add a second lock or independent reconnect loop. Avoid stale result display after session changes by checking `ConnectionState.Ready` and the original `NegotiationResult` identity upon completion. Clear asset text on fault, disconnect and recovery; refresh only on explicit click after recovery.
- A device with no asset-transfer capability must present `Unavailable` and issue **zero** asset reads. If there is no committed record, show fallback rather than fabricating persisted data. Malformed payload, CRC, timeout and disconnected status must surface existing Core typed failures; do not hide them or retry writes.
- Do not expose `WriteOledUiLayoutAsync`, `PrepublicationAcceptance`, raw RPC selector or destructive firmware actions. Existing accepted Core operation catalog **5 ReadOnly / 3 Control / 0 Destructive** remains unchanged. One UI button does not confer a new security boundary.
- USB locator is not authenticated board identity; `DisposeAsync` has no guaranteed hard deadline when native transport hangs. Do not claim either is solved.
- Accessibility/observability: text values legible in ScrollViewer, button labels explicit, disabled state visible; no new network endpoints.
