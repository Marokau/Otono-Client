# NPC Dialogue Audit

Verified 2026-11-25 at 800x600.

## Archive and client behavior

- NPC placement comes from each map's `life` nodes with `type == "n"`.
- Animated stand frames and their origins/delays come from `Npc.wz`; display names and roles come from `String.wz/Npc.img`.
- The dialogue frame uses `UI.wz/UIWindow.img/UtilDlgEx/t`, `c`, and `s`.
- Next, Yes, and No use their archived normal, mouse-over, and pressed canvases.
- Text, yes/no choices, and selectable menu rows come from server `DialoguePrompt` messages.

Double-clicking an NPC sprite starts `scripts/npc/<id>.lua` when present. The original local demonstration script `scripts/npc/1000.lua` is the fallback test conversation while archive NPC-specific scripts are authored. A session starts only if the same NPC is within the server-side 72-unit interaction range. Movement and other field actions are blocked while a prompt is open.

Escape publishes a cancelled reply and ends the server session. A zone transition cancels and destroys any active conversation before rebuilding field NPC data, preventing a prompt from leaking into another map.

## Verification

- The bridge test covers accept, decline, cancel, stale and duplicate replies, clean completion, and script failure.
- Existing field smoke coverage proves nearby versus distant NPC range and both marker/sprite targeting.
- `npc_dialogue_capture` loads every required dialogue texture and exports `build/screenshots/npc_dialogue_live_800.png`.
- The capture was inspected for complete chrome, readable text, and visible Yes/No controls.

Mouse feel and button feedback remain listed for the final human audit.
