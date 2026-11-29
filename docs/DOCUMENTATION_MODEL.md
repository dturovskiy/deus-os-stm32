# Documentation model

Git source bytes and commit identity establish what is implemented. [CURRENT_STATE.md](CURRENT_STATE.md) is the sole public current-state authority; [ROADMAP.md](ROADMAP.md) owns sequencing. [ARCHITECTURE.md](ARCHITECTURE.md) and scoped protocol/design documents own stable technical invariants. Acceptance plans state required qualification predicates; historical records do not authorize new execution.

Public documentation contains product behavior, reproducible build/test interfaces, architectural decisions, qualification results and limitations. Keep local machine paths, credentials, private operational runbooks, exact owner receipts and internal task/checklist state outside the public checkout. A fresh checkout must not require private tooling.

Distinguish host tests, target compilation/link, physical measurements and accepted deployment. Do not convert a planned operation into a result or infer physical PASS from offline tests. Preserve original evidence separately. Ordinary development uses the shortest bounded bench loop; formal acceptance has separate explicit scope. See [build and recovery principles](HARNESS_EVIDENCE_RECOVERY_PLAYBOOK.md) and [artifact custody](ARTIFACT_CUSTODY_AND_RECOVERY.md).
