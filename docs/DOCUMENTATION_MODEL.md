# Documentation model

Git source bytes and commit identity establish what is implemented. [CURRENT_STATE.md](CURRENT_STATE.md) owns public product status; [ROADMAP.md](ROADMAP.md) owns product direction. [ARCHITECTURE.md](ARCHITECTURE.md) and scoped protocol/design documents define stable technical invariants. [DEVELOPMENT.md](DEVELOPMENT.md) describes public build/test and hardware qualification boundaries.

Public documentation contains product behavior, reproducible build/test interfaces, architectural decisions, technical validation criteria and limitations. Internal execution plans, acceptance ledgers, operator runbooks and original evidence are maintained separately and are not shipped. A fresh checkout must not require those materials.

Distinguish host tests, target compilation/link, physical measurements and accepted deployment. Historical results do not establish current device state.
