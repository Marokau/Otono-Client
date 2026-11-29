# Status HUD Audit

Completed 2026-11-25 for the first Phase 3 milestone.

The production HUD loads these runtime assets from the user-supplied `UI.wz/StatusBar.img`:

- `base/backgrnd` for the bottom frame;
- `gauge/gray`, `gauge/bar`, and `gauge/graduation` for HP, MP, and EXP;
- `number/0` through `number/9` for the level value;
- `base/quickSlot` for the eight-slot grid.

The HUD is drawn in screen space after the field camera. Character name, job, and live `PlayerVitals` values are bound on every frame. Gauge fractions clamp to 0–100%, guard zero maximums, and use the corresponding source region of the archived three-color bar. Quickslot contents and assignment are intentionally deferred to the keybinding milestone.

Verification includes widget texture validation plus three captures: `hud.png` for partial values, `hud_empty_live_800.png` for all-zero current values, and `hud_full_live_800.png` for all-full values. The native 800×600 captures were visually inspected for alignment, legibility, correct numeric values, and empty/full bar endpoints. All 39 Debug CTests passed.
