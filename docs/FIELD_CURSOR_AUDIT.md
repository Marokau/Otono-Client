# In-Field Cursor Audit

Verified 2026-11-25 against the installed v95 archive and the current 800x600 field renderer.

## Runtime assets

All cursor pixels, frame timing, and hotspots are loaded at runtime from `assets/UI.wz`, image `Basic.img`:

| Interaction | Archive nodes | Runtime behavior |
|---|---|---|
| Empty field | `Cursor/0/0` | Static ordinary pointer. |
| NPC hover | `Cursor/1/0`, `Cursor/1/1` | Repeating animation using each node's positive `delay`. |
| Held press | `Cursor/12/0` | Static push pose while the left button is down. |
| Held world object | `Cursor/5/0` through `Cursor/5/3` | Repeating archive-timed carry animation; currently fixture-only. |

Every frame is positioned as `pointer - origin`, using its own archived `origin` vector. Missing canvases, origins, or required animation delays fail construction instead of substituting artwork.

## Field targeting and transitions

- Empty field space uses the ordinary pointer.
- The hover animation activates only when the pointer targets an NPC marker or the current animated NPC sprite bounds.
- Minimap, Quest Helper, inspection panels, and pop-up windows prevent NPC targeting behind their bounds.
- Pressing the left button selects the push pose. Releasing immediately resolves the pose again from the current hover target.
- The system pointer is hidden during normal entry and field play, then restored during shutdown.

## Automated evidence

- `cursor_interactions` compares the production state machine pixel-for-pixel with archive frames. It checks the idle frame, both NPC-hover frames and their timing boundary, held push, release back to hover or idle, all four carry frames, looping, and each frame's archived origin.
- `field_cursor_idle_capture` exports `build/screenshots/cursor_live_800.png` over empty field space.
- `field_cursor_npc_hover_capture` finds a visible NPC through the production sprite hit test and exports `build/screenshots/cursor_hover_live_800.png` at that target.
- The field smoke path separately verifies that both the marker-centered and sprite-bounds NPC targets can be selected.

## Deferred human checks

Pointer feel, exact edge targeting on an animated NPC, and drag/release behavior are listed in `docs/HUMAN_AUDIT_CHECKLIST.md`. A live carry interaction is deferred until gameplay supplies a draggable world object; the archive animation itself is verified by the fixture.
