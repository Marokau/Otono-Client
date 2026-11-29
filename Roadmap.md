# Otono Standalone Roadmap 2.0 — v95 Server Client

> **Purpose:** Build a clean-room, cross-platform C++ client for compatible v95 servers, using Otono as the current interoperability oracle. The server is authoritative; local authority code is test-harness-only while it is removed in verified slices.
>
> **Rules:** [AGENTS.md](AGENTS.md) remains authoritative. Preserve the audited login, world/channel, character selection/creation, and cursor systems. Load artwork and world data from the user's installed archives at runtime. Do not copy Java server implementation into production C++; use it as a behavioral specification and external oracle. Never commit credentials, PICs, account identifiers, machine identifiers, client keys, or reusable session material.

## Baseline

Verified rollback point: `45eed23 Add v95 server interoperability and field state`.

At this baseline:

- [x] v95 handshake, framing, encryption, evolving IV state, fragmentation, and coalescing are implemented in independent C++20 code.
- [x] Login, world/channel selection, roster decoding, PIC submission, channel migration, and initial `SetField` work against the local Otono server.
- [x] Server map, portal, character appearance, level, HP/MP, and experience seed the field presentation.
- [x] The channel socket is polled without blocking rendering and answers keepalive requests.
- [x] Standalone sends initial movement paths containing the server field key.
- [x] NPC, unbuffed remote-user, empty-temporary-stat mob, and item-drop snapshots have initial decoding/rendering paths.
- [x] Synthetic codec fixtures contain no live authentication or session material.
- [x] The complete Standalone Debug suite passes 62/62 tests.

Pending human baseline checks:

- [ ] Hold Left/Right and jump with NelBot; confirm movement, facing, landing, and connection stability.
- [ ] Observe Standalone from a second client and confirm its final position, stance, and facing agree.
- [ ] Confirm server-owned NPCs appear once, without the static map-life list being duplicated.

## Phase 1 — Protocol hardening

**Goal:** Make every currently supported field packet deterministic, testable, and safe to reject.

- [x] Extract field-state packet decoding from `V95Gateway.cpp` into a small testable component without changing Gateway behavior.
- [x] Add sanitized fixtures for remote-user enter/leave/move (179, 180, 210).
- [x] Add sanitized fixtures for mob enter/leave/controller/move (284–287).
- [x] Add sanitized fixtures for NPC enter/leave/controller/move (311–314).
- [x] Add sanitized fixtures for drop enter/leave (322, 324).
- [x] Test signed coordinates, object replacement, final movement state, footholds, action/facing, malformed lengths, truncation, and unsupported flags.
- [x] Record unknown opcodes and bounded packet metadata without logging plaintext credentials or session material.
- [x] Replace compressed one-line protocol code with maintainable readers, named packet constants, and narrow decoder functions.
- [x] Split the server-backed field loop out of `main.cpp`; production entry now requires a server session and the offline path is test-harness-only.

**Completion gate:** Every supported opcode has a deterministic fixture; malformed or unknown packets cannot corrupt channel state; the complete CTest suite passes.

## Phase 2 — Authoritative movement and field transitions

**Goal:** Travel through server-owned fields without treating local simulation as authority.

- [x] Verify outgoing movement through a second client or a sanitized server-boundary fixture.
- [x] Separate local movement prediction from authoritative server state.
- [x] Add reconciliation for local `UserTeleport`, forced `SetField` movement, death/revive, and server warps; combat knockback is applied through authoritative movement/field events.
- [x] Trace and document the portal request packet and its validation rules.
- [x] Send portal requests only for installed WZ portal nodes within valid interaction range.
- [x] Decode subsequent non-migration `SetField` variants used for portal transitions, scripted warps, death, and respawn.
- [x] Atomically replace map renderer, collision data, camera bounds, NPCs, mobs, drops, music, and field-specific state on a decoded destination present in installed WZ data.
- [x] Ignore local SQLite position/progress as authority in server-backed mode.
- [x] Reject missing/uninstalled destinations without replacing the current valid field or simulation state.

**Completion gate:** A character can move, cross a portal in both directions, relog, and return to the server-saved map without duplicated objects or a disconnected channel.

## Phase 3 — Server-owned character data and UI

**Goal:** Drive existing Standalone windows from live server state.

- [x] Decode local temporary-stat set/reset masks, option records, special tails, and two-state records.
- [x] Decode server `StatChanged` updates for HP/MP, EXP, level, and job.
- [x] Decode server meso updates from `StatChanged`.
- [x] Decode equipment and inventory initialization and incremental changes.
- [x] Decode skills, cooldowns, key mappings, macros, and quickslots.
- [x] Decode quest records and Quest Helper state.
- [x] Bind Equipment, Inventory, Stats, Skills, Quest Log, HUD, and overlays to server-backed view models.
- [x] Restrict local SQLite to client preferences in production; server-backed character data is never sourced from it.
- [x] Ensure server-backed character data is never written to the local save as authoritative state.

**Completion gate:** All five core windows and the HUD match server state, update after one real change, and still match after relogging.

## Phase 4 — NPC interaction and quests

**Goal:** Complete ordinary non-combat progression using server scripts.

- [x] Trace and emit `UserSelectNpc`, load server-spawned NPC sprites, support pointer targeting, and bind ordinary server dialogue responses to the field UI.
- [x] Decode server dialogue variants needed by the tutorial: say, next/previous, yes/no, menu, text, number, and selection.
- [x] Handle stale, duplicate, invalid, and cancelled script responses with active-dialog type validation and one-shot consumption.
- [x] Decode quest availability, acceptance, progress, completion, and reward feedback.
- [x] Handle inventory, meso, EXP, and authoritative `SetField` warp results produced by scripts.
- [x] Complete one original tutorial quest and retain its server-persisted result after relogging.
- [x] Traverse the tutorial route to South Perry using authoritative portals and scripts.

