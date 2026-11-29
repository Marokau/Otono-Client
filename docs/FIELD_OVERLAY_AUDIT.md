# Minimap and Quest Helper Audit

Completed 2026-11-25 for the third Phase 3 milestone.

## Runtime assets

- The field image comes from `Map.wz/Map/Map*/<map-id>.img/miniMap/canvas` with `centerX`, `centerY`, `width`, and `height` metadata.
- The nine-slice minimap frame uses `UI.wz/UIWindow2.img/MiniMap/MinMap/*` plus `MiniMap/MaxMap/c`.
- Player, NPC, and portal markers use `UIWindow2.img/MiniMapSimpleMode/DefaultHelper/user`, `npc`, and `portal`, including each Canvas origin.
- The Quest Helper uses `UIWindow2.img/QuestAlarm/backgrndmax`, `backgrndcenter`, and `backgrndbottom`.

The earlier colored primitive crosses were removed. The archive does not provide a mob marker in this marker set, so mobs are intentionally omitted instead of being represented by an unrelated icon. The player marker is recalculated from live world coordinates each frame. NPC and portal markers come from the current field, and `loadMap` refreshes the minimap Canvas after a portal transition.

The saved M and Q actions toggle the minimap and helper independently. When the minimap is hidden, the helper moves into the top overlay position. Overlay bounds block NPC click-through and feed the in-field pointer hover decision.

Verification includes texture checks and three fresh captures: the combined empty helper, a moved player with the helper hidden, and two populated objectives with the minimap hidden. All 41 Debug CTests passed. Live quest changes remain deferred until Phase 4 provides quest state and objectives.
