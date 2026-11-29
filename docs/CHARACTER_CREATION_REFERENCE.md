# Character selection and creation reference

Reference client build `Ver. 95.1` was observed at 800 x 600 on 2026-11-25 with the local Otono server. The captures are stored in [`docs/reference/character_creation`](reference/character_creation). Login and world/channel selection were used only to reach this scope.

## Character Select

- The screen shows up to three visible saved characters on the bridge. The selected character displays a parchment with job, level, fame, STR, DEX, INT, LUK, world ranking, and beginner ranking.
- Clicking another saved character moves the parchment to that character and changes the selected nameplate. Capture `13_saved_character_switch.png` shows the transition from the newly created character to `NelBot`.
- The right-side controls are Start, Create a character, and Delete a character. Delete is enabled when a character is selected.
- Back returns toward channel selection. View All Characters is visible at the left. These controls were not exercised during this audit because their surrounding systems are already protected.
- Successful creation returns directly to Character Select, selects the new character, and shows its stats. No success notice or extra confirmation was observed.

## Class selection

Create a character opens a six-card grid. The cards are Resistance, Explorer / Dual Blade, Explorer, Cygnus Knights, Hero / Aran, and Hero / Evan. Back is visible at the lower left.

Each card reaches a family-specific naming screen. The first reachable screens were captured for all six cards.

| Card | Naming presentation | Client-visible guidance |
|---|---|---|
| Resistance | Mechanical name panel with OK and Cancel | No separate guidance panel observed |
| Explorer / Dual Blade | Orange Explorer name panel with OK and Cancel | Beginner stat and level 8/10 first-job guidance |
| Explorer | Orange Explorer name panel with OK and Cancel | Beginner stat and level 8/10 first-job guidance |
| Cygnus Knights | Silver name panel with OK and Cancel | All jobs require level 10 and stats adjust by job |
| Hero / Aran | Snow/bamboo name panel with OK and Cancel | No separate guidance panel observed |
| Hero / Evan | Orange name panel with OK and Cancel | No separate guidance panel observed in the captured frame |

Cancel on a naming screen returns to the six-card grid. The lower-left Back destination from the grid was not exercised.

## Naming and appearance

- The naming screen accepts text and exposes OK and Cancel. OK with non-empty text advances to appearance selection before the server accepts or rejects the final character.
- Entered name text is white for Explorer, Dual Blade, Cygnus Knights, Aran, and Evan. Resistance alone uses dark text on its light mechanical input field.
- Cancel from appearance returns to naming and preserves the entered text.
- The observed appearance screen contains Face, Hair Style, Hair Color, Skin Color, Top, Bottom, Shoes, Weapon, and Gender rows. Each row has left and right arrows. The preview changes with the selected values.
- The captured defaults were Leisure Look (Black), Bald Spot Hair, Black hair color, Tanned skin, White Undershirt, Blue Training Shorts, White High Top, Wooden Club, and Male.
- Explorer's complete non-equipment appearance labels were verified later in this audit. The corresponding counts and labels for the other five class families remain derived from `Etc.wz/MakeCharInfo.img` and the installed string archive.
- The reference exposes Gender, while Standalone's saved starter look currently contains eight appearance/equipment IDs and has no persisted gender field. Gender behavior remains unverified beyond the visible control.

## Validation and persistence boundary

- The client controls navigation, text entry, appearance arrows, preview composition, and local button enabled states.
- Final name availability and character creation are supplied by the Otono server. The test name `AKSJDKJBA` was accepted, and the server returned the created character to the roster immediately.
- An invalid-name response was not captured because the reference retained the existing text when the attempted replacement was made. Empty-name behavior, invalid characters, too-short/too-long names, duplicate names, and the exact failure message remain unverified.
- The accepted character persisted long enough to switch between it and an existing saved character. A reference-client restart was not performed. Standalone persistence is verified separately against SQLite.

## Saved evidence

1. `01_character_select.png` through `04_class_grid_after_cancel.png` cover the roster, class grid, Resistance naming, and naming Cancel.
2. `05_dual_blade_name.png` through `09_evan_name.png` cover the remaining naming presentations.
3. `10_appearance.png` and `11_appearance_cancel.png` cover the appearance controls and return to naming.
4. `12_successful_creation.png` and `13_saved_character_switch.png` cover immediate roster insertion and saved-character switching.