**Completion gate:** A disposable character completes one server quest, receives its reward, reaches South Perry, relogs, and retains the result.

## Phase 5 — Combat, mobs, and loot

**Goal:** Fight one server-owned monster through the real protocol.

- [x] Decode the full mob temporary-stat mask and controller lifecycle using sanitized fixtures.
- [x] Implement controller acknowledgements and required movement responses.
- [x] Trace and send one basic melee attack request (one-target probe; authoritative result validation remains open).
- [ ] Decode remote/local attack, hit, damage, knockback, death, and respawn results.
- [ ] Add one skill request with authoritative MP and cooldown handling.
- [ ] Decode mob defeat, respawn, and drop creation.
- [x] Decode mob damage/HP indicator responses when present.
- [ ] Render meso drops using installed assets.
- [x] Emit the validated `DropPickUpRequest` packet for an in-range decoded drop.
- [ ] Decode inventory, meso, EXP, and level-up results after combat.
- [ ] Verify that repeated or out-of-range attack/pickup requests do not duplicate rewards.

**Completion gate:** A character defeats one red snail, takes or avoids server-authoritative damage, earns EXP, picks up an item and mesos once, relogs, and retains the result.

## Phase 6 — Multiplayer and social correctness

**Goal:** Behave correctly in a populated field.

- [ ] Decode remote users with all relevant temporary statuses, pets, mounts, chairs, and effects.
- [ ] Support local and remote chat plus system notices.
- [ ] Decode friend, party, guild, and messenger state needed for normal play.
- [ ] Render remote attacks, damage, movement, emotes, and avatar changes.
- [ ] Cleanly remove users and controlled objects on map change, disconnect, and timeout.
- [ ] Handle duplicate login, reconnect, stale migration tickets, and channel disconnect feedback.
- [ ] Verify two clients entering, moving, chatting, fighting, leaving, and reconnecting without duplicated state.

**Completion gate:** Two clients share a field and consistently observe each other's lifecycle and supported actions across disconnect/reconnect.

## Phase 7 — Compatibility, diagnostics, and packaging

**Goal:** Deliver the OS-agnostic client and make server differences diagnosable.

- [ ] Move version-specific opcodes and packet layouts behind a versioned protocol profile.
- [ ] Add configurable server profiles without embedding credentials or private assets.
- [ ] Add bounded, sanitized connection diagnostics and an opt-in fixture-capture workflow at the decrypted protocol boundary.
- [ ] Test Windows and at least one of Linux/macOS against the same server.
- [ ] Eliminate remaining platform-specific assumptions from shared and client production code.
- [ ] Document asset placement, server address configuration, firewall requirements, launch steps, and known server-specific behavior.
- [ ] Package binaries/configuration without WZ archives, save databases, logs, credentials, or captured sessions.

**Completion gate:** The same source builds on Windows, Linux, and macOS; at least two supported operating systems connect to Otono; a clean installation can be configured without modifying source.

## Playable-client milestone

The first major Roadmap 2.0 release is reached when NelBot—or a disposable equivalent—can:

1. log in and enter the server-owned field;
2. move and cross a portal;
3. talk to an NPC and complete a quest;
4. defeat a red snail;
5. gain EXP and pick up a drop;
6. relog and retain all server-owned results.

## Model routing

Models may assist only within the same clean-room and verification rules. A faster model does not receive permission to widen scope, guess packet layouts, edit protected UI, commit, or touch the Java server repository.

### Qwen 3.5 9B at approximately 20 tokens/second

Use for narrow tasks with objective tests:

- extracting an already-understood decoder into a testable class;
- adding synthetic fixtures for documented packet layouts;
- mechanical refactors with no behavior change;
- focused CTest additions;
- documentation and failed-test summaries;
- archive-path inventories after exact paths are supplied.

Require a clean worktree, an explicit file allowlist, no commits, focused tests, then the complete suite. Do not assign new protocol discovery, live credential flows, movement reconciliation, portal transitions, combat, or large `main.cpp` changes.

### DeepSeek V4.1 Flash

Use for medium-complexity, reviewable work after the packet specification is known:

- reviewing/refining Qwen changes against the written specification;
- implementing a named decoder from an exact byte layout plus fixtures;
- decomposing the server-backed field loop behind an existing interface;
- building server-backed view models for an already-decoded packet family;
- cross-checking C++ and Java-oracle fixtures;
- analyzing a bounded test failure and proposing a minimal patch.

Give it one vertical slice at a time. Require it to identify every assumption before editing, preserve explicit deterministic harnesses while removing production local authority, avoid Java production edits, avoid protected UI, run all required tests, and stop when evidence is missing. Review its diff before combining it with live protocol work.

### Primary-agent work

Reserve these tasks for the strongest live-tooling and reasoning path:

- discovering new packet layouts and server validation boundaries;
- live Windows client/server observation;
- portal and `SetField` transitions;
- temporary-stat masks and state reconciliation;
- NPC scripting, combat, controller acknowledgements, and pickups;
- authentication/migration changes;
- cross-platform networking failures;
- final integration, live verification, and commits.

## Required handoff format

Every delegated task must report:

- baseline commit and initial `git status`;
- files inspected and changed;
- protocol evidence used;
- assumptions and unsupported cases;
- focused and complete test results;
- live verification performed or explicitly not performed;
- final `git diff --check` and `git status --short`;
- no commit unless the user explicitly requested one.
