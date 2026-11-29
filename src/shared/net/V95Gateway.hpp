#pragma once
#include "V95FieldDecode.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace archive::v95 {
class Session;
struct Channel { std::uint8_t id{}; std::string name; std::uint32_t users{}; };
struct World { std::uint8_t id{}; std::string name; std::vector<Channel> channels; };
struct Avatar {
    std::uint32_t id{}, map{};
    std::string name;
    std::uint8_t level{}, gender{};
    std::uint16_t job{}, subJob{};
    std::uint32_t hp{}, maxHp{}, mp{}, maxMp{};
    std::array<std::int64_t, 8> look{};
};
Avatar decodeAvatarData(PacketReader& packet, bool rosterTail);
struct LoginResult { std::uint8_t code{}; std::uint32_t slots{}; bool success() const { return code == 0; } };
struct PacketDiagnostic { std::uint16_t opcode{}; std::size_t size{}; };
enum class SecondaryPasswordMode : std::uint8_t { initialize = 0, check = 1, disabled = 2 };

// Builds the plaintext UserMove packet consumed by the v95 channel handler.
// Keeping this pure lets the server-boundary fixture verify every field
// without opening a live socket or retaining session material.
std::vector<std::uint8_t> buildMovementPacket(std::uint8_t fieldKey,
    std::int16_t fromX, std::int16_t fromY, std::int16_t toX, std::int16_t toY,
    std::int16_t vx, std::int16_t vy, std::int16_t foothold, std::uint8_t action,
    std::uint16_t elapsedMilliseconds);
std::vector<std::uint8_t> buildMobMovementPacket(std::uint32_t objectId,
    std::int16_t sequence, std::int16_t x, std::int16_t y,
    std::int16_t foothold, std::uint8_t action, std::uint16_t elapsedMilliseconds);
std::vector<std::uint8_t> buildTransferFieldPacket(std::uint8_t fieldKey, std::uint32_t targetMap);
std::vector<std::uint8_t> buildPortalTransferPacket(std::uint8_t fieldKey, std::uint32_t targetMap,
    std::string_view portalName, std::int16_t x, std::int16_t y);
std::vector<std::uint8_t> buildQuestScriptPacket(std::uint16_t questId, std::uint32_t npcTemplateId,
    bool completion, std::int16_t x, std::int16_t y);
std::vector<std::uint8_t> buildQuestCompletePacket(std::uint16_t questId, std::uint32_t npcTemplateId,
    std::int16_t x, std::int16_t y, std::int32_t rewardIndex = -1);
std::vector<std::uint8_t> buildConsumeItemPacket(std::int16_t position, std::uint32_t itemId);
std::vector<std::uint8_t> buildReactorHitPacket(std::uint32_t objectId, std::int16_t delay = 0,
    std::uint32_t skillId = 0);
std::vector<std::uint8_t> buildShopRequestPacket(std::uint8_t request, std::uint16_t position = 0,
    std::uint32_t itemId = 0, std::uint16_t quantity = 0, std::uint32_t price = 0);
std::vector<std::uint8_t> buildDeleteCharacterPacket(std::string_view pic, std::uint32_t characterId);
std::vector<std::uint8_t> buildCreateCharacterPacket(std::string_view name, std::uint32_t race,
    std::uint16_t subJob, const std::array<std::int64_t, 8>& look, std::uint8_t gender);

