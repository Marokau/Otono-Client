#pragma once

#include "CharacterRenderer.hpp"
#include "ClientFieldSimulation.hpp"
#include "DropRenderer.hpp"
#include "DialogueWindow.hpp"
#include "FieldAudio.hpp"
#include "FieldCursor.hpp"
#include "FieldGuide.hpp"
#include "KeyConfig.hpp"
#include "MapRenderer.hpp"
#include "MobRenderer.hpp"
#include "NpcRenderer.hpp"
#include "StatusHud.hpp"
#include "MobCatalog.hpp"
#include "physics/ServerMovement.hpp"
#include "net/V95Gateway.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace archive {

struct RemoteVisual {
    Player player;
    bool flipped{};
    std::unique_ptr<CharacterRenderer> renderer;
};

struct ServerFieldRenderState {
    const Field& field;
    const Player& player;
    const MapRenderer& renderer;
    const CharacterRenderer& character;
    MobRenderer& mobRenderer;
    const MobCatalog* mobCatalog;
    const std::vector<MobSnapshot>& mobs;
    const NpcRenderer& npcs;
    const StatusHud& hud;
    bool flipped;
    bool attacking;
    Camera2D view;
    std::string_view characterName;
    const DropRenderer& dropRenderer;
    const std::vector<DropSnapshot>& drops;
    const std::vector<FieldActor>& serverNpcs;
    const std::unordered_map<std::uint32_t, RemoteVisual>& serverUsers;
};

struct ServerFieldLoopContext {
    v95::Gateway& gateway;
    const wz::WzArchive& wz;
    std::filesystem::path assetsDirectory;
    std::filesystem::path npcFile;
    Field& field;
    std::string& currentField;
    std::unique_ptr<FieldGuide>& guide;
    std::unique_ptr<MapRenderer>& renderer;
    std::unique_ptr<NpcRenderer>& npcs;
    ClientFieldSimulation& simulation;
    InMemoryTransport& transport;
    FieldAudio& audio;
    const FieldCursor& fieldCursor;
    const CharacterRenderer& character;
    MobRenderer& mobRenderer;
    const StatusHud& hud;
    std::string_view characterName;
    std::function<void(const ServerFieldRenderState&)> render;
};

void runServerFieldLoop(ServerFieldLoopContext context);

}
