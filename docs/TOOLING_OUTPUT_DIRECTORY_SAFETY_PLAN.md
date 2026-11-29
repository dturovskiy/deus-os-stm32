# Deus OS — Tooling Output Directory Safety Plan

The shared build/recovery output reset primitive protects source, user data and recovery custody from caller-controlled recursive deletion. It performs no target I/O.

## 3. Selected design

Use one repository-owned shared PowerShell primitive:

`scripts/output_directory_safety.ps1`

It owns validation **and** destructive reset as one operation. Callers must not perform their own `Remove-Item -Recurse` after a separate copied guard.

Frozen public function:

`Reset-DeusGeneratedOutputDirectory`

Required inputs:

- canonical project root;
- requested output directory;
- stable owner ID identifying the calling script.

Required behavior:

1. canonicalize paths before any mutation;
2. require the output path to be a strict descendant of an explicitly safe generated-output root or to carry a valid repository-owned ownership marker for the same owner ID;
3. reject filesystem roots, drive roots, repository root, repository ancestors, user profile/home, the temp root itself, protected repository source/control paths, and ambiguous/empty paths;
4. reject output paths or traversed existing ancestors that are reparse points/junctions/symlinks where canonical ownership cannot be proven;
5. never follow a reparse point during recursive deletion;
6. if an external existing directory is not already owned by the exact owner marker, fail closed rather than deleting it;
7. create/recreate the output directory and write the owner marker only after validation succeeds;
8. return the canonical output path to the caller;
9. emit no target I/O, USB, UART, ST-LINK, reset or Flash action.

Approved generated-output roots:

- strict descendants of `<ProjectRoot>/build`;
- strict descendants of the process temporary directory when the caller owns a unique child directory;
- an external existing directory only when its exact repository-owned marker proves the same owner ID.

The helper must not treat string-prefix matching as path containment authority. Containment must use canonical path semantics with directory-boundary awareness.

## 4. Ownership marker

The marker is tooling metadata only and must not enter firmware/recovery payload identity.

Freeze marker filename:

`.deus-generated-output.json`

Minimum fields:

- schema/version;
- owner ID;
- canonical project-root identity/path;
- explicit generated-output marker.

The helper may overwrite its own valid marker during reset. A malformed marker, wrong owner ID or marker/path mismatch is a fail-closed condition.

## 6. PowerShell 7 path-safety test matrix

Before any destructive test, use disposable directories only.

Must PASS:

- nonexistent `<ProjectRoot>/build/<unique>`;
- existing owned `<ProjectRoot>/build/<unique>`;
- unique child of process temp;
- existing external disposable directory carrying exact owner marker.

Must FAIL before deletion:

- empty/whitespace path;
- filesystem/drive root;
- project root;
- any ancestor of project root;
- `<ProjectRoot>/src`, `include`, `scripts`, `.git` or another protected non-build subtree;
- user profile/home;
- process temp root itself;
- external existing directory without marker;
- wrong-owner or malformed marker;
- path escaping an approved root through `..`;
- reparse/junction/symlink output or unsafe traversed ancestor;
- path that resolves to the same canonical protected location through alternate spelling.

Failure proof must include a sentinel file in the forbidden directory that remains byte-exact after rejection.

## 7. Firmware-candidate identity consequence

Changing `scripts/build_firmware.ps1` changes the firmware candidate tree and therefore the embedded `DEUS_FIRMWARE_SOURCE_TREE_HEX` provenance literal even when compiler/linker behavior is unchanged.

Tooling-only changes should therefore:

- fresh-build the exact pre-RDC-04 baseline and candidate with the accepted GNU Arm toolchain;
- require identical Flash/SRAM, load/runtime sections, global symbol addresses and retained stack data;
- require candidate BIN equality after substituting only the one 40-byte source-tree provenance literal;
- treat any other load-image delta as a product/tooling regression;
- perform no target I/O when equivalence is exact.

Recovery-bundle generators must also reproduce their payload/content identities except for intentionally changed safety metadata outside immutable product payloads.

## Historical verification

Disposable path-safety matrix 27/27 passed. Historical ARM image comparison normalized only the 40-byte provenance literal; Flash/SRAM, linked symbols and stack data remained identical. Re-establish equivalence when changing build behavior.

## Validation criterion

All active caller-controlled output resets must use the shared fail-closed primitive; forbidden paths must preserve their sentinel bytes. Reproduce payload identity for tooling-only changes.