class Gateway {
public:
    Gateway(std::string host, std::uint16_t port = 8484);
    ~Gateway();
    LoginResult login(std::string_view username, std::string_view password);
    std::vector<World> worlds();
    std::vector<Avatar> characters(std::uint8_t world, std::uint8_t channel);
    bool migrate(std::size_t character, std::string_view pic);
    std::uint8_t deleteCharacter(std::size_t character, std::string_view pic);
    std::uint8_t createCharacter(std::string_view name, std::uint32_t race, std::uint16_t subJob,
        const std::array<std::int64_t, 8>& look, std::uint8_t gender);
    const std::vector<Avatar>& roster() const { return roster_; }
    SecondaryPasswordMode secondaryPasswordMode() const { return secondaryPasswordMode_; }
    bool enteredField() const { return enteredField_; }
    const FieldEntry& fieldEntry() const { return fieldEntry_; }
    std::optional<FieldEntry> takeFieldUpdate();
    std::optional<std::uint8_t> takeTeleport();
    const std::unordered_map<std::uint32_t, NpcState>& npcs() const { return fieldState_.npcs(); }
    const std::unordered_map<std::uint32_t, DropState>& drops() const { return fieldState_.drops(); }
    const std::unordered_map<std::uint32_t, RemoteUser>& users() const { return fieldState_.users(); }
    const std::unordered_map<std::uint32_t, MobState>& mobs() const { return fieldState_.mobs(); }
    const std::unordered_map<std::uint32_t, ReactorState>& reactors() const { return fieldState_.reactors(); }
    std::vector<std::uint16_t> pollChannel();
    const std::vector<PacketDiagnostic>& diagnostics() const { return diagnostics_; }
    const std::optional<ScriptMessageState>& scriptMessage() const { return scriptMessage_; }
    const std::vector<AttackHit>& attackHits() const { return attackHits_; }
    const std::optional<TemporaryStatUpdate>& temporaryStats() const { return temporaryStats_; }
    const std::vector<InventoryOperationState>& inventoryOperations() const { return inventoryOperations_; }
    const std::vector<SkillRecordState>& skillRecords() const { return skillRecords_; }
    const std::optional<QuestResultState>& questResult() const { return questResult_; }
    std::optional<QuestResultState> takeQuestResult();
    const std::optional<ShopState>& shop() const { return shop_; }
    std::optional<ShopResultState> takeShopResult();
    const ConfigState& configState() const { return configState_; }
    void sendMovement(std::int16_t fromX, std::int16_t fromY, std::int16_t toX, std::int16_t toY,
        std::int16_t vx, std::int16_t vy, std::int16_t foothold, std::uint8_t action,
        std::uint16_t elapsedMilliseconds);
    void sendMobMovement(std::uint32_t objectId, std::int16_t sequence,
        std::int16_t x, std::int16_t y, std::int16_t foothold,
        std::uint8_t action, std::uint16_t elapsedMilliseconds);
    void sendPortal(std::string_view name, std::string_view script, std::uint32_t targetMap,
        std::int16_t x, std::int16_t y,
        std::int16_t portalX, std::int16_t portalY);
    void sendTransferField(std::uint32_t targetMap);
    void sendQuestScript(std::uint16_t questId, std::uint32_t npcTemplateId, bool completion,
        std::int16_t x, std::int16_t y);
    void sendQuestAccept(std::uint16_t questId, std::uint32_t npcTemplateId,
        std::int16_t x, std::int16_t y);
    void sendQuestComplete(std::uint16_t questId, std::uint32_t npcTemplateId,
        std::int16_t x, std::int16_t y, std::int32_t rewardIndex = -1);
    void sendPickup(std::uint32_t objectId, std::int16_t x, std::int16_t y);
    void sendConsumeItem(std::int16_t position, std::uint32_t itemId);
    void sendBasicMeleeAttack(std::uint32_t mobId, std::int16_t x, std::int16_t y, std::uint32_t damage = 1);
    void sendReactorHit(std::uint32_t objectId, std::int16_t delay = 0, std::uint32_t skillId = 0);
    void sendShopRequest(std::uint8_t request, std::uint16_t position = 0,
        std::uint32_t itemId = 0, std::uint16_t quantity = 0, std::uint32_t price = 0);
    void sendSelectNpc(std::uint32_t objectId, std::int16_t x, std::int16_t y);
    void sendScriptAnswer(std::uint8_t messageType, std::uint8_t action, std::string_view text = {}, std::int32_t value = 0);
private:
    std::string host_;
    std::uint16_t port_;
    std::unique_ptr<Session> login_, channel_;
    std::array<std::uint8_t, 16> machineId_{};
    std::array<std::uint8_t, 8> clientKey_{};
    std::vector<Avatar> roster_;
    SecondaryPasswordMode secondaryPasswordMode_{SecondaryPasswordMode::check};
    bool enteredField_{};
    FieldEntry fieldEntry_{};
    FieldState fieldState_;
    bool fieldUpdatePending_{};
    std::optional<std::uint8_t> teleportPending_;
    std::vector<PacketDiagnostic> diagnostics_;
    std::optional<ScriptMessageState> scriptMessage_;
    std::vector<AttackHit> attackHits_;
    std::optional<TemporaryStatUpdate> temporaryStats_;
    std::vector<InventoryOperationState> inventoryOperations_;
    std::vector<SkillRecordState> skillRecords_;
    std::optional<QuestResultState> questResult_;
    std::optional<ShopState> shop_;
    std::optional<ShopResultState> shopResult_;
    ConfigState configState_;
};
}
