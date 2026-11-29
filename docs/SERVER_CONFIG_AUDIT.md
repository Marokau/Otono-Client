# Server Configuration Audit

Completed 2026-11-25 for the final Phase 2 milestone.

## Supported settings

| Setting | Lua key / SQLite name | Validation | Current consumer |
|---|---|---|---|
| EXP multiplier | `exp_rate` | Finite, 0–100000 | Loaded into `ServerConfig::expRate`; reward application waits for the later progression/combat path. |
| Meso multiplier | `meso_rate` | Finite, 0–100000 | Loaded into `ServerConfig::mesoRate`; reward application waits for the later currency reward path. |
| Drop multiplier | `drop_rate` | Finite, 0–100000 | Loaded into `ServerConfig::dropRate`; reward application waits for the later mob-loot path. |
| Starting map | `start_map` | Integer, 0–999999998 | Converted to the runtime `Map.wz/Map/Map*/<nine-digit-id>.img` path for characters without a saved location. |
| Starting HP | `start_hp` | Integer, 1–2147483647 | Saved with newly created character origin stats and used by the world simulation. |
| Starting MP | `start_mp` | Integer, 0–2147483647 | Saved with newly created character origin stats and used by the world simulation. |
| Starting level | `start_level` | Integer, 1–2147483647 | Saved with newly created character origin stats and shown by the roster/HUD. |
| Next-level EXP | `start_next_exp` | Integer, 1–2147483647 | Saved with newly created character origin stats and used by the HUD. |

`config.lua` supplies defaults. Rows in SQLite `server_config` override matching Lua keys without recompilation. Lua runs without OS, I/O, or package libraries, with a 64 KiB file limit and an instruction limit. Invalid types, non-finite values, fractional integer settings, and out-of-range values are rejected.

## Verification

`save_headless` creates a disposable alternate Lua file with different values for all eight settings. It verifies the new values, installs selective SQLite overrides for every rate plus map and HP, creates a character using the resulting starting stats, removes the temporary file, and reopens SQLite. The reopened save retains the configured character while an older character remains unchanged and continues using the legacy fallback.

All 37 Debug CTests passed. EXP, meso, and drop multipliers are loaded and persisted but are not yet exercised by gameplay because their reward-producing systems are scheduled later in the roadmap. No placeholder reward behavior was added merely to consume the values.
