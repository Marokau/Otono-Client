#include "SaveGame.hpp"
#include "WorldServer.hpp"
#include "FieldGuide.hpp"
#include "MapRenderer.hpp"
#include "CharacterRenderer.hpp"
#include "MobRenderer.hpp"
#include "NpcRenderer.hpp"
#include "StatusHud.hpp"
#include "KeyConfig.hpp"
#include "FieldOverlays.hpp"
#include "PopupWindows.hpp"
#include "DialogueWindow.hpp"
#include "DropRenderer.hpp"
#include "scripting/GameplayScript.hpp"
#include "quest/QuestEngine.hpp"
#include "EntryFlow.hpp"
#include "EntryViewport.hpp"
#include "FieldAudio.hpp"
#include "FieldCursor.hpp"
#include "WorldCamera.hpp"
#include "ServerConfig.hpp"
#ifndef OTONO_PRODUCTION_CLIENT
#include "UiHarness.hpp"
#endif
#include "ServerFieldLoop.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <raylib.h>
#include <string_view>
#include <unordered_map>

namespace {

constexpr std::string_view startingField = "Map/Map0/000010000.img";

Vector2 display(archive::Point point) {
    return {static_cast<float>(point.x), static_cast<float>(point.y)};
}

Camera2D cameraFor(archive::Point position) {
    return {{static_cast<float>(GetScreenWidth()) / 2, static_cast<float>(GetScreenHeight()) / 2},
        display(position), 0, 1};
}

archive::Point followCamera(archive::Point previous, archive::Point target, const archive::Field& field, double delta) {
    return archive::followGameplayCamera(previous, target, field, delta, GetScreenWidth(),
        std::max(0, GetScreenHeight() - 74));
}

Camera2D fieldCamera(archive::Point target) {
    auto camera = cameraFor(target);
    camera.offset.y = static_cast<float>(std::max(0, GetScreenHeight() - 74)) / 2;
    return camera;
}

Vector2 markerCenter(const archive::FieldActor& actor) {
    const auto feet = display(actor.position);
    return {feet.x, feet.y - 12};
}

Rectangle inspectionPanel() {
    return {24, 115, static_cast<float>(std::max(0, std::min(420, GetScreenWidth() - 48))), 98};
}

class NpcClicks {
public:
    static const archive::FieldActor* targetAt(const archive::Field& field, Camera2D camera, Vector2 cursor,
                                                double time, const archive::NpcRenderer* npcs) {
        const archive::FieldActor* target = nullptr;
        float distance = std::numeric_limits<float>::max();
        const auto inWorld = GetScreenToWorld2D(cursor, camera);
        for (const auto& actor : field.actors) {
            if (!actor.npc) continue;
            const auto screen = GetWorldToScreen2D(markerCenter(actor), camera);
            if (screen.x < 0 || screen.x >= GetScreenWidth() || screen.y < 0 || screen.y >= GetScreenHeight())
                continue;
            const auto candidate = std::hypot(screen.x - cursor.x, screen.y - cursor.y);
            const auto bounds = npcs ? npcs->bounds(actor, time) : Rectangle{};
            const bool onSprite = bounds.width > 0 && CheckCollisionPointRec(inWorld, bounds);
            if ((candidate < 14 || onSprite) && candidate < distance) {
                target = &actor;
                distance = candidate;
            }
        }
        return target;
    }

    const archive::FieldActor* click(const archive::Field& field, Camera2D camera, Vector2 cursor, double time,
                                     const archive::NpcRenderer* npcs = nullptr) {
        const auto* target = targetAt(field, camera, cursor, time, npcs);
        const bool open = target && target == previous_ && time - previousTime_ <= 0.5;
        previous_ = open ? nullptr : target;
        previousTime_ = time;
        return open ? target : nullptr;
    }
    void reset() { previous_ = nullptr; }
private:
    const archive::FieldActor* previous_ = nullptr;
    double previousTime_ = 0;
};

class Window {
public:
    explicit Window(bool hidden, int width = 1100, int height = 700) {
        SetConfigFlags(hidden ? FLAG_WINDOW_HIDDEN : FLAG_WINDOW_RESIZABLE);
        InitWindow(width, height, "Otono");
        if (!IsWindowReady()) throw std::runtime_error("Raylib could not open a window");
    }
    ~Window() { CloseWindow(); }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
};

void draw(const archive::Field& field, const archive::Player& player, bool saved,
          const archive::FieldActor* nearby, const archive::NpcDetails* inspected, const archive::MapRenderer& renderer, const archive::CharacterRenderer& character,
          archive::MobRenderer& mobRenderer, const archive::MobCatalog* mobCatalog,
          const std::vector<archive::MobSnapshot>& mobs, const archive::NpcRenderer& npcs, const archive::StatusHud& hud, bool flipped = false,
          std::optional<Camera2D> view = std::nullopt, std::string_view characterName = {}, const archive::KeyConfig* bindings = nullptr, const archive::FieldOverlays* overlays = nullptr,
          const archive::PopupWindows* popups = nullptr, const archive::DropRenderer* dropRenderer = nullptr,
          const std::vector<archive::DropSnapshot>* drops = nullptr, bool ownFrame = true,
          const std::vector<archive::FieldActor>* serverNpcs = nullptr,
          const std::unordered_map<std::uint32_t, archive::RemoteVisual>* serverUsers = nullptr,
          bool attacking = false) {
    const auto camera = view.value_or(cameraFor(player.position));
    const Color background{16, 25, 36, 255};
    const Color track{118, 155, 171, 255};
    const Color accent{107, 224, 185, 255};
    (void)saved;
    (void)nearby;
    (void)bindings;
    if (ownFrame) BeginDrawing();
    ClearBackground(background);
    BeginMode2D(camera);
    const auto animationTime = GetTime();
    renderer.draw(camera, animationTime);
    mobRenderer.draw(mobCatalog, mobs, animationTime);
    if (dropRenderer && drops) dropRenderer->draw(*drops);
    const auto& npcActors = serverNpcs ? *serverNpcs : field.actors;
    for (const auto& actor : npcActors) {
        if (!actor.npc) continue;
        npcs.draw(actor, animationTime);
    }
    if (serverUsers) for (const auto& [id, remote] : *serverUsers) {
        (void)id;
        remote.renderer->draw(remote.player, animationTime, remote.flipped);
    }
    character.draw(player, animationTime, flipped, attacking);
    renderer.draw(camera, animationTime, true);
    EndMode2D();
    if (inspected) {
        const Color marker{251, 198, 111, 255};
        hud.drawPanel(inspectionPanel());
        DrawText(inspected->name.c_str(), 40, 130, 22, marker);
        if (!inspected->role.empty()) DrawText(inspected->role.c_str(), 40, 159, 18, RAYWHITE);
        DrawText("E  Close", 40, 184, 16, track);
    }
    hud.draw(player.vitals, characterName, "Beginner");
    if (overlays) overlays->draw(field, player.position, mobs);
    if (popups) popups->draw(player.vitals, std::string(characterName));
    if (bindings && bindings->open()) bindings->draw();
    if (ownFrame) EndDrawing();
}

}

