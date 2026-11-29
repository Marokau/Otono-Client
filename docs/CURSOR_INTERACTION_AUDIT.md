# Cursor Interaction Mapping Audit

Verified 2026-11-25 without changing the protected entry-screen cursor contract.

## Mapping

| Target or action | Cursor result |
|---|---|
| Text field or plain list/world tile | `Basic.img/Cursor/0/0` |
| Active button, opened-world logo, NPC sprite, or interactive pop-up chrome | Timed `Cursor/1` |
| Left button held, including menu press and window drag | `Cursor/12/0` |
| Released over an interactive target | Timed `Cursor/1` restarts |
| Released elsewhere | `Cursor/0/0` |
| Held gameplay object | Timed `Cursor/5`; fixture-only pending a real object interaction |

Overlays, inspection panels, and pop-up bounds suppress NPC hover behind them. A pop-up title drag keeps the push pose because the left button remains down; release resolves from the target currently below the pointer.

## Automated evidence

- `audited_menus_double_click` and `audited_menus_move_button` replay the protected entry routes.
- `cursor_interactions` validates exact archive pixels, origins, state transitions, delay boundaries, and loops.
- Native press captures cover login, world selection, and channel selection.
- Native field captures cover idle, NPC hover, push, release, and a staged carry pose.
- All captures render through the production `FieldCursor`; no test-only cursor artwork exists.

The staged carry capture proves the archive sequence but does not claim a gameplay object can yet be dragged.
