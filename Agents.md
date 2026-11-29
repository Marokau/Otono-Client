# AGENTS.md — Clean-Room Cross-Platform MMORPG Archival Engine

Master UI implementation rules

Read `Agents.md` and the active roadmap before making changes. For any UI task, inspect the relevant reference video or screenshots and the actual user-supplied archive nodes before editing.

Implement the final intended UI directly in its correct screen and placement. Do not add temporary, mock, placeholder, or throwaway production UI with the expectation that it will be replaced or repositioned later. Do not invent assets, coordinates, text, fonts, or animation states.

Use the existing runtime-loaded archive assets. Verify each asset’s schema path, dimensions, origin, and available states or animation frames. Match placement to the reference at the screen’s intended resolution. If a required asset, placement, or behavior cannot be verified, report what is missing before substituting or guessing.

Keep the task limited to the requested screen or behavior. Preserve all human-audited screens and shared behavior unless the task explicitly requests a change to them. Do not alter unrelated screens during integration.

For visual changes, build and run CTest, export the affected screen with `--screenshot-test <screen>` to PNG, and inspect the result against the reference. Check off the matching roadmap item only after verification passes.

## 1. Mission & Non-Negotiable Constraints
- **Goal:** Build a clean-room, cross-platform (Windows, Linux, macOS) C++20 v95 client. The configured remote server is authoritative for gameplay and persistence; the client renders installed archives, captures intent, predicts presentation, and decodes server state.
- **Runtime Asset Loading Only:** NEVER draw, generate, synthesize, or hardcode sprites, tilemaps, audio, item tables, mob stats, or NPC scripts in C++ or JSON/header files.
- **Read-Only Content Packs:** All game content MUST be parsed dynamically at runtime from original archive files placed by the user in `./assets/`.
- **Clean-Room Boundaries:** Do NOT copy, port, or mimic Win32 API calls, DirectX rendering pipelines, memory allocators, or UI widget boilerplate from Ghidra dumps. Use Ghidra outputs strictly as a specification for binary file formats, network packet layouts, and gameplay physics constants.

## 2. Approved Cross-Platform Tech Stack
- **Language & Build:** Modern C++20 with `CMake` (3.20+). Zero platform-specific headers (`<windows.h>`, `<unistd.h>`) in shared or client gameplay code.
- **Windowing, 2D/3D & Audio:** `Raylib` (via CMake `FetchContent` or `vcpkg`). Load extracted RGBA pixel buffers and PCM audio samples directly into `Image`/`Texture2D` and `Wave`/`Sound`.
- **Compression & Crypto:** `zlib` (or `miniz`) + standard C++ `<cstdint>`/`<span>` binary stream readers.
- **Persistence:** SQLite may store client-local preferences only. Never treat local SQLite character, quest, inventory, combat, position, or world data as authoritative in production.
- **Networking Abstraction:** Keep `ITransport` decoupled so solo play uses an in-memory queue today and family LAN uses `ENet` or `Standalone Asio` later with zero gameplay changes.

## 3. Cross-Platform C++ Hygiene Rules
- **Paths:** Always use `std::filesystem::path` with `/` operators (`std::filesystem::path("assets") / "Data.pak"`). Never hardcode backslashes (`\\`) or case-mismatched filenames (Linux filesystems are case-sensitive).
- **Fixed-Width Types:** Always use `uint8_t`, `int16_t`, `uint32_t`, `int64_t` for binary parsing and packet structs. Never use `long` or compiler-dependent struct packing without `#pragma pack(push, 1)` or explicit byte-stream serialization.
- **Warnings:** Compile with `-Wall -Wextra` (GCC/Clang) and `/W4` (MSVC). Fix all compiler warnings immediately.

## 4. Directory layouts- `src/shared/assets/` — Binary archive readers, decompression, and runtime data models.
- `src/shared/net/` — Packet opcodes, binary serializer/deserializer, and `ITransport` interface.
- `src/shared/physics/` — Deterministic movement, gravity, and foothold/collision math shared by client and server.
- `src/server/` — Authoritative world simulation, combat/NPC logic, packet handlers, and SQLite persistence.
- `src/client/` — Raylib render loop, input capture, camera, and UI rendering.
- `tests/` — Fast headless CTest executables verifying archive parsing, packet round-trips, and SQLite saves.

## 5. Autonomous Execution & Verification loop- **Vertical Slices Only:** Build and verify one end-to-end milestone at a time:
  1. **Milestone 1 (Headless):** Parse `./assets/` directory tree -> extract one sprite + one map's collision geometry -> pass `ctest`.
    2. **Milestone 2 (Solo Loop):** Boot single executable with `InMemoryTransport` -> render starting map -> move player with authentic foothold physics -> save position to SQLite.
	  3. **Milestone 3 (Gameplay Loop):** Add NPC dialogue, basic combat, and inventory packet handlers.
	    4. **Milestone 4 (Family LAN):** Add `SocketServerTransport` and `SocketClientTransport` modes alongside `InMemoryTransport`.
		- **Self-Correction Rule:** After every file edit, run `cmake -B build && cmake --build build && ctest --test-dir build --output-on-failure`. If any build or test step fails, inspect the compiler/test output and fix it autonomously before stopping or asking the user.
		- **Ignore Legacy Code:** Never read or import files from `_legacy_wip/`.
		
