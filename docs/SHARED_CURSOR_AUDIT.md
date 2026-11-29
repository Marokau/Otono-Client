# Shared Custom Cursor Audit

Verified 2026-11-25 against the installed `assets/UI.wz` archive.

## Shared implementation

`FieldCursor` is the sole custom cursor renderer. It loads the archived `Basic.img/Cursor` canvases once and is passed into the complete entry flow before the same instance is used in the field. The operating-system cursor is hidden for normal play and restored on shutdown.

The cursor is drawn after screen content, so it remains visible above login, world/channel selection, character selection and creation, transition screens, the field, overlays, and pop-up windows. Each frame uses its own archived origin as the pointer hotspot.

## Capture evidence

The graphics suite exports fresh 800x600 captures for:

- `title_live_800.png`
- `world_select_live_800.png`
- `channel_select_live_800.png`
- `char_select_live_800.png`
- `char_create_live_800.png`
- `entering_live_800.png`
- `cursor_live_800.png`
- `cursor_hover_live_800.png`

The entry captures exercise the protected layouts and cursor placement. The two field captures exercise empty terrain and a production NPC sprite target. `cursor_interactions` independently compares the shared renderer with the source archive pixels, origins, and delays.

## Scope

This milestone does not change the protected login, world/channel, character, or cursor behavior. Subjective pointer alignment remains on the cumulative human checklist.
