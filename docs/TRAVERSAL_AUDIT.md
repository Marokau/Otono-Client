# Traversal Physics Audit

Completed 2026-11-25 for the second Phase 2 milestone. Field geometry and tuning remain runtime-loaded from the user-supplied `Map.wz` archive.

| Behavior | Runtime source | Verification |
|---|---|---|
| Walk speed, drag, jump, gravity, and terminal fall speed | `Map.wz/Physics.img` | `field_headless` uses the simulation constants and the archived starting field. |
| Sloped footholds | `<map-id>.img/foothold` endpoints and links | The fixture verifies landing, projected walking speed, stable attachment, and landing after a regular jump. |
| Connected floors | Foothold `prev` and `next` identifiers | Simulation follows coincident linked endpoints without leaving the ground. |
| Vertical walls | Vertical foothold segments where `x1 == x2` | Swept collision now prevents grounded and airborne movement from crossing the archived wall span. Both paths have focused regressions. |
| Allowed drop-through | Foothold plus `Down + Jump` | The actor ignores only the current platform, receives the drop impulse, and lands on the lower floor. |
| Protected drop-through | Foothold `forbidFallDown` | `Down + Jump` remains grounded while a normal jump still works and lands normally. |
| Ladder entry and alignment | `<map-id>.img/ladderRope` | Up/down within the attachment tolerance snaps the actor to the archived ladder X and enters the climbing state. |
| Ladder traversal and exit | Ladder `x`, `y1`, and `y2` | The fixture climbs and descends, then verifies top and bottom dismount onto the expected footholds. Jump also exits climbing. |
| Falling recovery | Field VR bottom and spawn portal | Falling below the field bottom restores the spawn. Reset explicitly restores the same spawn. |

All 37 Debug CTests passed after the wall-collision implementation, including the protected entry replays and world captures. Windows Computer Use can send discrete keys but rejects held keys, so the final human pass should still judge slope, ladder, and drop-through feel with real held input. No known physics branch from this milestone remains unimplemented.
