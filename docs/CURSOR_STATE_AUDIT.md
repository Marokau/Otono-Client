# Custom Cursor State Audit

Verified 2026-11-25 using runtime canvases from `assets/UI.wz/Basic.img/Cursor`.

## State resolution

| Input | State | Archive frames |
|---|---|---|
| No interactive target | Idle pointing | `0/0` |
| Interactive button or NPC | Timed hover | `1/0`, `1/1` |
| Left button held | Push | `12/0` |
| Left held with a gameplay object | Timed carry | `5/0` through `5/3` |
| Left released | Re-evaluate target | Idle or hover immediately |

The animation clock restarts only when the resolved state changes. Hover and carry loop according to the cumulative positive delays read from the archive. Each active frame keeps its own origin instead of sharing an assumed hotspot.

## Automated evidence

`cursor_interactions` compares production output with the expected archive frame on a read-back render texture. It checks animation boundaries, looping, press transitions, release to both hover and idle, and origin placement.

The graphics suite exports these native field captures:

- `cursor_live_800.png`: idle.
- `cursor_hover_live_800.png`: first hover frame over an actual NPC sprite target.
- `cursor_pressed_live_800.png`: push pose over the same target.
- `cursor_released_live_800.png`: hover pose restored after release.

The carry sequence remains automated fixture evidence until gameplay supplies a draggable object.