### Character deletion audit

Deletion was exercised on a newly created disposable character only. Existing characters were not deleted.

1. Clicking Delete with a selected character opens the archived Soft Keyboard over the roster and asks `ENTER YOUR PIC.`. Its numeric keys are shuffled each time it opens; it also exposes numeric/lowercase/uppercase tabs, cursor controls, OK, and Cancel.
2. Cancel closes the keyboard and returns to the unchanged roster with the same character selected.
3. Submitting fewer than six characters stays in the keyboard and reports `The PIC needs to be at least 6 characters long.`
4. A six-character submission opens the destructive warning before server verification: `If you delete your character, the Cash Items you own will be deleted. Do you still with to delete your character?` The grammatical error is present in the reference client.
5. Cancel on the warning returns to the unchanged roster. OK sends the PIC to the Otono server.
6. An incorrect PIC produces a modal notice, `You have entered an incorrect PIC. Please try again.` Dismissing it returns to the unchanged roster.
7. A correct PIC followed by warning OK deletes immediately. There is no success notice. The roster compacts and selects the surviving character immediately to the deleted character's left; deleting the observed rightmost character selected the former middle character.

The Soft Keyboard, minimum length, warning, and modal presentation are client behavior. PIC verification and the final delete decision are supplied by the Otono server. Standalone should preserve this boundary locally: UI validation precedes SQLite-backed verification and deletion.

### Explorer option-name audit

The Explorer male settings were cycled through each non-equipment appearance label. Captures `20` through `44` preserve the results.

- Face has eight values in order: Anger's Blaze (Black), Motivated Look (Black), Perplexed Stare (Black), Leisure Look (Black), Champion Focus (Black), Rebel's Fire (Black), Irritable Face (Black), and Alert Face (Black).
- Hair Style has eight values in order: Toben Hair, Metro Hair, Vincent Hair, Bald Spot Hair, Acorn Hair, Preppy Spike Hair, Buzz Hair, and Rebel Hair.
- Hair Color has four values in order: Black, Brown, Blond, and Orange.
- Skin Color has four values in order: Dark, Pale, Light, and Tanned.
- Top, Bottom, Shoes, and Weapon use the installed equipment-string names. Gender displays Male or Female.
- Hair-style display text omits the color prefix used by some `String.wz` entries and adds `Hair` when the stored name lacks it. Hair Color and Skin Color use the reference client's semantic labels in catalog order.

## Standalone comparison and completion

- Character Select uses SQLite-backed saved characters, WZ-composited previews, selection switching, Start, Create, Delete, Back, and archived roster artwork. Delete now opens the archived Soft Keyboard, validates and verifies the PIC, presents the final notice, and removes only the selected account-owned record and its dependent rows.
- All six class cards already loaded their family-specific naming, settings, button, backdrop, and starter-catalog assets. Fresh 800 x 600 captures confirmed each branch.
- The missing behavior was the ninth Gender row. Standalone now loads `avatarSel/8`, switches between each family's male and female `MakeCharInfo.img` catalog, refreshes the complete starter look, and persists the resulting appearance IDs without changing the existing SQLite schema.
- Name Cancel returns to the class picker. Appearance Cancel returns to naming and preserves the text. Invalid final names remain in creation with feedback. Successful creation returns to the roster and selects the new record.
- Name-entry contrast follows the reference: Resistance uses dark text; Explorer, Dual Blade, Cygnus Knights, Aran, and Evan use white text.
- Existing and newly registered Standalone accounts receive the hashed local PIC `000000`. The successful flow removes the character immediately, compacts the roster, and selects the nearest surviving index. PIC Cancel, short input, incorrect PIC, and final-warning Cancel preserve the roster.
- The frame-accurate menu replay covers both channel-entry routes, invalid-name rejection, appearance Cancel, female creation, and switching between the original and created character. The smoke path validates female catalog selection and the numbered fallback label. The SQLite test reopens the database and compares the saved appearance, family, and starter stats.
- Direct input into the reference client is blocked by Windows UIPI because its embedded manifest requires administrator execution and the separate Computer Use helper remains at normal integrity, even when Codex is launched as administrator. Window capture remains reliable. Standalone verification uses the repository replay harness, which drives the same production entry loop with deterministic full-frame input.
