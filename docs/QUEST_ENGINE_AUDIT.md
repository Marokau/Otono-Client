# Declarative Quest Engine Audit

Verified 2026-11-25 against the installed `assets/Quest.wz` and disposable SQLite saves.

## Archive evaluation

`QuestEngine` loads `Check.img`, `Say.img`, and `Act.img` directly at runtime. The currently supported declarative subset resolves:

- start and completion NPC IDs;
- minimum level and one prerequisite quest state;
- numerically ordered opening and completion dialogue; and
- exactly one positive, durable item reward.

Entries requiring mob counts, item consumption, scripts, random reward selections, skills, fame, EXP, currency, or multiple positive reward choices are reported unsupported instead of partially applying them.

Quest 1020 is the non-combat vertical slice. Its NPC IDs, prerequisite, original ordered dialogue, and item 3010000 reward are read from the archive rather than duplicated in source.

## Save migration and transactions

Inventory now uses `(character_id, item_id)` as its key with cascading character ownership. On an older shared-inventory save, the migration attributes existing stacks once to the oldest character ID; this is the only deterministic owner available in the legacy schema. It never duplicates stacks across characters. The migration is transactional and a migrated database is reopened by the test.

Quest state is character-owned. Completion verifies state 1, inserts the reward, and changes state to 2 in one immediate SQLite transaction. An unavailable reward rolls back and leaves state 1 retryable. An early or repeated turn-in changes nothing.

## Verification

- `save_headless` covers migration and reopen, two characters holding different quantities of the same item, reward rollback, repeat rejection, and durable quest/item state.
- `quest_engine_headless` parses quest 1020, rejects its missing prerequisite, starts it once, rejects another character's early turn-in, completes once, and verifies state and reward after reopening.
- The live client routes NPC 10000 through the evaluator when its prerequisite is met and uses the same sequenced transport dialogue as Lua sessions.
- `quest_dialogue_capture` renders wrapped, cleaned archive text over `UIWindow.img/UtilDlgEx` at 800x600; it was visually inspected for readability and complete controls.

The cumulative human checklist retains the end-to-end mouse-driven client completion and relaunch check.
