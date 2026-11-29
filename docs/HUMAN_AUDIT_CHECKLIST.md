# Final Human Audit Checklist

This checklist accumulates the subjective or hardware-dependent checks that remain after automated implementation. It is safe to defer until returning to the development computer.

## Tutorial traversal audit — 2026-11-28

- [x] Heena's reward item arrived in the server-backed inventory.
- [ ] Quest Helper and Quest Log show archive quest names and useful objective/progress text instead of only `Quest ####`.
- [ ] NPCs show the installed new/available, in-progress, and turn-in quest indicators above their sprites.
- [ ] Inventory icons and hover details identify installed items by name and description; Roger's apple must be recognizable.
- [ ] Double-clicking or using a configured consumable sends the server-authoritative item-use request and reflects the resulting HP/inventory changes.
- [ ] Installed animated portal sprites render at portal locations so exits remain discoverable without prior map knowledge.
- [ ] Up activates a nearby portal as in the reference client; Enter may remain only as a configurable alternate.
- [ ] The configured Attack key produces an attack animation/request and visible or diagnostic server feedback.
- [ ] Reproduce and repair the crash at the portal beside Todd before continuing tutorial traversal.
- [x] Roger and his field loaded with the server-backed character at 25/50 HP and the received inventory item visible. Human-audited screenshot supplied 2026-11-28.

### Reference recording findings — 2026-11-28 21:44

The supplied 49-second reference recording confirms the intended client presentation independently of server state:

- Quest Helper is 180 px wide and lists a concise quest title followed by short progress such as `0/1`; it never renders the full archive description across the field.
- NPC quest indicators use the complete animated `UIWindow.img/QuestIcon/0..2` canvases, not `Quest/icon0..2` embedded in a generic chat balloon.
- Quest dialogue retains the animated NPC portrait in the left pane, server text and clickable available/turn-in quest links in the right pane, and archived Next/End Chat controls.
- Quest acceptance/completion has explicit feedback, and map entry displays the field-name effect.
- Item Inventory uses archived category tabs, native fixed slots, lower-corner quantities, mesos and scroll controls; 32x32 item canvases are centered in their slots.
- Roger's Apple updates Quest Helper progress after use. Level-up opens the authentic Stats/Skills presentation with remaining SP and beginner skills.
- Animated portal canvases remain visible continuously at transfer locations.
- Standalone still requires human verification of the corrected Quest Helper, item centering, quest indicators and reactor attack request. Shop decoding/window, full inventory tabs, reward/level-up effects, Stats/Skills fidelity and NPC path presentation remain implementation work.

## World entry and traversal

- Hold Left and Right across a long field. Judge camera damping and confirm it stops cleanly at both map edges.
- Turn in both directions and confirm the layered character changes facing without a visible foot-position jump.
- Confirm the field track is the expected music by ear. Jump once and use a portal once; confirm the effect timing and relative volume.
- Walk up and down a slope, jump between platforms, climb and leave a ladder from both ends, and use Down + Jump on an eligible platform.
- Try Down + Jump on a protected platform if a suitable map is known; it should remain grounded while a normal jump still works.
- Cleanly exit after moving, relaunch, and confirm the same character resumes in the saved field and position.

## Server configuration

- With a disposable save, change one visible starting value in `config.lua`, create a character, and confirm the roster/HUD reflects it.
- EXP, meso, and drop-rate effects cannot be judged until their later reward systems are implemented.

## Status HUD

- Confirm name, job, level, HP, MP, EXP, and all eight quickslot cells are legible at the normal 800×600 window size.
- Once later gameplay can change vitals or EXP, watch the corresponding bar update without affecting the other two.
- Quickslot assignment and contents belong to the next milestone and are not part of this sign-off yet.

## Keybindings

- Open Key Settings, rebind Jump and one movement direction, press OK, and use both new keys.
- Restart and confirm the new bindings still work. Select a second character and confirm its mappings remain independent.
- Reopen the board, make a change, press Cancel, and confirm it was discarded.
- Press Default, confirm the complete default action map is shown, then choose whether to Apply or Cancel.
- Assign one skill ID and one item ID to free keys. Their eventual gameplay activation depends on later skill/item systems.

## Minimap and Quest Helper

- Toggle the minimap with its configured key, move around, and confirm the yellow player marker follows in the expected direction.
- Verify visible NPC and portal icons correspond to field entities. Mobs are intentionally not shown because this archive marker set has no mob icon.
- Toggle the Quest Helper independently and confirm it moves to the top-right position when the minimap is hidden.
- Click over both overlays and confirm the click does not activate an NPC behind them.
- After Phase 4 quest work, track a quest and confirm objectives update from live quest state.

