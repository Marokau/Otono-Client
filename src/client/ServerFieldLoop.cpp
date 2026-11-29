#include "ServerFieldLoop.hpp"

#include "WorldCamera.hpp"
#include "FieldOverlays.hpp"
#include "PopupWindows.hpp"
#include "PortalRenderer.hpp"
#include "QuestMarkerRenderer.hpp"
#include "quest/QuestCatalog.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <ranges>
#include <set>

namespace archive {
namespace {

Point followCamera(Point previous, Point target, const Field& field, double delta) {
    return followGameplayCamera(previous, target, field, delta, GetScreenWidth(),
        std::max(0, GetScreenHeight() - 74));
}

Camera2D fieldCamera(Point target) {
    Camera2D camera{
        {static_cast<float>(GetScreenWidth()) / 2, static_cast<float>(GetScreenHeight()) / 2},
        {static_cast<float>(target.x), static_cast<float>(target.y)}, 0, 1};
    camera.offset.y = static_cast<float>(std::max(0, GetScreenHeight() - 74)) / 2;
    return camera;
}

std::int16_t clamp16(double value) {
    return static_cast<std::int16_t>(std::clamp(std::lround(value), -32768L, 32767L));
}

std::optional<double> footholdSurface(const Field& field, int footholdId, double x) {
    const auto found = std::ranges::find(field.footholds, footholdId, &Foothold::id);
    if (found == field.footholds.end() || found->left.x >= found->right.x ||
        x < found->left.x || x > found->right.x)
        return std::nullopt;
    return found->surface(x);
}

const FieldActor* archivedNpc(const Field& field, std::uint32_t templateId) {
    const auto matches = [&](const FieldActor& actor) {
        if (!actor.npc || actor.id.empty() || actor.id.find_first_not_of("0123456789") != std::string::npos)
            return false;
        const auto first = actor.id.find_first_not_of('0');
        const auto digits = first == std::string::npos ? std::string_view("0") : std::string_view(actor.id).substr(first);
        std::uint32_t value{};
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        return error == std::errc{} && end == digits.data() + digits.size() && value == templateId;
    };
    const auto found = std::ranges::find_if(field.actors, matches);
    return found == field.actors.end() ? nullptr : &*found;
}

std::optional<std::string> fieldImageName(std::uint32_t mapId) {
    auto digits = std::to_string(mapId);
    if (digits.size() > 9) return std::nullopt;
    digits.insert(0, 9 - digits.size(), '0');
    return "Map/Map" + digits.substr(0, 1) + "/" + digits + ".img";
}

}

void runServerFieldLoop(ServerFieldLoopContext context) {
    SetExitKey(KEY_NULL);
    DropRenderer serverDropRenderer(context.assetsDirectory / "Item.wz");
    PortalRenderer portalRenderer(context.assetsDirectory / "Map.wz");
    QuestMarkerRenderer questMarkers(context.assetsDirectory / "UI.wz");
    auto activeServerMap = context.gateway.fieldEntry().map;
    double explorerIntroTransferRetryAt = 0;
    ServerMovementState movement(context.simulation.player());
    auto viewCenter = movement.predicted().position;
    double elapsed = 0;
    double movementElapsed = 0;
    struct MobControlResponse { std::int16_t sequence{}; double nextAt{}; };
    std::unordered_map<std::uint32_t, MobControlResponse> mobControlResponses;
    double portalCooldown = 0;
    bool flipped = false;
    double attackUntil = 0;
    std::vector<FieldActor> serverNpcs;
    std::vector<std::uint32_t> serverNpcObjects;
    std::set<std::string> loadedNpcTemplates;
    double npcRequestCooldown = 0;
    std::vector<MobSnapshot> serverMobs;
    std::vector<DropSnapshot> serverDrops;
    std::unordered_map<std::uint32_t, RemoteVisual> serverUsers;
    FieldOverlays overlays(context.assetsDirectory);
    overlays.loadMap(context.wz, context.currentField);
    PopupWindows popups(context.assetsDirectory);
    KeyConfig keys(context.assetsDirectory);
    DialogueWindow dialogue(context.assetsDirectory / "UI.wz");
    QuestCatalog questCatalog(context.assetsDirectory / "Quest.wz", context.assetsDirectory / "String.wz");
    MobCatalog serverMobCatalog;
    serverMobCatalog.load(context.assetsDirectory / "Mob.wz", context.field);
    std::optional<std::uint8_t> activeDialogueType;
    struct PendingQuest { std::uint16_t id{}; std::uint32_t npc{}; bool completion{}; };
    std::optional<PendingQuest> pendingQuest;
    struct NpcMenuRequest { std::uint32_t npc{}; std::int16_t x{}, y{}; double openedAt{}; };
    std::optional<NpcMenuRequest> npcMenuRequest;
    std::vector<PendingQuest> npcMenuChoices;
    bool localNpcMenu = false;
    const auto completionReady = [&](const QuestDefinition& definition) {
        for (const auto& [itemId, count] : definition.completionItems) {
            std::int32_t owned = 0;
            for (const auto& item : context.gateway.fieldEntry().inventory)
                if (item.itemId == static_cast<std::uint32_t>(itemId)) owned += item.quantity;
            if (owned < count) return false;
        }
        // Mob progress is stored in the server-owned quest record value and is
        // deliberately not guessed until that encoding is decoded.
        return definition.completionMobs.empty();
    };
    std::string questFeedback;
    double questFeedbackUntil = 0;
    std::uint64_t dialogueSequence = 0;
    bool showFootholds = false;
    popups.refreshServer(context.gateway.fieldEntry(), &context.gateway.configState(), &questCatalog);

    while (!WindowShouldClose()) {
        (void)context.gateway.pollChannel();
        // Map 0 is the Explorer goAdventure staging field. The stock client requests
        // map 10000 when its direction effect completes; complete that server-approved
        // transition immediately until the direction-effect renderer is implemented.
        // Do not make the map-0 escape a one-shot request. The native direction
        // effect can issue it after the field has settled; Standalone has no
        // such effect yet, and an early/lost request otherwise strands a newly
        // created Explorer on the scenery-free staging field. Retry at a
        // bounded rate until SetField authoritatively confirms the transition.
        if (activeServerMap == 0 && GetTime() >= explorerIntroTransferRetryAt) {
            context.gateway.sendTransferField(10000);
            explorerIntroTransferRetryAt = GetTime() + 1.0;
        }
        const auto& serverEntry = context.gateway.fieldEntry();
        if (!dialogue.open()) if (const auto& message = context.gateway.scriptMessage(); message) {
            npcMenuRequest.reset();
            localNpcMenu = false;
            auto kind = DialogueKind::say;
            if (message->type == 2) kind = DialogueKind::yesNo;
            if (message->type == 13) kind = DialogueKind::questAccept;
            else if (message->type == 5) kind = DialogueKind::menu;
            std::vector<std::string> options;
            auto promptText = message->text;
            if (kind == DialogueKind::menu) {
                std::size_t at = 0;
                const auto firstOption = message->text.find("#L");
                if (firstOption != std::string::npos) promptText.resize(firstOption);
                while ((at = message->text.find("#L", at)) != std::string::npos) {
                    const auto label = message->text.find('#', at + 2);
                    const auto end = label == std::string::npos ? std::string::npos : message->text.find("#l", label + 1);
                    if (label == std::string::npos || end == std::string::npos) break;
                    options.push_back(message->text.substr(label + 1, end - label - 1));
                    at = end + 2;
                }
            }
            dialogue.open({0, ++dialogueSequence, kind, std::move(promptText), std::move(options)});
            activeDialogueType = message->type;
        }
        PlayerVitals authoritativeVitals = movement.authoritative().vitals;
        authoritativeVitals.hp = static_cast<int>(serverEntry.hp);
        authoritativeVitals.maxHp = static_cast<int>(serverEntry.maxHp);
        authoritativeVitals.mp = static_cast<int>(serverEntry.mp);
        authoritativeVitals.maxMp = static_cast<int>(serverEntry.maxMp);
        authoritativeVitals.level = serverEntry.level;
        authoritativeVitals.experience = static_cast<int>(serverEntry.experience);
        movement.applyAuthoritativeVitals(authoritativeVitals);
        context.simulation.applyAuthoritativeVitals(authoritativeVitals);
        const auto update = context.gateway.takeFieldUpdate();
        const auto targetMap = update ? update->map : serverEntry.map;
        const auto expectedImage = fieldImageName(targetMap);
        const bool rendererOutOfSync = expectedImage && *expectedImage != context.currentField &&
            context.wz.root().image(*expectedImage);
        if ((update && update->map != activeServerMap) || rendererOutOfSync) {
            if (expectedImage && context.wz.root().image(*expectedImage)) {
                const auto& nextImage = *expectedImage;
                try {
                context.field = Field::read(context.wz, nextImage);
                context.currentField = nextImage;
                context.guide = std::make_unique<FieldGuide>(context.field);
                context.guide->loadNames(context.assetsDirectory / "String.wz");
                context.renderer = std::make_unique<MapRenderer>(context.wz, context.currentField);
                context.npcs = std::make_unique<NpcRenderer>(context.npcFile, context.field, *context.guide);
                loadedNpcTemplates.clear();
                const auto portal = update ? update->portal : serverEntry.portal;
                const auto position = portal < context.field.portals.size()
                    ? context.field.portals[portal].position : context.field.spawn;
                context.simulation.reloadField(context.field, position, authoritativeVitals);
                serverMobCatalog.load(context.assetsDirectory / "Mob.wz", context.field);
                context.audio.change(context.field.bgm);
                overlays.loadMap(context.wz, context.currentField);
                activeServerMap = targetMap;
                mobControlResponses.clear();
                movement.reset(context.simulation.player());
                viewCenter = movement.predicted().position;
                portalCooldown = 0;
                } catch (const std::exception&) {
                    // Installed archives can contain a directory entry whose
                    // dependent canvas or foothold data is incomplete. Keep
                    // the last valid field alive instead of terminating the
                    // client during an authoritative transfer.
                }
            }
        } else if (update) {
            // A non-migration SetField on the same map is still authoritative:
            // scripted warps, death, and revive can reposition the player
            // without changing map identity.
            const auto portal = update->portal;
            const auto position = portal < context.field.portals.size()
                ? context.field.portals[portal].position : context.field.spawn;
            context.simulation.reloadField(context.field, position, authoritativeVitals);
            movement.reset(context.simulation.player());
            viewCenter = movement.predicted().position;
            portalCooldown = 0;
        }
        if (const auto portal = context.gateway.takeTeleport(); portal) {
            const auto position = *portal < context.field.portals.size()
                ? context.field.portals[*portal].position : context.field.spawn;
            context.simulation.reloadField(context.field, position, authoritativeVitals);
            movement.reset(context.simulation.player());
            viewCenter = movement.predicted().position;
            portalCooldown = 0;
        }

        serverNpcs.clear();
        serverNpcObjects.clear();
        serverNpcs.reserve(context.gateway.npcs().size());
        serverNpcObjects.reserve(context.gateway.npcs().size());
        std::set<std::string> npcTemplates;
        for (const auto& [id, npc] : context.gateway.npcs()) {
            if (!npc.enabled) continue;
            const auto* archived = archivedNpc(context.field, npc.templateId);
            if (archived && archived->hidden) continue;
            const auto templateId = std::to_string(npc.templateId);
            // Static map NPC packets may carry a controller foothold that exists in this
            // field but is not the NPC's authored foothold.  Prefer the installed Map.wz
            // placement for a matching static actor; the packet still controls whether the
            // actor exists and supplies its server object id.
            const auto x = archived ? archived->position.x : static_cast<double>(npc.x);
            const auto resolvedFoothold = archived
                ? archived->foothold : static_cast<int>(npc.foothold);
            const auto surface = footholdSurface(context.field, resolvedFoothold, x);
            const auto y = surface.value_or(
                archived ? archived->position.y : static_cast<double>(npc.y));
            serverNpcs.push_back({templateId,
                {x, y}, true,
                static_cast<double>(npc.left), static_cast<double>(npc.right),
                resolvedFoothold, 0, false});
            serverNpcObjects.push_back(id);
            npcTemplates.insert(templateId);
        }
        if (npcTemplates != loadedNpcTemplates) {
            auto serverField = context.field;
            serverField.actors = serverNpcs;
            context.npcs = std::make_unique<NpcRenderer>(context.npcFile, serverField, *context.guide);
            loadedNpcTemplates = std::move(npcTemplates);
        }
        serverMobs.clear();
        serverMobs.reserve(context.gateway.mobs().size());
        for (auto it = mobControlResponses.begin(); it != mobControlResponses.end();) {
            const auto mob = context.gateway.mobs().find(it->first);
            if (mob == context.gateway.mobs().end() || !mob->second.controlled)
                it = mobControlResponses.erase(it);
            else
                ++it;
        }
        for (const auto& [id, mob] : context.gateway.mobs()) {
            if (mob.controlled) {
                auto& response = mobControlResponses[id];
                if (GetTime() >= response.nextAt) {
                    context.gateway.sendMobMovement(id, ++response.sequence,
                        mob.x, mob.y, mob.foothold, mob.action, 250);
                    response.nextAt = GetTime() + 0.25;
                }
            }
            const auto species = std::to_string(mob.templateId);
            if (!serverMobCatalog.contains(species)) continue;
            const auto moving = (mob.action & ~1U) != 0;
            serverMobs.push_back({static_cast<std::size_t>(id), species,
                {static_cast<double>(mob.x), static_cast<double>(mob.y)},
                moving ? MobState::patrol : MobState::idle, (mob.action & 1U) == 0, 1, 1});
        }
        serverDrops.clear();
        serverDrops.reserve(context.gateway.drops().size());
        for (const auto& [id, drop] : context.gateway.drops()) {
            if (!drop.money) serverDrops.push_back({id, static_cast<std::int32_t>(drop.info),
                {static_cast<double>(drop.x), static_cast<double>(drop.y)}, 1});
        }
        for (auto it = serverUsers.begin(); it != serverUsers.end();) {
            if (!context.gateway.users().contains(it->first)) it = serverUsers.erase(it);
            else ++it;
        }
        for (const auto& [id, user] : context.gateway.users()) {
            auto found = serverUsers.find(id);
            if (found == serverUsers.end()) {
                StarterLook look{};
                std::copy(user.look.begin(), user.look.end(), look.begin());
                RemoteVisual visual;
                visual.renderer = std::make_unique<CharacterRenderer>(context.assetsDirectory, look);
                found = serverUsers.emplace(id, std::move(visual)).first;
            }
            const auto stance = static_cast<std::uint8_t>(user.action & ~1U);
            found->second.player.position = {static_cast<double>(user.x), static_cast<double>(user.y)};
            found->second.player.ground = user.foothold;
            found->second.player.climbing = stance == 14 || stance == 16;
            found->second.player.vx = stance == 2 ? (user.action & 1 ? -1 : 1) : 0;
            found->second.flipped = (user.action & 1) == 0;
        }

        if (keys.open()) keys.update();
        else if (keys.pressed(Action::bindings)) keys.activate();
        const bool dialogueWasOpen = dialogue.open();
        const bool dialogueHover = dialogue.pointer(GetMousePosition(), IsMouseButtonPressed(MOUSE_BUTTON_LEFT),
            IsMouseButtonReleased(MOUSE_BUTTON_LEFT), context.transport);
        if (auto reply = context.transport.receiveDialogueReply(); reply) {
            if (localNpcMenu) {
                localNpcMenu = false;
                if (!reply->cancelled && reply->selection > 0 &&
                    static_cast<std::size_t>(reply->selection) <= npcMenuChoices.size()) {
                    const auto choice = npcMenuChoices[static_cast<std::size_t>(reply->selection - 1)];
                    const auto definition = questCatalog.definition(choice.id);
                    pendingQuest = choice;
                    if (definition && (choice.completion ? definition->endScript : definition->startScript)) {
                        context.gateway.sendQuestScript(choice.id, choice.npc, choice.completion,
                            clamp16(movement.predicted().position.x), clamp16(movement.predicted().position.y));
                    } else if (definition && choice.completion && definition->completion.empty()) {
                        context.gateway.sendQuestComplete(choice.id, choice.npc,
                            clamp16(movement.predicted().position.x), clamp16(movement.predicted().position.y));
                        pendingQuest.reset();
                    } else if (definition) {
                        const auto& lines = choice.completion ? definition->completion : definition->opening;
                        std::string text;
                        for (const auto& line : lines) { if (!text.empty()) text += "\n\n"; text += line; }
                        dialogue.open({0, ++dialogueSequence, DialogueKind::questAccept, std::move(text), {}});
                        activeDialogueType = std::uint8_t{13};
                    }
                }
            } else if (pendingQuest && activeDialogueType && *activeDialogueType == 13) {
                if (!reply->cancelled && reply->selection == 1) {
                    const auto x = clamp16(movement.predicted().position.x);
                    const auto y = clamp16(movement.predicted().position.y);
                    if (pendingQuest->completion) context.gateway.sendQuestComplete(pendingQuest->id, pendingQuest->npc, x, y);
                    else context.gateway.sendQuestAccept(pendingQuest->id, pendingQuest->npc, x, y);
                }
                pendingQuest.reset();
                activeDialogueType.reset();
            } else if (activeDialogueType) {
            auto action = reply->cancelled ? std::uint8_t{0xFF} :
                static_cast<std::uint8_t>(reply->selection ? 1 : 0);
            if (!reply->cancelled && *activeDialogueType == 0) {
                const auto& message = context.gateway.scriptMessage();
                action = message && message->hasNext ? 1 : 0;
            }
            const auto value = *activeDialogueType == 5 ? std::max(0, reply->selection - 1) : reply->selection;
            context.gateway.sendScriptAnswer(*activeDialogueType, action, {}, value);
            activeDialogueType.reset();
            }
        }
        if (npcMenuRequest && !dialogue.open() && GetTime() - npcMenuRequest->openedAt >= 0.20) {
            const auto request = *npcMenuRequest;
            npcMenuRequest.reset();
            npcMenuChoices.clear();
            for (const auto& quest : context.gateway.fieldEntry().quests) {
                if (quest.state != 1) continue;
                const auto definition = questCatalog.definition(quest.questId);
                if (definition && definition->endNpc == static_cast<std::int32_t>(request.npc) &&
                    completionReady(*definition))
                    npcMenuChoices.push_back({quest.questId, request.npc, true});
            }
            const auto startingQuests = questCatalog.questsStartingAt(static_cast<std::int32_t>(request.npc));
            for (const auto questId : startingQuests) {
                const auto definition = questCatalog.definition(questId);
                if (!definition || definition->minimumLevel > movement.predicted().vitals.level) continue;
                if (std::ranges::any_of(context.gateway.fieldEntry().quests,
                    [questId](const auto& quest) { return quest.questId == questId; })) continue;
                if (definition->prerequisite) {
                    const auto required = std::ranges::find(context.gateway.fieldEntry().quests,
                        definition->prerequisite->first, &v95::QuestRecordState::questId);
                    if (required == context.gateway.fieldEntry().quests.end() ||
                        required->state != definition->prerequisite->second) continue;
                }
                npcMenuChoices.push_back({static_cast<std::uint16_t>(questId), request.npc, false});
            }
            std::optional<QuestDefinition> greetingQuest;
            if (!npcMenuChoices.empty()) greetingQuest = questCatalog.definition(npcMenuChoices.front().id);
            else if (!startingQuests.empty()) greetingQuest = questCatalog.definition(startingQuests.front());
            const auto greeting = greetingQuest && !greetingQuest->opening.empty() ? greetingQuest->opening.front() :
                std::string("Hello! How can I help you?");
            std::vector<std::string> options;
            for (const auto& choice : npcMenuChoices) {
                auto title = questCatalog.name(choice.id);
                if (title.empty()) title = "Quest " + std::to_string(choice.id);
                options.push_back(std::move(title));
            }
            dialogue.open({0, ++dialogueSequence, DialogueKind::menu, greeting, std::move(options)});
            localNpcMenu = true;
        }
        if (const auto result = context.gateway.takeQuestResult(); result) {
            switch (result->type) {
                case 10: {
                    const auto record = std::ranges::find(
                        context.gateway.fieldEntry().quests, result->questId, &v95::QuestRecordState::questId);
                    questFeedback = record != context.gateway.fieldEntry().quests.end() && record->state == 2
                        ? "Quest complete: " : "Quest accepted: ";
                    questFeedback += std::to_string(result->questId);
                    break;
                }
                case 11: questFeedback = "Quest failed"; break;
                case 12: questFeedback = "Inventory full for quest " + std::to_string(result->questId); break;
                case 13: questFeedback = "Not enough mesos"; break;
                case 14: questFeedback = "Quest pet requirement not met"; break;
                case 15: questFeedback = "Required equipment is in use"; break;
                case 16: questFeedback = "Required quest item is unavailable"; break;
                case 17: questFeedback = "Quest time expired"; break;
                default: break;
            }
            if (!questFeedback.empty()) {
                questFeedbackUntil = GetTime() + 5.0;
                overlays.quest = true;
            }
        }
        const bool blockInput = keys.open() || dialogue.open();
        if (!keys.open() && !dialogueWasOpen && !dialogue.open() && IsKeyPressed(KEY_ESCAPE))
            popups.closeTop();
        if (!blockInput && IsKeyPressed(KEY_F9)) showFootholds = !showFootholds;
        Input input;
        input.horizontal = blockInput ? 0 : static_cast<int>(keys.down(Action::right)) - static_cast<int>(keys.down(Action::left));
        input.vertical = blockInput ? 0 : static_cast<int>(keys.down(Action::down)) - static_cast<int>(keys.down(Action::up));
        input.jump = !blockInput && keys.pressed(Action::jump);
        input.usePortal = !blockInput &&
            (keys.pressed(Action::portal) || keys.pressed(Action::up));
        input.attack = !blockInput && keys.pressed(Action::attack);
        input.pickup = !blockInput && keys.pressed(Action::pickup);
        if (!blockInput && keys.pressed(Action::minimap)) overlays.minimap = !overlays.minimap;
        if (!blockInput && keys.pressed(Action::questHelper)) overlays.quest = !overlays.quest;
        if (!blockInput && keys.pressed(Action::inventory)) popups.toggle(Popup::inventory);
        if (!blockInput && keys.pressed(Action::equipment)) popups.toggle(Popup::equipment);
        if (!blockInput && keys.pressed(Action::stats)) popups.toggle(Popup::stats);
        if (!blockInput && keys.pressed(Action::skills)) popups.toggle(Popup::skills);
        if (!blockInput && keys.pressed(Action::questLog)) popups.toggle(Popup::questLog);
        overlays.pointer(GetMousePosition(), !blockInput && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        const auto hudAction = !blockInput ? context.hud.pointer(GetMousePosition(),
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) : std::nullopt;
        if (hudAction) switch (*hudAction) {
            case HudAction::character:
            case HudAction::equipment: popups.toggle(Popup::equipment); break;
            case HudAction::stats: popups.toggle(Popup::stats); break;
            case HudAction::quest: popups.toggle(Popup::questLog); break;
            case HudAction::inventory: popups.toggle(Popup::inventory); break;
            case HudAction::skills: popups.toggle(Popup::skills); break;
            case HudAction::keySetting: keys.activate(); break;
        }
        const bool popupHover = !blockInput && popups.pointer(GetMousePosition(),
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT), IsMouseButtonDown(MOUSE_BUTTON_LEFT),
            IsMouseButtonReleased(MOUSE_BUTTON_LEFT), GetMouseWheelMove());
        if (const auto item = popups.takeItemUse())
            context.gateway.sendConsumeItem(item->position, item->itemId);
        if (input.horizontal) flipped = input.horizontal > 0;

        context.audio.update();
        const auto frameTime = std::clamp(static_cast<double>(GetFrameTime()), 0.0, 0.25);
        elapsed += frameTime;
        movementElapsed += frameTime;
        portalCooldown = std::max(0.0, portalCooldown - frameTime);
        npcRequestCooldown = std::max(0.0, npcRequestCooldown - frameTime);
        if (input.usePortal && portalCooldown <= 0) {
            const auto nearest = std::ranges::min_element(context.field.portals,
                [&](const auto& left, const auto& right) {
                    return std::hypot(left.position.x - movement.predicted().position.x,
                        left.position.y - movement.predicted().position.y) <
                        std::hypot(right.position.x - movement.predicted().position.x,
                            right.position.y - movement.predicted().position.y);
                });
            const bool realTransfer = nearest != context.field.portals.end() &&
                nearest->targetMap >= 0 && nearest->targetMap < 999999999;
            const bool scriptedPortal = nearest != context.field.portals.end() &&
                nearest->targetMap == 999999999 && !nearest->script.empty() &&
                !nearest->script.starts_with("info") && !nearest->script.starts_with("glTutoMsg");
            if (nearest != context.field.portals.end() && nearest->type != 0 &&
                (realTransfer || scriptedPortal) &&
                std::hypot(nearest->position.x - movement.predicted().position.x,
                    nearest->position.y - movement.predicted().position.y) <= 80) {
                context.gateway.sendPortal(nearest->name, nearest->script,
                    static_cast<std::uint32_t>(nearest->targetMap),
                    clamp16(movement.predicted().position.x), clamp16(movement.predicted().position.y),
                    clamp16(nearest->position.x), clamp16(nearest->position.y));
                portalCooldown = 1.0;
                context.audio.portal();
            }
        }
        if (input.pickup) {
            const auto nearest = std::ranges::min_element(context.gateway.drops().begin(),
                context.gateway.drops().end(), [&](const auto& left, const auto& right) {
                    return std::hypot(left.second.x - movement.predicted().position.x,
                        left.second.y - movement.predicted().position.y) <
                        std::hypot(right.second.x - movement.predicted().position.x,
                            right.second.y - movement.predicted().position.y);
                });
            if (nearest != context.gateway.drops().end() &&
                std::hypot(nearest->second.x - movement.predicted().position.x,
                    nearest->second.y - movement.predicted().position.y) <= 80)
                context.gateway.sendPickup(nearest->second.objectId,
                    clamp16(movement.predicted().position.x), clamp16(movement.predicted().position.y));
        }
        if (input.attack) {
            attackUntil = GetTime() + 0.45;
            const auto nearest = std::ranges::min_element(context.gateway.mobs().begin(),
                context.gateway.mobs().end(), [&](const auto& left, const auto& right) {
                    return std::hypot(left.second.x - movement.predicted().position.x,
                        left.second.y - movement.predicted().position.y) <
                        std::hypot(right.second.x - movement.predicted().position.x,
                            right.second.y - movement.predicted().position.y);
                });
            if (nearest != context.gateway.mobs().end() &&
                std::hypot(nearest->second.x - movement.predicted().position.x,
                    nearest->second.y - movement.predicted().position.y) <= 120)
                context.gateway.sendBasicMeleeAttack(nearest->second.objectId,
                    clamp16(movement.predicted().position.x), clamp16(movement.predicted().position.y));
            else {
                const auto reactor = std::ranges::min_element(context.gateway.reactors().begin(),
                    context.gateway.reactors().end(), [&](const auto& left, const auto& right) {
                        return std::hypot(left.second.x - movement.predicted().position.x,
                            left.second.y - movement.predicted().position.y) <
                            std::hypot(right.second.x - movement.predicted().position.x,
                                right.second.y - movement.predicted().position.y);
                    });
                if (reactor != context.gateway.reactors().end() &&
                    std::hypot(reactor->second.x - movement.predicted().position.x,
                        reactor->second.y - movement.predicted().position.y) <= 120)
                    context.gateway.sendReactorHit(reactor->second.objectId);
            }
        }
        if (!blockInput && keys.pressed(Action::inspect)) {
            const auto nearest = std::ranges::min_element(context.gateway.npcs().begin(),
                context.gateway.npcs().end(), [&](const auto& left, const auto& right) {
                    return std::hypot(left.second.x - movement.predicted().position.x,
                        left.second.y - movement.predicted().position.y) <
                        std::hypot(right.second.x - movement.predicted().position.x,
                            right.second.y - movement.predicted().position.y);
                });
            if (nearest != context.gateway.npcs().end() &&
                std::hypot(nearest->second.x - movement.predicted().position.x,
                    nearest->second.y - movement.predicted().position.y) <= 120)
                context.gateway.sendSelectNpc(nearest->second.objectId,
                    clamp16(movement.predicted().position.x), clamp16(movement.predicted().position.y));
        }

        while (elapsed >= Simulation::stepSeconds) {
            context.simulation.tick(input);
            elapsed -= Simulation::stepSeconds;
        }
        movement.updatePrediction(context.simulation.player());
        if (movementElapsed >= 0.05) {
            const auto pending = movement.pendingMovement();
            if (pending) {
                const auto& player = pending->to;
                const auto action = static_cast<std::uint8_t>((player.climbing ? 14 :
                player.ground ? (input.horizontal ? 2 : 4) : 6) | (flipped ? 0 : 1));
                context.gateway.sendMovement(clamp16(pending->from.position.x), clamp16(pending->from.position.y),
                clamp16(player.position.x), clamp16(player.position.y), clamp16(player.vx), clamp16(player.vy),
                static_cast<std::int16_t>(player.ground), action,
                static_cast<std::uint16_t>(std::clamp(std::lround(movementElapsed * 1000), 0L, 1000L)));
                movement.markMovementSent();
                movementElapsed = 0;
            }
        }
        const auto& player = movement.predicted();
        viewCenter = followCamera(viewCenter, player.position, context.field, frameTime);
        const auto view = fieldCamera(viewCenter);
        bool npcHover = false;
        std::optional<std::size_t> pointedNpc;
        if (!blockInput && !popupHover && !overlays.contains(GetMousePosition())) {
            const auto cursor = GetMousePosition();
            const auto inWorld = GetScreenToWorld2D(cursor, view);
            float nearest = 14;
            bool selectedSprite = false;
            for (std::size_t i = 0; i < serverNpcs.size(); ++i) {
                const auto& actor = serverNpcs[i];
                const auto screen = GetWorldToScreen2D(
                    {static_cast<float>(actor.position.x), static_cast<float>(actor.position.y - 12)}, view);
                const auto distance = std::hypot(screen.x - cursor.x, screen.y - cursor.y);
                const auto bounds = context.npcs->bounds(actor, elapsed);
                const bool onSprite = bounds.width > 0 && CheckCollisionPointRec(inWorld, bounds);
                if ((onSprite && (!selectedSprite || distance < nearest)) ||
                    (!selectedSprite && distance < nearest)) {
                    nearest = distance;
                    pointedNpc = i;
                    selectedSprite = onSprite;
                }
            }
            npcHover = pointedNpc.has_value();
            if (pointedNpc && npcRequestCooldown <= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                const auto objectId = serverNpcObjects[*pointedNpc];
                // The archived cursor advertises this target as clickable. Send one
                // server selection on the first press and suppress the second half of a
                // Windows double-click so the script cannot be started twice.
                context.gateway.sendSelectNpc(objectId, clamp16(player.position.x), clamp16(player.position.y));
                context.guide->loadNames(context.assetsDirectory / "String.wz");
                const auto npcDetails = context.guide->details(serverNpcs[*pointedNpc]);
                dialogue.npc(context.assetsDirectory / "Npc.wz", serverNpcs[*pointedNpc].id, npcDetails.name);
                npcMenuRequest = NpcMenuRequest{static_cast<std::uint32_t>(std::stoul(serverNpcs[*pointedNpc].id)),
                    clamp16(player.position.x), clamp16(player.position.y), GetTime()};
                npcRequestCooldown = 1.0;
            }
        }
        const ServerFieldRenderState renderState{context.field, player, *context.renderer, context.character,
            context.mobRenderer, &serverMobCatalog, serverMobs, *context.npcs, context.hud, flipped,
            GetTime() < attackUntil, view, context.characterName, serverDropRenderer, serverDrops, serverNpcs, serverUsers};
        BeginDrawing();
        context.render(renderState);
        BeginMode2D(view);
        portalRenderer.draw(context.field, elapsed);
        for (const auto& npc : serverNpcs) {
            const auto npcId = static_cast<std::int32_t>(std::stol(npc.id));
            std::optional<QuestMarker> marker;
            for (const auto& record : context.gateway.fieldEntry().quests) {
                if (record.state != 1) continue;
                const auto definition = questCatalog.definition(record.questId);
                if (definition && definition->endNpc == npcId) {
                    marker = completionReady(*definition) ? QuestMarker::complete : QuestMarker::progress;
                    break;
                }
            }
            if (!marker) for (const auto questId : questCatalog.questsStartingAt(npcId)) {
                const auto record = std::ranges::find(context.gateway.fieldEntry().quests,
                    questId, &v95::QuestRecordState::questId);
                const auto definition = questCatalog.definition(questId);
                if (!definition || definition->minimumLevel > context.gateway.fieldEntry().level) continue;
                if (definition->prerequisite) {
                    const auto prerequisite = std::ranges::find(context.gateway.fieldEntry().quests,
                        definition->prerequisite->first, &v95::QuestRecordState::questId);
                    if (prerequisite == context.gateway.fieldEntry().quests.end() ||
                        prerequisite->state != definition->prerequisite->second) continue;
                }
                if (record == context.gateway.fieldEntry().quests.end()) {
                    marker = QuestMarker::available;
                    break;
                }
            }
            if (marker) questMarkers.draw(context.npcs->bounds(npc, elapsed), *marker, elapsed);
        }
        EndMode2D();
        if (showFootholds) {
            BeginMode2D(view);
            for (const auto& foothold : context.field.footholds) {
                const auto vertical = foothold.left.x == foothold.right.x;
                DrawLineV({static_cast<float>(foothold.left.x), static_cast<float>(foothold.left.y)},
                    {static_cast<float>(foothold.right.x), static_cast<float>(foothold.right.y)},
                    vertical ? Color{235, 80, 80, 220} : Color{70, 240, 120, 220});
            }
            EndMode2D();
        }
        popups.refreshServer(context.gateway.fieldEntry(), &context.gateway.configState(), &questCatalog);
        std::vector<std::string> objectives;
        for (const auto& quest : context.gateway.fieldEntry().quests) if (quest.state == 1) {
            auto label = questCatalog.name(quest.questId);
            if (label.empty()) label = "Quest " + std::to_string(quest.questId);
            objectives.push_back(label);
            if (const auto definition = questCatalog.definition(quest.questId)) {
                auto required = 0;
                if (!definition->completionItems.empty()) required = definition->completionItems.front().second;
                else if (!definition->completionMobs.empty()) required = definition->completionMobs.front().second;
                if (required > 0) {
                    auto current = 0;
                    const auto first = std::ranges::find_if(quest.value, [](unsigned char c) { return std::isdigit(c); });
                    if (first != quest.value.end()) {
                        const auto last = std::ranges::find_if(first, quest.value.end(), [](unsigned char c) { return !std::isdigit(c); });
                        std::from_chars(&*first, last == quest.value.end() ? quest.value.data() + quest.value.size() : &*last, current);
                    }
                    objectives.push_back(label + "  " + std::to_string(std::min(current, required)) + "/" + std::to_string(required));
                }
            }
            break;
        }
        if (objectives.empty() && !questFeedback.empty() && GetTime() < questFeedbackUntil)
            objectives.push_back(questFeedback.substr(0, 24));
        overlays.draw(context.field, player.position, serverMobs, objectives, &serverNpcs);
        popups.draw(player.vitals, std::string(context.characterName));
        if (keys.open()) keys.draw();
        dialogue.draw(GetMousePosition());
        if (IsCursorOnScreen()) context.fieldCursor.drawPointer(
            keys.open() || npcHover || popupHover || dialogueHover || overlays.contains(GetMousePosition()) ||
            context.hud.contains(GetMousePosition()));
        EndDrawing();
    }
    ShowCursor();
}

}