int main(int argc, char** argv) try {
#ifdef OTONO_PRODUCTION_CLIENT
    if (argc != 1)
        throw std::runtime_error("Otono accepts no harness command-line modes; use OtonoTestHarness for tests");
#endif
    const bool explicitSmoke = argc == 4 && std::string_view(argv[1]) == "--smoke";
    const auto hasAssets = [](const std::filesystem::path& directory) {
        return std::filesystem::is_regular_file(directory / "assets" / "Map.wz") &&
            std::filesystem::is_regular_file(directory / "assets" / "UI.wz");
    };
    if (!explicitSmoke && !hasAssets(std::filesystem::current_path())) {
        const auto* applicationDirectory = reinterpret_cast<const char8_t*>(GetApplicationDirectory());
        auto directory = std::filesystem::path(std::u8string(applicationDirectory)).lexically_normal();
        if (directory.filename().empty()) directory = directory.parent_path();
        while (!directory.empty()) {
            if (hasAssets(directory)) {
                std::filesystem::current_path(directory);
                break;
            }
            const auto parent = directory.parent_path();
            if (parent == directory) break;
            directory = parent;
        }
    }
#ifndef OTONO_PRODUCTION_CLIENT
    if (argc == 2 && std::string_view(argv[1]) == "--dump-ui-schema") {
        archive::dumpUiSchema(std::filesystem::path("assets") / "UI.wz",
            std::filesystem::path("docs") / "UI_SCHEMA.md");
        return 0;
    }
    auto capture = argc == 3 && std::string_view(argv[1]) == "--screenshot-test"
        ? std::string_view(argv[2]) : std::string_view{};
    const auto captureName = capture;
    const bool compact = capture == "char_select_live" || capture == "char_create_compact" ||
        capture == "delete_pic_live" || capture.ends_with("_800");
    if (capture.ends_with("_800")) capture.remove_suffix(4);
    const bool menuPushCapture = capture == "title_push_live" || capture == "world_select_push_live" ||
        capture == "channel_push_live";
    if (capture == "title_push_live") capture = "title_live";
    if (capture == "world_select_push_live") capture = "world_select_live";
    if (capture == "channel_push_live") capture = "channel_select_live";
    std::optional<double> rosterTime;
    if (capture == "roster_animation_early" || capture == "roster_animation_open" ||
        capture == "roster_animation_birds" || capture == "roster_animation_later") {
        rosterTime = capture == "roster_animation_early" ? 0.28 :
            capture == "roster_animation_open" ? 0.52 :
            capture == "roster_animation_birds" ? 5.52 : 6.52;
        capture = "char_select_live";
    }
    std::size_t creationFamily = 2;
    bool creationName = false;
    constexpr std::array<std::string_view, 6> familyCaptures{
        "explorer", "resistance", "dual", "knight", "aran", "evan"
    };
    for (std::size_t i = 0; i < familyCaptures.size(); ++i) {
        const auto prefix = "char_create_" + std::string(familyCaptures[i]);
        if (capture == prefix || capture == prefix + "_name") {
            creationFamily = i;
            creationName = capture.ends_with("_name");
            capture = "char_create_live";
            break;
        }
    }
    const bool loginFeedback = capture == "title_login_error" || capture == "title_register_error" ||
        capture == "title_register_success";
    const bool worldHoverCapture = capture == "world_select_hover_live";
    const bool channelHoverCapture = capture == "channel_hover_live";
    if (capture == "title_live" || loginFeedback || worldHoverCapture || channelHoverCapture || capture == "world_select_live" || capture == "channel_select_live" ||
        capture == "char_select_live" || capture == "roster_controls_live" || capture == "delete_pic_live" || capture == "family_select_live" || capture == "family_confirm_live" || capture == "char_create_live" || capture == "char_create_compact" || capture == "entering_live" || capture == "hud" || capture == "hud_empty_live" || capture == "hud_full_live" || capture == "key_config_live" || capture == "overlays_live" || capture == "overlays_simple_live" || capture == "overlays_moved_live" || capture == "quest_objectives_live" || capture == "popups_live" || capture == "server_popups_live" || capture == "npc_dialogue_live" || capture == "quest_dialogue_live") {
        const std::filesystem::path assets("assets");
        const wz::WzArchive maps(assets / "Map.wz", 95);

        const Window window(true, compact ? 800 : 1100, compact ? 600 : 700);

        const auto target = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());
        if (!target.id) throw wz::Error("Could not allocate title capture texture");
        const archive::FieldCursor cursor(assets / "UI.wz");
        const auto viewport = archive::EntryViewport::current();
        Vector2 capturePointer = viewport.point({464, 300});
        bool captureHover = false;
        if (loginFeedback) {
            archive::SaveGame temporary(":memory:");
            archive::EntryFlow entry(temporary, assets, maps);
            entry.prepareLoginFeedbackCapture(capture);
            BeginTextureMode(target);
            entry.drawContent();
            EndTextureMode();
        } else if (capture == "title_live") {
            const archive::TitleScreen title(assets, maps);
            if (!title.ready()) throw wz::Error("Title screen is missing archive textures");
            BeginTextureMode(target);
            title.draw(1.25);
            title.drawForm({});
            captureHover = archive::TitleScreen::cursorHover(capturePointer, {});
            EndTextureMode();
        } else if (worldHoverCapture || channelHoverCapture || capture == "world_select_live" || capture == "channel_select_live") {
            archive::WorldSelect world(assets, maps);
            if (channelHoverCapture || capture == "channel_select_live") { world.prepareChannelCapture(); world.move(1); }
            if (!world.ready()) throw wz::Error("World screen is missing archive textures");

            BeginTextureMode(target);
            capturePointer = channelHoverCapture || capture == "channel_select_live"
                ? world.channelCapturePointer(2) : viewport.point({160, 56});
            captureHover = world.cursorHover(capturePointer);
            world.draw(capturePointer);
            EndTextureMode();
        } else if (capture == "npc_dialogue_live" || capture == "quest_dialogue_live") {
            archive::DialogueWindow dialogue(assets / "UI.wz");
            if (!dialogue.ready()) throw wz::Error("Missing dialogue window textures");
            std::string prompt = "Would you like a small field kit?";
            if (capture == "quest_dialogue_live") {
                const auto quest = archive::QuestEngine(assets / "Quest.wz").definition(1020);
                if (!quest || quest->opening.empty()) throw wz::Error("Missing archive quest dialogue");
                prompt = quest->opening.front();
            }
            dialogue.open({1, 1, archive::DialogueKind::questAccept, std::move(prompt), {"Accept", "Decline"}});
            const auto field = archive::Field::read(maps, startingField);
            const archive::MapRenderer map(maps, startingField);
            const auto camera = fieldCamera(followCamera(field.spawn, field.spawn, field, 0));
            BeginTextureMode(target);
            ClearBackground({16, 25, 36, 255});
            BeginMode2D(camera); map.draw(camera, 1.25); EndMode2D();
            dialogue.draw({0, 0});
            EndTextureMode();
        } else if (capture == "server_popups_live") {
            archive::PopupWindows windows(assets);
            archive::v95::FieldEntry entry; entry.name = "Server Preview"; entry.level = 30; entry.job = 100;
            entry.hp = 850; entry.maxHp = 1000; entry.mp = 220; entry.maxMp = 300;
            entry.experience = 12345; entry.mesos = 456789;
            for (int i = 0; i < 30; ++i) entry.inventory.push_back({
                static_cast<std::uint8_t>(i < 5 ? 0 : 2), 2, static_cast<std::int16_t>(i + 1),
                static_cast<std::int16_t>(i + 1), static_cast<std::uint32_t>(2000000 + i)});
            entry.skills = {{1001004, 12, 0}, {1001005, 8, 0}};
            entry.cooldowns = {{1001004, 7}};
            entry.quests = {{1020, 1, "2/5", 0}, {1008, 2, "", 123}};
            archive::v95::ConfigState config;
            config.macros.push_back({"Training", false, {1001004, 1001005, 0}});
            windows.refreshServer(entry, &config);
            windows.verify();
            BeginTextureMode(target);
            ClearBackground({16, 25, 36, 255});
            windows.draw({850, 1000, 220, 300, 12345, 15000, 30}, entry.name);
            EndTextureMode();
        } else if (capture == "popups_live") {
            archive::PopupWindows windows(assets);
            archive::SaveGame temporary(":memory:");
            const auto profile = temporary.localProfile();
            if (!temporary.createCharacter(profile, "Popup Preview", archive::StarterCatalog(assets / "Etc.wz").defaults()))
                throw wz::Error("Could not stage popup character");
            const auto character = temporary.characters(profile).front().id;
            for (int i = 1; i <= 30; ++i)
                if (!temporary.addItems(character, 1000 + i, i)) throw wz::Error("Could not stage popup inventory");
            windows.refresh(temporary, character, archive::StarterCatalog(assets / "Etc.wz").defaults());
            windows.verify();
            BeginTextureMode(target);
            ClearBackground({16, 25, 36, 255});
            windows.draw({37, 50, 12, 25, 6, 15, 12}, "Preview Explorer");
            EndTextureMode();
        } else if (capture == "overlays_live" || capture == "overlays_moved_live" ||
                   capture == "overlays_simple_live" || capture == "quest_objectives_live") {
            archive::SaveGame overlaySettings(":memory:");
            if (capture == "overlays_simple_live") overlaySettings.storeServerSetting("minimap_mode", 1);
            archive::FieldOverlays overlays(assets, &overlaySettings);
            overlays.minimap = capture != "quest_objectives_live";
            overlays.quest = capture != "overlays_moved_live";
            overlays.loadMap(maps, startingField);
            const auto map = archive::Field::read(maps, startingField);
            const archive::MapRenderer renderer(maps, startingField);
            if (!overlays.ready() || !overlays.mapReady()) throw wz::Error("Missing field overlay textures");
            const auto camera = cameraFor(map.spawn);
            BeginTextureMode(target);
            ClearBackground({16, 25, 36, 255});
            BeginMode2D(camera);
            renderer.draw(camera, 1.25);
            EndMode2D();
            const auto player = capture == "overlays_moved_live" ?
                archive::Point{(map.left + map.right) / 2, (map.top + map.bottom) / 2} : map.spawn;
            const std::array<std::string, 2> objectives{"Visit the field guide", "Inspect the nearby resident"};
            overlays.draw(map, player, {}, capture == "quest_objectives_live" ?
                std::span<const std::string>(objectives) : std::span<const std::string>{});
            EndTextureMode();
        } else if (capture == "key_config_live") {
            archive::SaveGame temporary(":memory:");
            const auto profile = temporary.localProfile();
            if (!temporary.createCharacter(profile, "Key Preview", {})) throw wz::Error("Could not stage key preview");
            const auto id = temporary.characters(profile).front().id;
            temporary.storeKeyBindings(id, {{KEY_LEFT, 0, 1}, {KEY_RIGHT, 0, 2}, {KEY_UP, 0, 3}, {KEY_DOWN, 0, 4},
                {KEY_J, 0, 5}, {KEY_R, 0, 6}, {KEY_ENTER, 0, 7}, {KEY_F5, 0, 8}, {KEY_I, 0, 9}, {KEY_E, 0, 10},
                {KEY_K, 0, 11}, {KEY_ONE, 1, 1000}, {KEY_TWO, 2, 2000}});
            archive::KeyConfig settings(assets, temporary, id);
            if (settings.keyName(archive::Action::jump) != "J") throw wz::Error("Stored control was not loaded");
            if (!settings.ready()) throw wz::Error("Missing key configuration widgets");
            settings.activate();
            BeginTextureMode(target);
            ClearBackground({16, 25, 36, 255});
            settings.draw();
            EndTextureMode();
        } else if (capture == "hud" || capture == "hud_empty_live" || capture == "hud_full_live") {
            const archive::StatusHud hud(assets / "UI.wz");
            const auto field = archive::Field::read(maps, startingField);
            const archive::MapRenderer map(maps, startingField);
            if (!hud.ready()) throw wz::Error("HUD is missing a widget texture");
            const auto camera = fieldCamera(followCamera(field.spawn, field.spawn, field, 0));
            BeginTextureMode(target);
            ClearBackground({16, 25, 36, 255});
            BeginMode2D(camera);
            map.draw(camera, 1.25);
            map.draw(camera, 1.25, true);
            EndMode2D();
            const auto stats = capture == "hud_empty_live" ? archive::PlayerVitals{0, 50, 0, 25, 0, 15, 12} :
                capture == "hud_full_live" ? archive::PlayerVitals{50, 50, 25, 25, 15, 15, 12} :
                archive::PlayerVitals{37, 50, 12, 25, 6, 15, 12};
            hud.draw(stats, "Preview Explorer", "Beginner");
            EndTextureMode();
        } else {
            archive::SaveGame temporary(":memory:");
            archive::EntryFlow entry(temporary, assets, maps);
            if (capture == "entering_live") entry.prepareEnteringCapture();
            else if (capture == "roster_controls_live") {
                entry.prepareRosterControlsCapture();
                capturePointer = viewport.point({790, 535});
            }
            else if (capture == "delete_pic_live") {
                entry.prepareDeleteCapture();
                capturePointer = viewport.point({365, 296});
                captureHover = true;
            }
            else {
                const bool creation = capture == "char_create_live" || capture == "char_create_compact";
                const bool confirmation = capture == "family_confirm_live";
                entry.prepareCharacterCapture(creation, capture == "family_select_live" || confirmation,
                    confirmation, creationFamily, creationName);
                capturePointer = viewport.point(creation ? Vector2{553, 444} : Vector2{680, 162});
                captureHover = true;
            }
            BeginTextureMode(target);
            entry.drawContent(0.65f, rosterTime);
            EndTextureMode();
        }
        BeginTextureMode(target);
        cursor.draw(capturePointer, {.hover = captureHover, .leftDown = menuPushCapture}, 0.0);
        EndTextureMode();
        auto snapshot = LoadImageFromTexture(target.texture);
        UnloadRenderTexture(target);
        if (!snapshot.data) throw wz::Error("Could not read back title capture");
        ImageFlipVertical(&snapshot);
        std::filesystem::create_directories(std::filesystem::path("build") / "screenshots");
        const auto file = "build/screenshots/" + std::string(captureName) + ".png";
        const bool written = ExportImage(snapshot, file.c_str());
        UnloadImage(snapshot);
        if (!written) throw wz::Error("Could not write title screenshot");
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--screenshot-test" && !capture.starts_with("world_entry") && capture != "explorer_start_live" && capture != "combat_live" && capture != "cursor_live" && capture != "cursor_hover_live" && capture != "cursor_pressed_live" && capture != "cursor_released_live" && capture != "cursor_carry_live") {
        archive::captureUiScreen(std::filesystem::path("assets") / "UI.wz", argv[2],
            std::filesystem::path("build") / "screenshots");
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--verify-ui-textures") {
        archive::verifyUiTextures(std::filesystem::path("assets") / "UI.wz");
        return 0;
    }