## 6. WZ Archive Format Rules (`src/shared/wz/`)
- **Zero Pre-Extraction:** Do NOT convert `.wz` files to XML, PNG, or SQL tables on disk. Parse `./assets/*.wz` directly in C++ using memory-mapped files (`std::ifstream` / `mmap`) and lazy `.img` on-demand loading.
- **Directory Layout:**
- `src/shared/wz/WzReader.hpp` — Binary stream reader handling `"PKG1"` header parsing, version hash verification, compressed `int32_t`/`int64_t`, and rolling XOR string decryption.
- `src/shared/wz/WzArchive.hpp` — Directory tree (`WzDirectory`) and lazy `.img` property parser (`Int`, `Float`, `String`, `Vector2D`, `Canvas`, `Sound`, `UOL`).
- `src/shared/wz/WzTextureCache.hpp` — Zlib decompression + pixel format conversion (`BGRA4444`/`BGRA8888`/`RGB565` -> `RGBA8888`) into Raylib `Texture2D` handles with reference-counted caching.
- **Data Ownership Split:**
- **Read-Only World Data (`.wz`):** Maps, footholds, portals, mob templates, skill stats, item definitions, and UI sprites are read directly from `.wz` by both `src/server/` and `src/client/`.
- **Mutable Save Data (`SQLite3`):** Only player accounts, character stats, inventory slots, mesos, and quest states are stored in `savegame.db`.

## 7. Roadmap Execution & Neutral Terminology
- **Sequential Delivery:** Follow `Roadmap.md` in strict order. Complete, compile, and test the current `[ ]` milestone before starting the next.
- **Technical Framing Only:** Refer to all content strictly as generic 2D engine systems, binary `.wz` archives, and user-supplied assets. Never reference commercial game titles or copyrighted world names in code, comments, or commit messages.

## 8. UI Rendering & Anti-Stubbing Enforcement (`UI.wz`)
- **Zero Primitive UI Fallbacks:** NEVER use `DrawRectangle`, `DrawRectangleLines`, or `DrawCircle` to render window backgrounds, borders, buttons, tabs, or icons. All UI chrome MUST be drawn using `Texture2D` sprites decoded from `./assets/UI.wz` (except dynamic 1px fill bars clipped inside a `.wz` gauge frame).
- **Schema-First Lookup:** Before coding any UI screen, inspect the actual directory tree of `./assets/UI.wz` (e.g., `StatusBar.img` vs `StatusBar2.img`, `UIWindow.img` vs `UIWindow2.img`) and document exact node paths in `docs/UI_SCHEMA.md`. Never guess `.img` paths.
- **Anchor & Button State Rules:** Subtract each sprite's `origin` (`Vector2D`) when positioning UI elements, and bind interactive buttons to their `.wz` state sub-nodes (`normal/0`, `mouseOver/0`, `pressed/0`, `disabled/0`).
- **Mandatory Visual & Texture Verification:** Every UI task requires:
  1. A `ctest` asserting `texture.id > 0 && texture.width > 0` for every widget in that window.
    2. Running the binary with `--screenshot-test <window_name>` to export a PNG to `build/screenshots/` and visually inspecting it before marking `[x]` in `Roadmap.md`.

## 9. Protected UI contract

The login screen, world/channel selector, and shared custom cursor are human-audited and complete. Changing their appearance, layout, inputs, navigation, or cursor behavior requires an explicit task requesting that change. This includes indirect changes through shared rendering or input code.

- Login and world/channel selection lock the client area at 800×600. Preserve native WZ dimensions, origins, control positions, hitboxes, layering, and button feedback.
- Login uses the upper ID field and lower password field. Join registers the entered credentials in SQLite and shows a dismissible result. Login and Enter authenticate and open world selection. Save loginID remembers the ID across launches. Website and both Find controls highlight and remain inert. Exit closes the client.
- World slots show archive IDs 0–15 in ID order, six per row. IDs 1–15 highlight on hover and ignore clicks and double-clicks. Double-clicking ID 0 opens channels for SQLite world 0 and starts the one-second logo pulse. Back returns to login. View All Characters highlights and remains inert.
- Hovering a channel shows a static marker. A single click selects an active channel and starts its archived marker animation. A second click on the same channel within the double-click interval, or the Move button with a selection, opens character selection. Preserve keyboard navigation and the empty capacity tracks when population is unknown.
- Resolve the shared cursor at the actual pointer hotspot using `UI.wz/Basic.img/Cursor`. The plain hand uses `0/0` over text fields and list tiles. Buttons and the opened world's logo use the two timed frames in `1`. Holding the left button uses `12/0` until release, then the underlying hover target determines the frame. The timed sequence in `5` requires a held gameplay object. Menu presses and dragging a UI window use the push pose.

Run CTest with `MAPLE_TEST_GRAPHICS=ON` for the protected interaction and rendering checks. The full-screen harness exports PNGs and has no approved-image comparison. Review fresh `title_live_800`, `world_select_live_800`, and `channel_select_live_800` PNGs for visual changes.

## 10. Git scope and regression recovery

The application lives in `src/` and is built by the root `CMakeLists.txt`. Commit the source, tests, build instructions, runtime configuration and scripts, and documentation needed for each change. Include the regression test with the behavior it protects. Keep generated builds, local save data, user-supplied WZ archives, and installed tool distributions covered by the scoped rules in `.gitignore`.

The earlier Windows prototype and legacy study materials are archived separately from this project. The active build uses `src/`. Launch the executable from the project root so it finds `assets/`, `config.lua`, and `savegame.db`. See [README.md](README.md) for setup and [Roadmap.md](Roadmap.md) for the expanded audit checks.

When asked to repair a regression, find the last verified commit and compare the affected implementation, callers, and tests with that revision. Restore the affected behavior while preserving later unrelated work. For a cursor regression, run the `cursor_interactions` and `audited_menus_*` CTests as well as the full suite.
