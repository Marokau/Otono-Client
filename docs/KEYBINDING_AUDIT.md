# Keybinding Audit

Completed 2026-11-25 for the second Phase 3 milestone.

The configurator loads `UI.wz/UIWindow2.img/KeyConfig/backgrnd` and the normal, hover, pressed, and disabled states for `BtOK`, `BtCancel`, and `BtDefault`. It presents the archived keyboard board, all 17 implemented game actions, and assignable skill/item IDs.

Assignments are character-owned SQLite rows containing key, kind, and value. Reassigning an action swaps occupied keys, skill/item shortcuts cannot silently displace game actions, right-click removes non-action shortcuts, Default restores the complete action map, Cancel discards the draft, and OK commits it transactionally. While the board is open, world input is blocked. The world loop resolves movement, jump, portal, save, inspection, overlays, windows, and the configurator itself through the saved mapping rather than hardcoded gameplay checks.

Automated evidence covers:

- loading a non-default Jump mapping into the production configurator;
- archived board and button texture validation plus `key_config_live.png`;
- action, skill, and item rows surviving SQLite reopen;
- distinct bindings remaining isolated between two characters;
- rollback preserving the previous map when a duplicate-key transaction fails;
- deletion removing character-owned binding rows.

All 39 Debug CTests passed. Physical selection, rebinding, restart, and use remain on the cumulative human checklist because Windows Computer Use cannot hold movement keys.