#endif
#ifdef OTONO_PRODUCTION_CLIENT
    const auto assets = std::filesystem::path("assets") / "Map.wz";
    const wz::WzArchive wz(assets, 95);
    const auto config = archive::ServerConfig::load("config.lua");
    const Window window(false, 1100, 700);
    SetTargetFPS(60);
    archive::FieldAudio audio(assets.parent_path() / "Sound.wz", true);
    const archive::FieldCursor fieldCursor(assets.parent_path() / "UI.wz");
    archive::EntryFlow entry(assets.parent_path(), wz, config.v95Host, config.v95Port);
    HideCursor();
    if (!entry.run(audio, fieldCursor)) return 0;
    entry.showEntering(fieldCursor);
    auto gateway = entry.takeGateway();
    if (!gateway) throw std::runtime_error("World entry requires an active v95 server session");
    const auto selected = entry.selected();
    const archive::StatusHud hud(assets.parent_path() / "UI.wz");
    const archive::CharacterRenderer character(assets.parent_path(), selected.look);
    auto digits = std::to_string(gateway->fieldEntry().map);
    digits.insert(0, 9 - digits.size(), '0');
    std::string currentField = "Map/Map" + digits.substr(0, 1) + "/" + digits + ".img";
    auto field = archive::Field::read(wz, currentField);
    auto guide = std::make_unique<archive::FieldGuide>(field);
    guide->loadNames(assets.parent_path() / "String.wz");
    archive::InMemoryTransport transport;
    auto initialVitals = selected.startingVitals.value_or(config.startingVitals);
    const auto& fieldEntry = gateway->fieldEntry();
    initialVitals.hp = static_cast<int>(fieldEntry.hp);
    initialVitals.maxHp = static_cast<int>(fieldEntry.maxHp);
    initialVitals.mp = static_cast<int>(fieldEntry.mp);
    initialVitals.maxMp = static_cast<int>(fieldEntry.maxMp);
    initialVitals.level = fieldEntry.level;
    initialVitals.experience = static_cast<int>(fieldEntry.experience);
    archive::ClientFieldSimulation simulation(field, initialVitals);
    const auto portal = fieldEntry.portal;
    simulation.restore(portal < field.portals.size() ? field.portals[portal].position : field.spawn);
    auto renderer = std::make_unique<archive::MapRenderer>(wz, currentField);
    audio.change(field.bgm);
    archive::MobRenderer mobRenderer;
    const auto npcFile = assets.parent_path() / "Npc.wz";
    auto npcs = std::make_unique<archive::NpcRenderer>(npcFile, field, *guide);
    archive::runServerFieldLoop({*gateway, wz, assets.parent_path(), npcFile, field, currentField,
        guide, renderer, npcs, simulation, transport, audio, fieldCursor, character, mobRenderer, hud,
        selected.name, [&](const archive::ServerFieldRenderState& state) {
            draw(state.field, state.player, false, nullptr, nullptr, state.renderer, state.character,
                state.mobRenderer, state.mobCatalog, state.mobs, state.npcs, state.hud, state.flipped,
                state.view, state.characterName, nullptr, nullptr, nullptr, &state.dropRenderer,
                &state.drops, false, &state.serverNpcs, &state.serverUsers, state.attacking);
        }});
    return 0;
