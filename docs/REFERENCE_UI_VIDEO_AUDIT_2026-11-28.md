# Reference UI video audit — 2026-11-28

Reference: `D:/Otono/video/Screen Recording 2026-11-28 094722.mp4`

This audit records observed client behavior only. Server-owned quest and character state are identified separately where relevant. Timestamps are approximate because the recording was inspected through the local media player.

## Character selection and creation

- **00:00–00:10 — Character selection PIC:** a centered `Soft Keyboard` modal overlays the character-selection scene. It contains a masked input row, shuffled numeric keypad, left/right correction keys, and native OK/Cancel controls. The scene remains visible and interactive state outside the modal is blocked. This differs materially from Standalone's current simplified PIC presentation.
- **00:10–00:30 — Explorer creation:** name entry and character settings use separate hanging wooden panels. The settings panel lists Face, Hair Style, Hair Color, Skin Color, Top, Bottom, Shoes, Weapon, and Gender with paired arrow controls. The character preview remains on its platform and the instruction panel remains at left.
- **00:30–00:40 — Entry:** character selection returns to the same native scene and PIC modal before a full-screen Explorer introduction cinematic. The cinematic is client presentation; migration and character state remain server-owned.

## Field viewport and camera

- **00:40 onward:** the in-field render area expands to the available window instead of preserving an 800×600 gameplay camera. Map art is not proportionally stretched; a larger window reveals more world around the same player/camera target.
- Minimap stays anchored at the upper-left, Quest Helper below it, and the status/menu/quickslot system spans the bottom edge. World-space NPCs, portals, tutorial arrows, and map layers remain under those screen-space systems.
- Camera bounds still respect installed map geometry. At wide resolutions the client reveals more of a small field and uses the map/background presentation at its edges rather than zooming the world to fill the window.
- Mushroom Town's archived footholds visually follow its cliffs and platforms. The tall x=726 wall is the visible central cliff; traversal proceeds over the surrounding platforms/ladder rather than through it.

## Missing field UI systems

- Native bottom StatusBar with level/job/name, HP/MP/EXP gauges and values.
- Menu strip and system/channel controls.
- Quickslot/key display at bottom-right.
- Native minimap title, map image, markers, and controls.
- Quest Helper collapsed/expanded presentation and messages.
- Tutorial direction prompts anchored in world space.
- Tutorial information panels, including the centered minimap explanation.
- NPC quest lightbulbs, click labels, ambient speech bubbles, and quest-state icons.
- Portal animation and tutorial portal prompt.
- Reward/status ticker such as `You have gained experience (+5)`.
- Full native Keyboard Settings window with keyboard layout, assigned actions, bottom item slots, Default/Clear All/Change Quick Slots, OK, and Cancel.

## Dialogue behavior

- **About 00:50:** ordinary scripted dialogue is a centered blue/white portrait panel, not the current bottom `UtilDlgEx` strip. It has an NPC portrait and name plate on the left, formatted text on the right, `END CHAT` at lower-left, and context-dependent Next/Previous/OK controls at lower-right.
- **About 01:10:** initial Heena interaction shows an ordinary dialogue page with an `AVAILABLE QUESTS` section and a clickable `Heena and Sera` quest row. The client does not jump directly from clicking Heena to the quest acceptance page.
- **About 01:20:** quest acceptance is a related stacked quest-dialogue panel with explicit **ACCEPT** and **DECLINE** controls. These are distinct from ordinary Yes/No and from the Login `Agree`/`Cancel` controls currently used by Standalone.
- **About 01:40:** Sera completion dialogue uses the same portrait system with Previous/OK-style navigation. Authoritative quest completion produces reward feedback in the status ticker and updates EXP.
- Dialogue controls depend on message/page state: ordinary Next/Previous, final OK, End Chat, menus/quest rows, and quest-specific Accept/Decline are separate behaviors and visual states.

## Tutorial route result

- Quest icons change over Heena and Sera as quest state changes.
- The character reaches Sera using the field's platforms and ladder, completes the interaction, gains 5 EXP, and uses the right-side portal.
- The destination is Snail Park (`map 20000`), which loads with its own minimap/title, NPC Roger, portal, map layers, and the same screen-space HUD.

## Implementation order derived from the recording

1. Make gameplay viewport/camera resolution-independent while preserving native world scale and fixed screen-space anchors.
2. Replace the simplified gameplay HUD/overlays with runtime-loaded native StatusBar, minimap, Quest Helper, quickslot, and menu assets.
3. Replace current dialogue rendering with the portrait-based native dialogue/quest window family and state-specific controls.
4. Add NPC quest indicators, click labels, speech bubbles, tutorial overlays, portal prompts, and reward ticker.
5. Reconcile the full Keyboard Settings window against the recording.
6. Re-audit character-select PIC and creation panels against their earlier dedicated reference recordings without changing the already-verified server roster/PIC semantics.

## Additional still-reference findings

- The in-world minimap is anchored at the upper-left. Quest Helper is stacked below it with a 30 px gap.
- NPC names use yellow text with a black offset shadow.
- The bottom HUD is the native 1024 x 85 `StatusBar2.img/mainBar` assembly. At wider field resolutions it remains at native size rather than stretching across the viewport.
- The native Stat, Quest, Inventory, Equipment, Skill, and Key Set controls route to the existing server-backed windows and key-binding editor. The Character button currently routes to the equipment/character view; Cash Shop, Trade, Menu, System, and Channel remain presentation-only until their server/client flows are implemented.
- Quest indicator artwork exists under `UIWindow.img/QuestIcon`, but the state-to-index mapping remains unverified. Do not bind those frames to server quest records until the mapping is observed.

## Still requiring human verification

- Exact pixel offsets and scale behavior at window sizes other than the recorded wide viewport.
- Complete keyboard-window interaction semantics beyond the controls exercised in the recording.
- Dialogue variants not exercised in this route, including text, number, and selection entry.
- PIC error and deletion warning sequencing remain governed by the earlier dedicated character-selection audit.
