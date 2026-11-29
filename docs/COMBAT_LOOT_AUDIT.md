# Combat and Loot Audit

Verified 2026-11-25 against the installed `Map.wz`, `Mob.wz`, `Skill.wz`, and `Item.wz` archives.

## Runtime sources

- Map `life` records create stable mob spawn indices and preserve the map's foothold, patrol, and respawn data.
- `Mob.wz` supplies maximum HP, speed, bounds, and `stand`, `move`, `hit1`, and `die1` frames.
- `Skill.wz` supplies the combat skill's `common/lt` and `common/rb` hitbox. The exact installed path and values are recorded in [MECHANICS_SPEC.md](MECHANICS_SPEC.md).
- SQLite `mob_drops` supplies server-authoritative drop item IDs and probabilities. `Item.wz/Consume/0200.img/02000000/info/icon` supplies the verified sample drop icon.

## Verified behavior

- The fixed-seed headless fight checks an out-of-range miss, facing/range acceptance, bounded deterministic damage, decreasing HP, `hit1` feedback, knockback, defeat, respawn, patrol, contact retaliation, MP spending, EXP, level-up, full recovery, one drop, and one-time pickup.
- Save tests check per-character progress ownership and reopening, plus deterministic SQLite drop lookup.
- The `combat_live_800` capture stages real server actions in archived field `105020500`, asserts the installed item icon loads, and visibly shows the dropped consumable alongside defeated and living mobs.
- The existing WZ popup windows now expose the persisted weapon-upgrade and combat-skill levels. No primitive UI chrome was introduced.
- The full graphics-enabled suite passed 55/55 after the recovery and presentation work; a focused rebuild then passed `mob_headless` and `combat_capture` after wiring the archive skill hitbox.

## Boundaries

- The current skill is a single runtime-discovered archive attack used by every family. Class-specific skill ownership, effects, cooldowns, and formulas are later progression work.
- Drop rows are configuration data; an empty `mob_drops` table intentionally produces no loot.
- Sound identity, timing feel, and physical key feel remain human checks.