## Equipment, Inventory, Stats, Skills, and Quest Log

- Open all five windows together. Click each partially visible title bar and confirm it moves to the front.
- Drag every window toward all four viewport edges and confirm it remains reachable and fully on-screen.
- Press and hold a close button, move away, and release; the window should remain open. Click and release on it to close, then reopen with its configured key.
- Confirm Equipment reflects the selected character’s starter gear and Inventory reflects saved item stacks. Scroll an inventory containing more than 24 stacks.
- Confirm Stats displays the selected name and live level, HP, MP, and EXP values.
- Skills and Quest Log should show their empty states until the later skill and quest systems populate them.

## In-field cursor

- Move the pointer around empty field space and confirm the tip stays exactly under the system pointer location without a visible jump.
- Move over the visible body of an NPC, including near its sprite edges, and confirm the archived hover animation begins and repeats while the NPC remains targeted.
- Press and hold over a pop-up window title bar, drag it, and release. Confirm the held push pose appears immediately and the correct idle or hover pose returns on release.
- The held-object carry animation is fixture-only until a later gameplay system supplies a real draggable world object.
- During one continuous launch, compare the pointer on login, world/channel selection, character selection/creation, and the field. Confirm it never falls back to the operating-system cursor or disappears behind a panel.

## NPC dialogue

- Stand near an NPC and double-click its visible sprite. Confirm the dialogue panel opens, text is readable, and movement is blocked until it closes.
- Exercise Yes, No, a menu row, Next, and Escape. Confirm hover/press feedback and that each response advances only once.
- Try the same NPC from outside interaction range; inspection may still occur, but dialogue must not open.
- Open dialogue and then use a scripted map transition when available; confirm the old prompt does not survive in the destination field.

## Declarative quest

- With quest 1008 completed on a disposable character, talk to NPC 10000, accept quest 1020, return to the same NPC, and turn it in.
- Confirm the archive dialogue wraps cleanly and the formatting markers are not displayed literally.
- Open Inventory and confirm item 3010000 appears only once. Relaunch the same character and verify both the completed quest state and item remain.
- Repeat with a second character and confirm its quest and inventory remain independent.

## Portals and zone streaming

- Travel through a portal, confirm the destination and arrival portal, then return through a bidirectional pair.
- Repeat both directions several times and confirm NPCs and mobs are not duplicated and old field artwork does not remain.
- Exit in the destination field, relaunch the same character, and confirm its field and position resume correctly.
- Walk to a portal whose destination is unavailable if one is identified; the character should remain safely in the source field.

## Combat and loot

- Use the configured Attack, Combat Skill, and Pickup keys. Confirm ordinary attacks only hit in front, the skill consumes MP, and mobs visibly enter `hit1`, knock back, and use `die1` on defeat.
- Let a mob reduce HP to zero. Confirm controls pause, then the character returns to the field spawn with full HP and MP after roughly two seconds.
- Configure one disposable `mob_drops` row, defeat that species, confirm the item follows the short parabolic drop motion, and verify it can be picked up only once.
- Gain a level, open Equipment and Skills, and confirm the weapon-upgrade and Combat Skill levels advance. Exit, relaunch the same character, and confirm HP/MP/EXP/level and both ranks persist.
- Judge attack timing, contact timing, and visible feedback at 800×600. Current class-specific effects and formulas are intentionally outside this first combat slice.

## Family LAN

- On the host device, bind `SocketServer` to the intended LAN interface (or `0.0.0.0`) and allow the selected TCP port through the local firewall only for the private network.
- Connect from a second Windows, Linux, or macOS device. Verify both actors can send actions and receive their own player, zone, mob, drop, and dialogue state without crossing sessions.
- Disconnect the second device during play, confirm its server session is removed, then reconnect it. Confirm the first actor remains responsive throughout.
- Give the two actors different saved progress, close both, and reopen their characters. Confirm each retains only its own location, vitals, inventory, quests, upgrade, and skill level.

## Server-backed v95 client

