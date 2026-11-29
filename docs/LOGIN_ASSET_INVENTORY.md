# Login menu asset inventory

Compared the [screenshot dump](../../my%20screenshots%20dump/Screenshot%202026-11-24%20150645.png) and [login reference](../../Sequence/1.%20Log%20in%20screen.png) with the existing [runtime login](../build/screenshots/title_live_800.png) and [runtime error](../build/screenshots/title_login_error_800.png) captures. The dump shows a separate reference client and a native window caption. The runtime draw and input paths are [TitleScreen.cpp](../src/client/TitleScreen.cpp) and [EntryFlow.cpp](../src/client/EntryFlow.cpp). Node spelling and direct UI Canvas dimensions are recorded in the [schema dump](UI_SCHEMA.md). The map references and their Canvas dimensions were read directly from the binary archives.

## Runtime elements

The source column uses paths relative to the listed archive. Button state paths expand to `{normal,mouseOver,pressed,disabled}/0` for all three buttons.

| Visible element | Archive and node | Runtime use |
|---|---|---|
| Illustrated scene and animated layers, including title artwork | `UI.wz/MapLogin.img` references `Map.wz/Back/login.img` and `Map.wz/Obj/login.img`. The relevant layer paths are below. | `TitleScreen::draw` draws both map passes through `MapRenderer`. |
| Border, footer lettering and branding | `UI.wz/Login.img/Common/frame`; the scene also references the map frame below. | `TitleScreen::draw` draws the common frame over the scene. Footer marks are part of the artwork. |
| Form board and recessed fields | `UI.wz/Login.img/Title/signboard` | `TitleScreen::draw` places the board over the scene. |
| ID and Password placeholder images | `UI.wz/Login.img/Title/ID`, `Title/PW` | `TitleScreen::drawForm` shows each placeholder when its field is empty and unfocused. |
| Login, Join, and Guest Login, including embedded label artwork | `UI.wz/Login.img/Title/BtLogin/{state}/0`, `Title/BtNew/{state}/0`, `Title/BtGuestLogin/{state}/0` | `drawForm` draws Login and Join. `draw` draws Guest Login. The arrays include all four states. Registration disables Login, and Join is drawn enabled. |
| Remember-ID checkbox | `UI.wz/Login.img/Title/check/0` unchecked, `check/1` checked | `drawForm` selects the Canvas using the saved-ID toggle. |
| Feedback surface and corner illustration | `UI.wz/Login.img/Notice/backgrnd/0` | `drawForm` draws the notice below the form in registration mode or when feedback exists. |
| Save login ID label, typed ID, password mask and caret, registration heading and instructions, validation and success messages | Runtime text. The ID comes from input or the SQLite preference. Password masking and caret are drawn at runtime, and submission messages come from `EntryFlow::submitLogin`. | `TitleScreen::drawForm` uses Raylib's default font through `EntryViewport::text`. No WZ text asset is used for these strings. |
| Window caption and pointer | Native window chrome and system pointer on the runtime path. No login sprite is selected for either by the application. | `Window` in `main.cpp` sets the caption and Raylib/OS supplies the chrome and pointer. |
| Title music | `UI.wz/MapLogin.img/info/bgm` = `BgmUI/Title`, resolving to `Sound.wz/BgmUI.img/Title` | `TitleScreen` reads the map property. `EntryFlow::run` calls `FieldAudio::change` and `update`. No login-only sound effect is called by this flow. |

## Reference-only details

- Find login ID, Find Password, Website and End are visible in the reference. The archive contains `Login.img/Title/BtLoginIDLost`, `BtPasswdLost`, `BtHomePage` and `BtQuit` with the same four state names. The runtime title does not load these roots, so their exact use by the recorded client is unverified.
- The reference has a modal OK button and a hand pointer. The exact Canvas and state for those reference images are unresolved. The runtime notice is inline and uses the native pointer. The upper-right version label, window icon and fonts used by the recorded client are also unresolved.
- `Login.img/Title/MSTitle` and `Title/BtLoginIDSave` exist in the archive. The runtime instead draws the map title layers and the separate checkbox plus dynamic label. No direct runtime draw of either of these two nodes was found.

## Image dimensions and blur

At the runtime 800 × 600 canvas, the following textured elements display at the source dimensions (1×). At the default 1100 × 700 client area, the camera and UI share a 7/6 scale (about 1.167×), letterboxed horizontally. The last column gives approximate full-Canvas display sizes at that scale, before clipping and one-pixel edge rounding. Canvas dimensions include transparent borders.

| Image or runtime layer | Source and displayed at 800 × 600, px | Displayed at 1100 × 700, px |
|---|---:|---:|
| `MapLogin.img/back/31` → `Map.wz/Back/login.img/back/11` | 800 × 600 | 933 × 700 |
| `back/51` → `Back/login.img/ani/17` | 242 × 505 | 282 × 589 |
| `back/52` → `Back/login.img/ani/18` | 432 × 442 | 504 × 516 |
| `back/53` → `Back/login.img/ani/19` | 312 × 355 | 364 × 414 |
| `back/54` → `Back/login.img/back/35` | 799 × 520 | 932 × 607 |
| `back/55` → `Back/login.img/ani/16`, upper-center animated artwork | 318–340 × 118–145, by frame | 371–397 × 138–169 |
| `0/obj/6` → `Map.wz/Obj/login.img/Common/frame/2`, and `UI.wz/Login.img/Common/frame` | 800 × 600 each | 933 × 700 each |
| Form signboard | 243 × 132 | 284 × 154 |
| ID and Password placeholder images | 160 × 24 and 160 × 23 | 187 × 28 and 187 × 27 |
| Login, Join, Guest Login (all states) | 50 × 50, 69 × 30, 89 × 28 | 58 × 58, 81 × 35, 104 × 33 |
| Checkbox (both states) | 11 × 11 | 13 × 13 |
| Feedback panel artwork | 249 × 142 | 291 × 166 |

[WzTextureCache](../src/shared/wz/WzTextureCache.hpp) decodes each Canvas and uploads a single mip level. The bundled Raylib OpenGL path uses nearest-neighbor minification and magnification by default, and the title, map renderer and cache do not override that filter. The 800 × 600 runtime captures retain soft gradients and edges in the illustrated scene and the notice art at 1×, which is consistent with source artwork softness. At 7/6×, nearest-neighbor scaling can produce uneven pixel widths on small icon and lettering details. It does not introduce linear-filter blur. The runtime PNGs here do not establish how the reference client, OS or screenshot viewer sampled the images. For unresolved reference-only pixels, source dimensions, final scaling and filtering cannot be verified. Dynamic labels are font glyphs rather than standalone images, and their apparent size varies with the viewport.
