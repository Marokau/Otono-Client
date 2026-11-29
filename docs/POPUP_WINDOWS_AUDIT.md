# Pop-Up Windows Audit

Completed 2026-11-25 for the fourth Phase 3 milestone.

`PopupWindows` uses one shared `WzWindow` model for position, Canvas origin, bounds, close hitbox, focus, dragging, and z-order. One shared `SlotGrid` renders equipment and inventory cells. Runtime frames come from:

- `UI.wz/UIWindow2.img/Equip/character/backgrnd`;
- `UIWindow2.img/Item/backgrnd`;
- `UIWindow2.img/Stat/main/backgrnd`;
- `UIWindow2.img/Skill/main/backgrnd`;
- `UIWindow2.img/Quest/list/backgrnd`;
- `UI.wz/Basic.img/BtClose/*` for close states;
- `UI.wz/StatusBar.img/base/box` for slot cells.

The initial layout is an in-bounds cascade sized for the production 800×600 viewport. Windows can coexist, overlap, take focus on click, drag by their title region, clamp to the viewport, and close only after a complete press/release over the close button. Their configured hotkeys toggle each independently.

Equipment displays the selected character’s saved starter equipment. Inventory refreshes from SQLite when opened, supports more than one 24-slot page, and scrolls by rows. Stats uses live character vitals. Skills and Quest Log deliberately show empty states until their later gameplay systems supply records.

Automated verification opens all five windows, checks every initial bound, drags and focuses a window, exercises close/reopen for all five, scrolls a 30-item inventory forward and back, validates textures, and exports both 1100×700 and native 800×600 captures. All 42 Debug CTests passed.