- Create and enter a disposable Explorer. Confirm the brief `goAdventure` staging field (`map 0`) automatically completes the server-whitelisted transfer to Mushroom Town (`map 10000`) instead of leaving the character on a scenery-free field.
- [x] Confirm Heena is visibly rendered where her minimap marker appears and hovering her sprite produces the archived clickable cursor. Human-audited 2026-11-28.
- [x] Click or double-click Heena’s tutorial target from the initial spawn and confirm her quest-opening dialogue appears. Human-audited 2026-11-28.
- [x] On a disposable character without quest 1000, accept Heena's opening prompt and confirm quest 1000 becomes active in F4. Human-audited with Maranui 2026-11-28. Quest prompts use the reference-verified `UIWindow.img/UtilDlgEx/BtQYes` and `BtQNo` Accept/Decline sprites; ordinary questions retain Yes/No.
- Re-enter Maranui and confirm Mushroom Town's archived map artwork appears together with its BGM, footholds, and NPCs. This checks the repaired authoritative-map/renderer synchronization after the map-0 staging transfer.
- With quest 1000 active and quest 1031 completed, interact with destination NPC template 2100 again. Quest 1000 has no completion dialogue in the installed archive, so Standalone submits completion directly; confirm it disappears from F4 because its server record advances from active to completed. Verify any authoritative reward/stat changes appear and a repeated interaction cannot grant them twice.
- [x] Confirm quest 1031 remains server-completed after talking to destination NPC 2100. Verified read-only from Maranui's live server record as state 2 on 2026-11-28; F4 lists active quests only, so completed records disappear from that window by design.
- Press F9 in Mushroom Town to toggle the collision diagnostic. Green segments are traversable footholds and red segments are vertical collision walls. Capture where Maranui becomes blocked on the route from Heena (x=130, y=293) to destination NPC 2100 (x=833, y=125).
- Press K, choose Default, then Apply if this server profile previously saved Space as Jump. Confirm Jump is now Alt, matching the installed tutorial prompt, and use Alt plus the surrounding footholds to climb over the archived cliff at x=726 rather than attempting to walk through its red wall.
- Open F4 and a dialogue, then press Escape in each case. Escape must close only the top active window or dialogue and must never exit Otono. With nothing open, Escape must leave the client running.
- Relog after completing and confirm quest 1000 remains completed. Continue the tutorial route and record the first missing or incorrect prompt, reward, or warp; these live server outcomes remain the Phase 4 acceptance gate.
- After the 2026-11-28 authoritative-script repair, use `bot4` (already carrying quest 1000) to reach destination NPC 2100. Confirm the server supplies every dialogue page and the final completion choice, then verify the Quest Helper briefly reports success and F4 removes the completed record. Computer Use reached the field but cannot hold movement keys long enough to climb to NPC 2100, so this final traversal remains a human check.
- Enter NelBot through the configured v95 server, hold Left/Right, jump, turn, and stop. Confirm the channel stays connected and the server HUD values remain authoritative.
- Use the portal key while standing near a visible portal. Confirm the request does not trigger from a distance and that a valid portal produces a server-authoritative field transition.
- After a transition, confirm the old map artwork and NPC/mob/drop objects are gone, the arrival portal is correct, and relogging resumes in the server-saved field.
- If another client is available, watch Standalone move and enter/leave the field. Confirm remote position, stance, facing, NPCs, mobs, and drops are not duplicated.
- Open Equipment (F1), Inventory (I), Stats (F2), Skills (F3), and Quest Log (F4). Confirm NelBot's equipped/bag items, job/mesos/vitals, learned skills/cooldowns, and active quests agree with the reference client.
- Toggle the Quest Helper with Q and confirm its active quest IDs/progress agree with Quest Log. Toggle the minimap independently with M.
- Make one reversible inventory quantity change and one quest-progress change through the server. Confirm both windows update immediately, then relog and confirm the same server-owned state returns.
- Confirm server function keys, macros, and all eight quickslots decode without disconnecting. Their native key-board presentation remains a separate visual audit from the five core windows.
- Press K in server-backed play, rebind Jump and one movement key, Apply, and confirm both controls change immediately. Relaunch Standalone and confirm the client-only bindings persist without changing server character data; reopen, make a change, Cancel, and confirm it is discarded.
- Confirm none of these server-backed changes appear in an offline character after returning to offline mode; local SQLite must not become authority for the server character.
- Using only a disposable server character, press Delete, verify short PIC/Cancel/final-warning Cancel preserve the roster, verify an incorrect six-character PIC shows the reference error, then enter the correct PIC and confirm only that character disappears and the nearest survivor is selected.
- Press Create and create one disposable character through each family branch as slots permit. Confirm the selected gender/appearance returns in the server roster, the new character enters its family starting map, and relogging retains it. Delete test characters before testing another branch; never delete established characters.
# Headless authoritative verification (2026-11-28)

- Quest 1001 completed through `UserQuestRequest` with the v95 no-choice reward index (`-1`); a fresh login returned quest state `2` and no longer contained the consumed mirror item `4031003`.
- Installed non-script portals were followed from map 20000 through 30000, 40000, 50000, 1000000, 1010000, and 1020000 to Southperry (2000000). Every hop returned an authoritative `SetField`, and a fresh roster login retained map 2000000.
- Human audit still needed: visual quest-complete feedback, portal animation/sound, and ordinary keyboard traversal through the same route.
