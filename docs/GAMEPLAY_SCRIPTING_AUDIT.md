# Gameplay Scripting Bridge Audit

Verified 2026-11-25 with Lua 5.4 and sol2 3.3.1.

## Authority and lifecycle

`GameplayScript` owns a fresh Lua state and coroutine for one server-side conversation. The character ID and mutable `ScriptCharacter` never come from a client reply. Dialogue requests cross `ITransport` as `DialoguePrompt` records containing a server session ID and monotonically increasing sequence ID.

A reply resumes Lua only when both IDs match the pending prompt. Stale, duplicate, and foreign-session replies are discarded. Lua errors end only that session and expose a diagnostic; an instruction-count hook stops runaway scripts. The server configuration loader remains separate and does not expose gameplay bindings.

## Bindings

- `say`, `askYesNo`, and `askMenu` yield the coroutine and publish a prompt.
- `giveItem` and `hasItem` validate signed quantities and prevent underflow or overflow.
- `gainExp` and `gainMeso` reject invalid arithmetic.
- `warp` records a requested archive image for later world validation.
- `spawnMob` records an authoritative spawn request.
- `getQuestState` and `setQuestState` read and mutate server-owned quest state.

## Automated evidence

`gameplay_script_headless` runs `scripts/npc/1000.lua` over the production in-memory transport. It checks:

- opening `say`, valid acknowledgement, and the next prompt;
- a stale reply and a duplicate reply without advancement;
- accepted yes/no and a two-option menu;
- item grant and lookup, EXP and meso gains, warp, mob spawn, and quest-state round trip;
- clean completion; and
- containment and diagnostic propagation for a controlled script error.

The next milestone connects an archived field NPC and the client dialogue window to this bridge.
