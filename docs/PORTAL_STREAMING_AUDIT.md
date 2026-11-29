# Portal and Zone Streaming Audit

Verified 2026-11-25 against the installed `Map.wz`.

## Transition contract

`Field::read` loads portal name (`pn`), destination map (`tm`), destination name (`tn`), type (`pt`), and coordinates. On an Up action near an active portal, the server:

1. validates that the destination image exists;
2. parses the destination field;
3. resolves the exact `tn` portal;
4. constructs the destination simulation and restores at that portal;
5. constructs the destination mob loop;
6. atomically replaces server field state; and
7. publishes one `ZoneChanged` message through `ITransport`.

Any missing map, missing destination portal, or invalid restore leaves the actor and simulation in the valid source field.

The client consumes the message once, replaces map, field-guide, NPC, and mob render owners, resets camera/interactions, changes audio, and stores the active image plus coordinates for the selected character. Destroying the old renderer releases its `WzTextureCache` handles; the cache lifetime test independently verifies textures unload after their last handle.

## Automated evidence

- The starting tutorial transition arrives on the exact named portal and emits no duplicate notification.
- A test scans representative installed town fields for a bidirectional portal pair, travels outward and back, and verifies the original image on return.
- Repeated destination ticks preserve unique mob spawn indices rather than duplicating spawns.
- A synthetic portal to a missing archive map produces no zone message and leaves the original field active.
- SQLite location tests reopen a character's image and coordinates; the normal shutdown path stores the current streamed field.
- Existing WZ and field tests validate geometry, portal records, NPC placements, and mob spawn parsing in representative tutorial and town fields.

The final human audit retains repeated portal travel, visual/audio transition feel, and relaunch location checks.
