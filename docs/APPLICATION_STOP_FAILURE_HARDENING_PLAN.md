# Deus OS — Application Stop-Failure Hardening Plan

Status: **FDC-07 / GATES 0–7 ACCEPTED / PUBLISHED `6aa2df19ab02c14bde38833e738fe825008102e8`**

Baseline: `21e45b1dd7b1b5b701b087f44d1b29676ce0e6d9`

## Purpose

Freeze fail-closed lifecycle/resource ownership before any resource-owning application is accepted.

## Confirmed audit finding

Current `application_runtime_start()` marks a current application `FAILED` when its `stop()` callback fails, increments the fault counter, but then clears `active_id` and proceeds toward starting the replacement. This loses unresolved ownership and is exactly the FDC-07 defect.

## Frozen semantics

When stopping the current non-home application:

- enter `STOPPING`;
- if `stop()` succeeds: transition to `STOPPED`, clear `active_id`, then a requested replacement may start;
- if `stop()` fails or is absent: transition current app to `FAILED`, increment fault count, **preserve `active_id` as the unresolved owner**, return failure immediately, and do not start a replacement or home fallback;
- a failed unresolved owner may not be silently restarted/replaced through the normal start path;
- successful existing built-in start/stop/repeated-start behavior remains unchanged.

The initial built-ins still own no independent peripheral resources; this boundary freezes semantics before such ownership exists.

## Frozen source boundary

Authorized:

- `src/kernel/application_runtime.c`
- `include/kernel/application_runtime.h`
- `src/kernel.c` only to execute one deterministic boot-time synthetic self-test before normal application ownership begins.

No public RPC ID, command-service ID, application ID, lifecycle numeric value or application ABI version changes.

## Deterministic synthetic proof

Add a bounded allocation-free self-test that exercises the same internal stop-transition primitive with a synthetic failing stop callback. It must prove:

- state becomes `FAILED`;
- active ownership remains the failing current ID;
- fault count increments once;
- replacement/home is not started;
- no production global runtime state is retained from the test.

## Exit criterion

No failed resource release can silently transfer application ownership, and the exact source plus hardware regression is accepted.
