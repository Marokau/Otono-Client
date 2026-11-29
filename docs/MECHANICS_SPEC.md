# Combat Mechanics Specification

This file records the small deterministic solo-combat slice implemented for Phase 5. Content identity and geometry remain runtime-owned by the installed archives.

- A normal melee action targets the nearest living mob in the facing direction within 85 world units and 60 vertical units. Its fixed-seed roll is 5–8 damage.
- The combat skill costs 3 MP, doubles the same fixed-seed damage roll, and uses the first valid `common/lt` and `common/rb` pair discovered at runtime in `Skill.wz`. In the installed archive this resolves from `1111.img/skill/11111004/common` to `(-150,-110)` and `(-10,0)`; horizontal coordinates are mirrored when facing right.
- A hit applies 12 world units of foothold-clamped knockback and holds the mob in its archived `hit1` stance for 0.25 seconds. Defeat uses `die1` and the map spawn's respawn delay.
- Contact range is 28 world units, deals 2 HP, and has a one-second per-mob retaliation cooldown. Zero HP blocks actions and restores full HP/MP at the field spawn after two seconds.
- Each defeat grants 5 EXP. Level thresholds grow by the larger of +10 or 1.5x; a level grants +5 maximum HP, +3 maximum MP, and a full refill.
- Drop selection is server-owned and reads `(mob_id, item_id, chance_per_million)` from SQLite `mob_drops`. A successful drop has a unique runtime ID, follows the client parabolic presentation, and can be collected exactly once within 40 world units.
- Character vitals, level, EXP, one level-derived weapon-upgrade rank, and one level-derived combat-skill rank persist per character in SQLite.

These values are deliberately narrow and covered by fixed-seed tests. Expanding class-specific formulas belongs to later progression work and must continue to source skill geometry and content from the installed archives.