#else
    const bool cursorCapture = capture == "cursor_live" || capture == "cursor_hover_live" ||
        capture == "cursor_pressed_live" || capture == "cursor_released_live" || capture == "cursor_carry_live";
    const bool combatCapture = capture == "combat_live";
    const bool movementCapture = capture == "world_entry_left_live" ||
        capture == "world_entry_right_live" || capture == "world_entry_edge_live";
    const bool explorerStartCapture = capture == "explorer_start_live";
    const bool landingCapture = capture == "world_entry_live" || movementCapture || cursorCapture || combatCapture ||
        explorerStartCapture;
    const bool smoke = landingCapture || (argc == 4 && std::string_view(argv[1]) == "--smoke");
    if (argc != 1 && !smoke)
        throw std::runtime_error("Usage: Otono [--dump-ui-schema | --screenshot-test SCREEN | --smoke MAP_WZ SAVE_DB]");
    const auto assets = smoke && !landingCapture ? std::filesystem::path(argv[2]) : std::filesystem::path("assets") / "Map.wz";
    const auto database = landingCapture ? std::filesystem::path(":memory:")
        : smoke ? std::filesystem::path(argv[3]) : std::filesystem::path("savegame.db");

    const wz::WzArchive wz(assets, 95);
    auto save = smoke ? std::make_unique<archive::SaveGame>(database) : nullptr;
    const auto config = smoke ? archive::ServerConfig{} : archive::ServerConfig::load("config.lua");

    const Window window(smoke, landingCapture && compact ? 800 : 1100,
        landingCapture && compact ? 600 : 700);
    SetTargetFPS(60);
    archive::FieldAudio audio(assets.parent_path() / "Sound.wz", !smoke);
    const archive::FieldCursor fieldCursor(assets.parent_path() / "UI.wz");
    archive::SavedCharacter selected{};
    std::unique_ptr<archive::v95::Gateway> remoteGateway;
    if (smoke) {
        archive::SaveGame testEntry(":memory:");
        archive::EntryFlow entry(testEntry, assets.parent_path(), wz);
        if (!audio.verify(entry.loginMusic())) throw wz::Error("Could not decode archived login music");
        if (!landingCapture && !audio.verifyEntrySounds()) throw wz::Error("Could not decode archived entry UI sounds");
        if (landingCapture) entry.prepareEnteringCapture();
        else entry.smoke();
        selected = entry.selected();
    } else {
        archive::EntryFlow entry(assets.parent_path(), wz, config.v95Host, config.v95Port);
        HideCursor();
        if (!entry.run(audio, fieldCursor)) return 0;
        entry.showEntering(fieldCursor);
        selected = entry.selected();
        remoteGateway = entry.takeGateway();
        if (!remoteGateway) throw std::runtime_error("World entry requires an active v95 server session");
    }
    const archive::StatusHud hud(assets.parent_path() / "UI.wz");
    if (smoke && !hud.ready()) throw std::runtime_error("Expected archived status HUD textures");
    const archive::CharacterRenderer character(assets.parent_path(), selected.look);
    if (smoke && character.partCount() < 5) throw std::runtime_error("Expected a layered character from the archive");
    std::string currentField = config.startingImage();
    if (remoteGateway) {
        auto digits = std::to_string(remoteGateway->fieldEntry().map); digits.insert(0, 9 - digits.size(), '0');
        currentField = "Map/Map" + digits.substr(0, 1) + "/" + digits + ".img";
    }
    if (combatCapture) currentField = "Map/Map1/105020500.img";
    if (explorerStartCapture) currentField = "Map/Map0/000000000.img";
    const auto location = smoke || remoteGateway ? std::optional<archive::SavedLocation>{} : save->location(selected.id);
    const bool locationAvailable = location && wz.root().image(location->image);
    if (locationAvailable) currentField = location->image;
    auto field = archive::Field::read(wz, currentField);
    auto guide = std::make_unique<archive::FieldGuide>(field);
    guide->loadNames(assets.parent_path() / "String.wz");
    archive::InMemoryTransport transport;
    const auto mobFile = assets.parent_path() / "Mob.wz";
    const auto storedProgress = remoteGateway ? std::optional<archive::CharacterProgress>{} : save->progress(selected.id);
    auto initialVitals = storedProgress ? storedProgress->vitals : selected.startingVitals.value_or(config.startingVitals);
    if (remoteGateway) { const auto& entry=remoteGateway->fieldEntry(); initialVitals.hp=static_cast<int>(entry.hp);initialVitals.maxHp=static_cast<int>(entry.maxHp);initialVitals.mp=static_cast<int>(entry.mp);initialVitals.maxMp=static_cast<int>(entry.maxMp);initialVitals.level=entry.level;initialVitals.experience=static_cast<int>(entry.experience); }
    archive::ClientFieldSimulation clientSimulation(field, initialVitals);
    if (remoteGateway) {
        const auto portal=remoteGateway->fieldEntry().portal;
        const auto position=portal<field.portals.size()?field.portals[portal].position:field.spawn;
        clientSimulation.restore(position);
    }
    auto renderer = std::make_unique<archive::MapRenderer>(wz, currentField);
    if (smoke && !audio.verify(field.bgm)) throw wz::Error("Could not decode archived field BGM and effects");
    audio.change(field.bgm);
    if (smoke && renderer->size() == 0)
        throw std::runtime_error("Expected archived map Canvas data");
    if (smoke && !explorerStartCapture && renderer->animatedCount() == 0)
        throw std::runtime_error("Expected animated map Canvas data");
    archive::MobRenderer mobRenderer;
    const auto npcFile = assets.parent_path() / "Npc.wz";
    auto npcs = std::make_unique<archive::NpcRenderer>(npcFile, field, *guide);
    if (remoteGateway) {
        archive::runServerFieldLoop({*remoteGateway, wz, assets.parent_path(), npcFile, field, currentField,
            guide, renderer, npcs, clientSimulation, transport, audio, fieldCursor, character, mobRenderer, hud,
            selected.name, [&](const archive::ServerFieldRenderState& state) {
                draw(state.field, state.player, false, nullptr, nullptr, state.renderer, state.character,
                    state.mobRenderer, state.mobCatalog, state.mobs, state.npcs, state.hud, state.flipped,
                    state.view, state.characterName, nullptr, nullptr, nullptr, &state.dropRenderer,
                    &state.drops, false, &state.serverNpcs, &state.serverUsers, state.attacking);
            }});
        return 0;
    }
    if (!smoke) throw std::logic_error("Local authoritative gameplay is test-only");
    std::uint32_t dropRoll = 0;
    archive::WorldServer::CombatServices combat{
        [&](std::string_view species) { return save->mobDrop(species, dropRoll++); },
        [&](std::int32_t item) { return save->addItems(selected.id, item, 1); }};
    archive::WorldServer world(field, transport, &wz, mobFile, initialVitals, std::move(combat),
        assets.parent_path() / "Skill.wz");
    if (locationAvailable) world.restore(location->position);
    if (smoke) {
        for (int i = 0; i < 180; ++i) world.tick();
        if (combatCapture) {
            const auto actor = std::ranges::find_if(world.field().actors, [](const auto& candidate) { return !candidate.npc; });
            if (actor == world.field().actors.end()) throw wz::Error("No mob for combat capture");
            save->storeMobDrop(actor->id, 2000000, 1'000'000);
            if (!world.restore({actor->position.x - 20, actor->position.y})) throw wz::Error("Could not stage combat capture");
            for (int i = 0; i < 10000 && transport.drops().empty(); ++i) {
                archive::Input attack; attack.attack = true; transport.send(attack); world.tick();
            }
            if (transport.drops().empty()) throw wz::Error("Combat capture produced no drop");
        }
        if (capture == "world_entry_left_live" || capture == "world_entry_right_live") {
            archive::Input movement;
            movement.horizontal = capture == "world_entry_right_live" ? 1 : -1;
            for (int i = 0; i < 90; ++i) {
                transport.send(movement);
                world.tick();
            }
        } else if (capture == "world_entry_edge_live") {
            const auto edge = std::max_element(field.footholds.begin(), field.footholds.end(),
                [](const auto& left, const auto& right) {
                    return std::max(left.left.x, left.right.x) < std::max(right.left.x, right.right.x);
                });
            if (edge == field.footholds.end()) throw std::runtime_error("No foothold for edge capture");
            const auto edgeLeft = std::min(edge->left.x, edge->right.x);
            const auto edgeRight = std::max(edge->left.x, edge->right.x);
            const auto x = std::clamp(edgeRight - 8, edgeLeft, edgeRight);
            if (!world.restore({x, edge->surface(x) - 1}))
                throw std::runtime_error("Could not stage the field-edge capture");
            for (int i = 0; i < 30; ++i) world.tick();
        }
        const auto player = transport.snapshot();
        if (!player.ground) throw std::runtime_error("Spawn did not land on a foothold");
        if (landingCapture) {
            const auto target = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());
            if (!target.id) throw wz::Error("Could not allocate world entry capture");
            const auto view = fieldCamera(followCamera(player.position, player.position, field, 0));
            const archive::KeyConfig bindings(assets.parent_path(), *save, selected.id);
            archive::FieldOverlays overlays(assets.parent_path());
            overlays.loadMap(wz, currentField);
            archive::DropRenderer drops(assets.parent_path() / "Item.wz");
            BeginTextureMode(target);
            draw(field, player, false, nullptr, nullptr, *renderer, character, mobRenderer,
                world.mobCatalog(), transport.mobs(), *npcs, hud, capture == "world_entry_right_live", view, selected.name,
                &bindings, &overlays, nullptr, &drops, &transport.drops(), false);
            if (combatCapture && !drops.ready(2'000'000)) throw wz::Error("Combat drop icon did not load from Item.wz");
            if (cursorCapture) {
                Vector2 pointer{GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};
                const bool hover = capture != "cursor_live" && capture != "cursor_carry_live";
                if (hover) {
                    const auto actor = std::ranges::find_if(field.actors, [&](const auto& candidate) {
                        if (!candidate.npc) return false;
                        const auto screen = GetWorldToScreen2D(markerCenter(candidate), view);
                        return NpcClicks::targetAt(field, view, screen, 0, npcs.get()) == &candidate;
                    });
                    if (actor == field.actors.end()) throw wz::Error("No visible NPC for cursor capture");
                    pointer = GetWorldToScreen2D(markerCenter(*actor), view);
                }
                // Preview a held object until live gameplay provides an object-drag interaction.
                const bool carry = capture == "cursor_carry_live";
                fieldCursor.draw(pointer, {.hover = hover, .leftDown = carry || capture == "cursor_pressed_live",
                    .carryingWorldObject = carry}, 0.0);
            }
            EndTextureMode();
            auto image = LoadImageFromTexture(target.texture);
            UnloadRenderTexture(target);
            if (!image.data) throw wz::Error("Could not read back world entry capture");
            ImageFlipVertical(&image);
            std::filesystem::create_directories(std::filesystem::path("build") / "screenshots");
            const auto file = "build/screenshots/" + std::string(captureName) + ".png";
            const auto written = ExportImage(image, file.c_str());
            UnloadImage(image);
            if (!written) throw wz::Error("Could not write world entry screenshot");
            return 0;
        }
        const auto confined = followCamera(player.position, {-1e8, 1e8}, field, 1.0);
        if (confined.x < field.left || confined.x > field.right ||
            confined.y < field.top || confined.y > field.bottom)
            throw std::runtime_error("Camera escaped the archive viewport bounds");
        const auto firstNpc = std::find_if(field.actors.begin(), field.actors.end(),
            [](const auto& actor) { return actor.npc; });
        if (firstNpc == field.actors.end() || guide->nearby(firstNpc->position) != &*firstNpc)
            throw std::runtime_error("No inspectable NPC in the starting map");
        const archive::Point distant{firstNpc->position.x - 160, firstNpc->position.y};
        if (guide->nearby(distant) == &*firstNpc)
            throw std::runtime_error("Click test NPC is inside keyboard inspection range");
        const auto camera = cameraFor(distant);
        const auto marker = GetWorldToScreen2D(markerCenter(*firstNpc), camera);
        NpcClicks clicks;
        if (clicks.click(field, camera, marker, 1.0) ||
            clicks.click(field, camera, marker, 2.0) ||
            clicks.click(field, camera, marker, 2.2) != &*firstNpc)
            throw std::runtime_error("Distant NPC double-click inspection failed");
        if (!npcs->hasSprite(*firstNpc)) throw std::runtime_error("Expected an archived NPC stand frame");
        const auto sprite = npcs->bounds(*firstNpc, 3.0);
        const auto center = GetWorldToScreen2D({sprite.x + sprite.width / 2, sprite.y + sprite.height / 2}, camera);
        if (clicks.click(field, camera, center, 3.0, npcs.get()) ||
            clicks.click(field, camera, center, 3.1, npcs.get()) != &*firstNpc)
            throw std::runtime_error("Double-clicking the NPC sprite did not inspect it");
        const auto details = guide->details(*firstNpc);
        std::cout << "NPC inspection: " << details.name << '\n';
        draw(field, player, false, &*firstNpc, &details, *renderer, character, mobRenderer, world.mobCatalog(), transport.mobs(), *npcs, hud);

        const auto source = std::find_if(field.portals.begin(), field.portals.end(), [](const auto& portal) {
            return portal.type != 0 && !portal.targetName.empty() && portal.targetMap < 999999999;
        });
        if (source == field.portals.end() || !world.restore(source->position))
            throw std::runtime_error("Could not reach archived portal");
        archive::Input enter;
        enter.usePortal = true;
        transport.send(enter);
        world.tick();
        const auto destination = transport.receiveZone();
        if (!destination) throw std::runtime_error("No zone change from archived portal");
        const archive::MapRenderer destinationRenderer(wz, destination->image);
        archive::FieldGuide destinationGuide(world.field());
        destinationGuide.loadNames(assets.parent_path() / "String.wz");
        const archive::NpcRenderer destinationNpcs(npcFile, world.field(), destinationGuide);
        if (!destinationRenderer.size()) throw std::runtime_error("No sprites loaded in the destination zone");
        draw(world.field(), transport.snapshot(), false, nullptr, nullptr, destinationRenderer,
            character, mobRenderer, world.mobCatalog(), transport.mobs(), destinationNpcs, hud);

        const auto specimenField = archive::Field::read(wz, "Map/Map1/105020500.img");
        archive::InMemoryTransport specimenTransport;
        archive::WorldServer specimen(specimenField, specimenTransport, &wz, mobFile);
        specimen.tick();
        if (specimenTransport.mobs().empty()) throw std::runtime_error("No server mob snapshot to draw");
        BeginDrawing();
        ClearBackground(BLACK);
        BeginMode2D(cameraFor(specimenTransport.mobs().front().position));
        const auto drawn = mobRenderer.draw(specimen.mobCatalog(), specimenTransport.mobs(), GetTime());
        EndMode2D();
        EndDrawing();
        if (!drawn) throw std::runtime_error("Mob renderer did not draw any server snapshots");
        save->store(startingField, player.position);
        const auto saved = archive::SaveGame(database).load(startingField);
        if (!saved || saved->x != player.position.x || saved->y != player.position.y)
            throw std::runtime_error("Saved position did not survive reopening SQLite");
        return 0;
    }

    archive::KeyConfig bindings(assets.parent_path(), *save, selected.id);
    archive::FieldOverlays overlays(assets.parent_path(), save.get());
    overlays.loadMap(wz, currentField);
    archive::PopupWindows popups(assets.parent_path());
    archive::DropRenderer dropRenderer(assets.parent_path() / "Item.wz");
    popups.refresh(*save, selected.id, selected.look,
        storedProgress ? storedProgress->weaponUpgrade : 0,
        storedProgress ? storedProgress->skillLevel : 1);
    archive::DialogueWindow dialogue(assets.parent_path() / "UI.wz");
    archive::QuestEngine quests(assets.parent_path() / "Quest.wz");
    const auto fieldQuest = quests.definition(1020);
    enum class QuestReply { start, finish };
    std::optional<QuestReply> questReply;
    constexpr std::uint64_t questSession = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t questSequence = 0;
    archive::ScriptCharacter scriptCharacter{.id = selected.id, .map = currentField};
    std::unique_ptr<archive::GameplayScript> script;
    double elapsed = 0;
    bool saved = false;
    std::optional<archive::NpcDetails> inspected;
    NpcClicks clicks;
    bool flipped = false;
    auto previousPlayer = transport.snapshot();
    auto viewCenter = followCamera(previousPlayer.position, previousPlayer.position, world.field(), 0);
    while (!WindowShouldClose()) {
        if (script && script->active()) script->update();
        if (questReply) if (auto reply = transport.receiveDialogueReply()) {
            if (reply->session == questSession && reply->sequence == questSequence) {
                if (!reply->cancelled && reply->selection == 1 && fieldQuest) {
                    if (*questReply == QuestReply::start)
                        quests.start(*save, selected.id, *fieldQuest, transport.snapshot().vitals.level);
                    else quests.turnIn(*save, selected.id, *fieldQuest);
                }
                questReply.reset();
            }
        }
        if (auto prompt = transport.receiveDialogue()) dialogue.open(std::move(*prompt));
        if (script && !script->active() && !dialogue.open()) script.reset();
        const bool editing = bindings.open();
        if (editing) bindings.update();
        else if (bindings.pressed(archive::Action::bindings)) bindings.activate();
        const bool blockInput = editing || bindings.open() || dialogue.open();
        const auto hit = [&](archive::Action action) { return !blockInput && bindings.pressed(action); };
        const auto held = [&](archive::Action action) { return !blockInput && bindings.down(action); };
        archive::Input input;
        input.horizontal = static_cast<int>(held(archive::Action::right)) - static_cast<int>(held(archive::Action::left));
        if (input.horizontal) flipped = input.horizontal > 0;
        input.jump = hit(archive::Action::jump);
        input.vertical = static_cast<int>(held(archive::Action::down)) - static_cast<int>(held(archive::Action::up));
        input.reset = hit(archive::Action::reset);
        input.usePortal = hit(archive::Action::portal);
        input.attack = hit(archive::Action::attack);
        input.skill = hit(archive::Action::combatSkill);
        input.pickup = hit(archive::Action::pickup);
        transport.send(input);

        audio.update();
        const auto frameTime = std::clamp(static_cast<double>(GetFrameTime()), 0.0, 0.25);
        elapsed += frameTime;
        while (elapsed >= archive::Simulation::stepSeconds) {
            previousPlayer = transport.snapshot();
            world.tick();
            if (previousPlayer.ground && transport.snapshot().vy < -120) audio.jump();
            elapsed -= archive::Simulation::stepSeconds;
        }
        if (auto zone = transport.receiveZone()) {
            if (script) script->cancel();
            script.reset();
            questReply.reset();
            dialogue.close();
            currentField = std::move(zone->image);
            scriptCharacter.map = currentField;
            overlays.loadMap(wz, currentField);
            previousPlayer = transport.snapshot();
            viewCenter = followCamera(previousPlayer.position, previousPlayer.position, world.field(), 0);
            audio.change(world.field().bgm);
            audio.portal();
            mobRenderer = archive::MobRenderer{};
            renderer = std::make_unique<archive::MapRenderer>(wz, currentField);
            guide = std::make_unique<archive::FieldGuide>(world.field());
            guide->loadNames(assets.parent_path() / "String.wz");
            npcs = std::make_unique<archive::NpcRenderer>(npcFile, world.field(), *guide);
            inspected.reset();
            clicks.reset();
        }
        if (hit(archive::Action::save)) {
            save->storeLocation(selected.id, currentField, transport.snapshot().position);
            const auto vitals = transport.snapshot().vitals;
            save->storeProgress(selected.id, {vitals, std::max(storedProgress ? storedProgress->weaponUpgrade : 0, vitals.level - 1),
                std::max(storedProgress ? storedProgress->skillLevel : 1, vitals.level)});
            saved = true;
        } else if (input.horizontal || input.jump || input.reset) {
            saved = false;
        }
        auto player = transport.snapshot();
        if (input.reset) previousPlayer = player;
        const auto alpha = std::clamp(elapsed / archive::Simulation::stepSeconds, 0.0, 1.0);
        player.position = archive::interpolatePosition(previousPlayer.position, player.position, alpha);
        viewCenter = followCamera(viewCenter, player.position, world.field(), frameTime);
        const auto view = fieldCamera(viewCenter);
        const auto* nearby = guide->nearby(player.position);
        if (input.reset) {
            inspected.reset();
            clicks.reset();
        }
        if (hit(archive::Action::minimap)) overlays.minimap = !overlays.minimap;
        if (hit(archive::Action::questHelper)) overlays.quest = !overlays.quest;
        if (hit(archive::Action::inventory)) {
            const auto vitals = transport.snapshot().vitals;
            popups.refresh(*save, selected.id, selected.look,
                std::max(storedProgress ? storedProgress->weaponUpgrade : 0, vitals.level - 1),
                std::max(storedProgress ? storedProgress->skillLevel : 1, vitals.level));
            popups.toggle(archive::Popup::inventory);
            inspected.reset();
            clicks.reset();
        }
        if (hit(archive::Action::equipment)) popups.toggle(archive::Popup::equipment);
        if (hit(archive::Action::stats)) popups.toggle(archive::Popup::stats);
        if (hit(archive::Action::skills)) popups.toggle(archive::Popup::skills);
        if (hit(archive::Action::questLog)) popups.toggle(archive::Popup::questLog);
        const bool dialogueHover = dialogue.pointer(GetMousePosition(), IsMouseButtonPressed(MOUSE_BUTTON_LEFT),
            IsMouseButtonReleased(MOUSE_BUTTON_LEFT), transport);
        overlays.pointer(GetMousePosition(), !blockInput && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        const bool popupHover = !blockInput && popups.pointer(GetMousePosition(),
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT), IsMouseButtonDown(MOUSE_BUTTON_LEFT),
            IsMouseButtonReleased(MOUSE_BUTTON_LEFT), GetMouseWheelMove());

        if (!blockInput && !popupHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            const auto cursor = GetMousePosition();
            if (overlays.contains(cursor) || (inspected && CheckCollisionPointRec(cursor, inspectionPanel()))) {
                clicks.reset();
            } else if (const auto* clicked = clicks.click(world.field(), view, cursor, GetTime(), npcs.get())) {
                inspected = guide->details(*clicked);
                if (guide->nearby(player.position) == clicked) {
                    const auto npc = std::stoi(clicked->id);
                    const auto state = fieldQuest ? save->questState(selected.id, fieldQuest->id) : 0;
                    if (fieldQuest && state == 0 && npc == fieldQuest->startNpc &&
                        quests.canStart(*save, selected.id, *fieldQuest, player.vitals.level)) {
                        questReply = QuestReply::start; ++questSequence;
                        transport.publishDialogue({questSession, questSequence, archive::DialogueKind::questAccept,
                            fieldQuest->opening.front(), {"Yes", "No"}});
                    } else if (fieldQuest && state == 1 && npc == fieldQuest->endNpc) {
                        questReply = QuestReply::finish; ++questSequence;
                        transport.publishDialogue({questSession, questSequence, archive::DialogueKind::questAccept,
                            fieldQuest->completion.front(), {"Yes", "No"}});
                    } else {
                        auto path = std::filesystem::path("scripts") / "npc" / (clicked->id + ".lua");
                        if (!std::filesystem::is_regular_file(path)) path = std::filesystem::path("scripts") / "npc" / "1000.lua";
                        auto candidate = std::make_unique<archive::GameplayScript>(transport, scriptCharacter);
                        if (candidate->start(path)) script = std::move(candidate);
                    }
                }
            }
        }
        if (hit(archive::Action::inspect)) {
            if (inspected) inspected.reset();
            else if (nearby) {
                inspected = guide->details(*nearby);
            }
        }
        BeginDrawing();
        draw(world.field(), player, saved, nearby, inspected ? &*inspected : nullptr, *renderer, character,
            mobRenderer, world.mobCatalog(), transport.mobs(), *npcs, hud, flipped, view, selected.name,
            &bindings, &overlays, &popups, &dropRenderer, &transport.drops(), false);
        dialogue.draw(GetMousePosition());
        if (IsCursorOnScreen()) {
            const auto mouse = GetMousePosition();
            const auto seconds = GetTime();
            const bool hover = !blockInput && !popupHover && !overlays.contains(mouse) &&
                !(inspected && CheckCollisionPointRec(mouse, inspectionPanel())) &&
                NpcClicks::targetAt(world.field(), view, mouse, seconds, npcs.get());
            fieldCursor.drawPointer(hover || popupHover || dialogueHover);
        }
        EndDrawing();
    }
    ShowCursor();
    save->storeLocation(selected.id, currentField, transport.snapshot().position);
    const auto finalVitals = transport.snapshot().vitals;
    save->storeProgress(selected.id, {finalVitals,
        std::max(storedProgress ? storedProgress->weaponUpgrade : 0, finalVitals.level - 1),
        std::max(storedProgress ? storedProgress->skillLevel : 1, finalVitals.level)});
    return 0;
#endif
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
