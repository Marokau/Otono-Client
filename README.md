# Otono Standalone

Otono Standalone is a clean-room, cross-platform C++20 client for v95-compatible servers. Raylib renders user-supplied WZ archives from `assets/`; the configured server owns accounts, characters, maps, scripts, quests, combat, inventory, rewards, and persistent world state.

SQLite is used only for client-local preferences such as the remembered login ID, key bindings, and minimap mode. Offline authority code remains available only to deterministic test and screenshot harnesses while it is removed in verified slices; the production entry flow requires `v95_host` and `v95_port` in `config.lua`.

## Build and run on Windows

Use CMake 3.20 or newer, Visual Studio 2022 with the C++ desktop toolchain, and an x64 zlib installation that CMake can find. CMake can fetch Raylib, Lua, and SQLite during configuration. Place your local WZ files in assets/ before running the application or tests.

From the project root in PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DMAPLE_BUILD_RUNTIME_SUPPORT=ON -DBUILD_TESTING=ON -DMAPLE_TEST_GRAPHICS=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\Otono.exe
```

Launch from the project root so the executable finds `assets/`, `config.lua`, and its local preference database. Keep WZ files and local databases outside Git. Point `v95_host` and `v95_port` at the desired compatible server. After moving the project, configure a fresh build directory because CMake records absolute paths.

## Project layout

- src/client/ renders the game and handles input and audio.
- src/server/ contains legacy deterministic harness support being retired from production dependencies.
- src/shared/ contains archive parsing, physics, and transport.
- assets/ holds the local runtime archives.
- tests/ contains automated checks. docs/ contains audit and reference notes.

See [Agents.md](Agents.md) for implementation rules, [Roadmap.md](Roadmap.md) for the implementation phases and audit checklist.

## Public checkout and runtime content

Clone and build the source repository normally:

```text
git clone <repository-url> otono-standalone
cd otono-standalone
```

This repository intentionally does **not** distribute WZ archives, a reference client, a Java server, accounts, databases, packet captures, credentials, or recordings. Contributors must legally obtain compatible runtime archives and place them under `assets/`, then point `config.lua` (or an ignored `config.local.lua`) at a compatible v95 server.

The current local Java reference server is a separate interoperability oracle and is not a build dependency. Do not copy it into this repository or bundle it with releases. If it is ever shared, publish it separately only after its ownership, dependency licenses, secrets, databases, logs, and runtime assets have received their own release audit. A separately licensed server may later be linked from documentation or attached as an optional Git submodule; it should not be embedded in client release archives.

Binary releases should contain only the compiled client and its required redistributable libraries. Users should supply `assets/` and their server address locally. Never package `savegame.db`, `.env` files, logs, crash dumps, credentials, or a populated `config.local.lua`.

### Private portable preview

The Windows portable packaging workflow can additionally bundle a sanitized server runtime and licensed Java runtime for local testing. Run `scripts/package-portable.ps1` with explicit paths to the Release client, server JAR/data, Corretto Java home, and Microsoft VC runtime directory. The generated folder is excluded from Git. End users place compatible files in `MapleStory/`, run `Setup-Assets.cmd`, and then use `Start-Otono.cmd`; no compiler, Maven installation, Java installation, or separate server launch is required.
