# World Entry Audit

Updated 2026-11-25 for the first Phase 2 milestone. Runtime content is loaded directly from the user-supplied archives; no extracted copies are shipped with Standalone.

## Asset and behavior checklist

| Area | Runtime source | Current behavior | Verification |
|---|---|---|---|
| Field | `Map.wz/Map/Map*/<map-id>.img` | The selected character enters its SQLite `character_location.image`; a missing image falls back to the configured starting field. | `save_headless` reopens SQLite and checks the character-owned image and coordinates. `explorer_smoke` loads and renders the field. |
| Spawn | SQLite `character_location(x,y)` and the field's `portal/*` spawn | A valid saved point is restored. New or invalid locations use the field spawn portal. Position is stored on explicit save and clean client exit. | Save persistence and simulation restore are automated. A forced-close/crash is not expected to save. |
| Bounds | `<map-id>.img/info/VRLeft`, `VRRight`, `VRTop`, `VRBottom` | Camera tracking is exponentially damped and clamps its center so the visible gameplay viewport remains inside the WZ bounds. A field smaller than the viewport is centered. | `world_camera_headless` covers four edges, damping, and small fields. |
| Render interpolation | Fixed 120 Hz simulation snapshots | The displayed actor position interpolates between the previous and current simulation ticks before camera tracking and drawing. | `world_camera_headless` covers interpolation and endpoint clamping. |
| Character layers | `Character.wz`, ordered by `Base.wz/zmap.img` | Body, head, face, hair, coat/longcoat, pants, shoes, and weapon frames use each Canvas `origin` and attachment map. Horizontal turning mirrors every layer around the actor position. | `world_entry_left_live_800` and `world_entry_right_live_800` drive authoritative movement and verify opposite facing with the feet anchored to the same ground line. |
| Field music | `<map-id>.img/info/bgm` -> `Sound.wz/<group>.img/<track>` | The current field track streams through Raylib and changes after a portal transition. | `field_audio_playback` opened the Windows audio device and verified that the WZ-selected track entered active streaming. Track identity by ear remains a final human check. |
| Field effects | `Sound.wz/Game.img/Jump` and `Portal` | Jump plays when the authoritative simulation begins an upward jump; portal plays after a successful zone transition. | `field_audio_playback` verified that both decoded effects entered active playback on the Windows audio device. Audible timing remains a final human check. |
| Presentation | WZ map, character, NPC, minimap, key-guide, and status sprites | Prototype foothold lines, spawn/portal circles, fallback actor shapes, and the hardcoded explorer instruction overlay are excluded from the production field view. | Fresh `world_entry_live_800` capture reviewed at 800 x 600. |

## Verification result

Completed 2026-11-25:

- Windows Computer Use navigated login, world/channel selection, a disposable test roster, and world entry.
- A clean exit followed by the complete entry route restored the same character, field, and position.
- Scripted runtime captures drove left and right movement for 90 authoritative ticks and visually confirmed facing symmetry and stable foot anchoring.
- The edge capture staged the farthest archived foothold and visually confirmed the clamped viewport and far-side map content.
- The playback test confirmed active BGM, Jump, and Portal playback on the Windows audio device.
- All 37 Debug CTests passed, including protected entry-menu replays and the fresh world captures.

The Windows control API supports discrete keys but explicitly rejects held keys, so continuous manual movement could not be driven through automation. The final human pass should judge camera feel while holding Left/Right and confirm the expected track and effect timing by ear; these are subjective checks rather than missing implementation.

The protected login and world/channel screens are outside this audit and were not changed.
