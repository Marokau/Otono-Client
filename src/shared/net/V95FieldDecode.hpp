#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace archive::v95 {

// Channel-bound field-state opcodes for the v95 protocol profile.
enum class FieldOpcode : std::uint16_t {
    KeepAlive = 17,
    RemoteUserEnter = 179,
    RemoteUserLeave = 180,
    RemoteUserMove = 210,
    UserMeleeAttack = 211,
    UserShootAttack = 212,
    UserMagicAttack = 213,
    UserBodyAttack = 214,
    MobEnter = 284,
    MobLeave = 285,
    MobController = 286,
    MobMove = 287,
    MobControllerAck = 288,
    MobDamaged = 294,
    MobHPIndicator = 298,
    NpcEnter = 311,
    NpcLeave = 312,
    NpcController = 313,
    NpcMove = 314,
    DropEnter = 322,
    DropLeave = 324,
    ReactorChangeState = 334,
    ReactorEnter = 336,
    ReactorLeave = 337,
};

struct InventoryItemState {
    std::uint8_t inventory{}, itemType{};
    std::int16_t position{}, quantity{};
    std::uint32_t itemId{};
    bool cash{};
    std::uint8_t upgradeSlots{}, upgrades{}, level{}, grade{};
    std::uint16_t attributes{};
};
struct SkillRecordState { std::uint32_t skillId{}, level{}, masterLevel{}; };
struct SkillCooldownState { std::uint32_t skillId{}; std::uint16_t seconds{}; };
struct QuestRecordState {
    std::uint16_t questId{};
    std::uint8_t state{};
    std::string value;
    std::uint64_t completedTime{};
};
struct FieldEntry {
    std::uint32_t characterId{}, map{}, hp{}, maxHp{}, mp{}, maxMp{}, experience{}, mesos{};
    std::string name;
    std::uint8_t level{}, portal{}, fieldKey{};
    std::uint16_t job{};
    std::vector<InventoryItemState> inventory;
    std::vector<SkillRecordState> skills;
    std::vector<SkillCooldownState> cooldowns;
    std::vector<QuestRecordState> quests;
};
struct StatUpdate {
    std::optional<std::uint8_t> level;
    std::optional<std::uint16_t> job;
    std::optional<std::uint32_t> hp, maxHp, mp, maxMp, experience, mesos;
};
struct TemporaryStatOption { std::uint16_t index{}, value{}; std::uint32_t reason{}, duration{}; };
struct TemporaryStatUpdate {
    std::array<std::uint32_t, 4> mask{};
    std::vector<TemporaryStatOption> options;
    std::uint16_t delay{};
    bool reset{};
};
struct ScriptMessageState {
    std::uint32_t speaker{};
    std::uint8_t type{}, param{};
    std::string text;
    bool hasPrev{}, hasNext{};
};
struct InventoryOperationState {
    std::uint8_t operation{}, inventory{}, itemType{};
    std::int16_t position{}, newPosition{}, quantity{};
    std::uint32_t itemId{}, experience{};
    std::optional<InventoryItemState> item;
};
struct QuestResultState { std::uint8_t type{}; std::uint16_t questId{}, nextQuestId{}; std::uint32_t templateId{}, time{}; };
struct FunctionKeyState { std::uint8_t type{}; std::uint32_t id{}; };
struct MacroState { std::string name; bool muted{}; std::array<std::uint32_t, 3> skills{}; };
struct ConfigState {
    std::vector<FunctionKeyState> functionKeys;
    std::vector<MacroState> macros;
    std::array<std::uint32_t, 8> quickslots{};
    bool hasFunctionKeys{}, hasMacros{}, hasQuickslots{};
};

struct NpcState {
    std::uint32_t objectId{}, templateId{};
    std::int16_t x{}, y{}, foothold{}, left{}, right{};
    std::uint8_t action{};
    bool enabled{}, controlled{};
};

struct DropState {
    std::uint32_t objectId{}, info{}, ownerId{}, sourceId{};
    std::int16_t x{}, y{};
    bool money{};
};
struct ReactorState {
    std::uint32_t objectId{}, templateId{};
    std::int16_t x{}, y{};
    std::uint8_t state{};
    bool flipped{};
    std::string name;
};
struct ShopItemState {
    std::uint32_t itemId{}, price{}, tokenItemId{}, tokenPrice{}, itemPeriod{}, levelLimited{};
    std::uint16_t quantity{}, maxPerSlot{};
    std::uint8_t discountRate{};
    double unitPrice{};
    bool rechargeable{};
};
struct ShopState { std::uint32_t npcTemplateId{}; std::vector<ShopItemState> items; };
struct ShopResultState { std::uint8_t result{}; };

struct RemoteUser {
    std::uint32_t characterId{};
    std::string name;
    std::uint8_t level{}, action{};
    std::uint16_t job{};
    std::int16_t x{}, y{}, foothold{};
    std::array<std::int64_t, 8> look{};
};
struct AttackHit { std::uint32_t characterId{}, mobId{}, damage{}; std::uint8_t action{}, critical{}; };

struct MobState {
    struct TemporaryOption { std::uint8_t index{}; std::int16_t value{}; std::uint32_t reason{}; std::uint16_t durationUnits{}; };
    std::uint32_t objectId{}, templateId{};
    std::int16_t x{}, y{}, foothold{}, startFoothold{};
    std::uint8_t action{};
    bool controlled{};
    std::uint32_t hp{}, maxHp{};
    std::uint8_t hpPercent{};
    std::array<std::uint32_t, 4> temporaryMask{};
    std::vector<TemporaryOption> temporaryOptions;
    std::uint32_t burnedCount{};
    bool invincible{}, disabled{};
    std::int16_t controllerSequence{};
    bool nextAttackPossible{};
    std::uint16_t mp{};
    std::uint8_t nextSkillCommand{}, nextSkillLevel{};
};

// Bounded little-endian reader for one decrypted channel packet. Throws
// std::runtime_error when a read would pass the end of the packet.
class PacketReader {
public:
    explicit PacketReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    std::size_t remaining() const { return bytes_.size() - position_; }
    void need(std::size_t count) const;
    std::uint8_t u8();
    std::uint16_t u16();
    std::int16_t i16();
    std::uint32_t u32();
    std::uint64_t u64();
    double f64();
    void skip(std::size_t count);
    std::string string();
    std::string fixed(std::size_t count);

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t position_{};
};

bool isExtendedJob(std::uint16_t job);

// Decoders take a reader positioned immediately after the opcode.
FieldEntry decodeFieldEntry(PacketReader& in);
void applySetFieldUpdate(FieldEntry& current, FieldEntry update);
StatUpdate decodeStatChanged(PacketReader& in);
TemporaryStatUpdate decodeTemporaryStat(PacketReader& in, bool reset);
ScriptMessageState decodeScriptMessage(PacketReader& in);
std::vector<InventoryOperationState> decodeInventoryOperation(PacketReader& in);
std::vector<SkillRecordState> decodeSkillRecords(PacketReader& in);
QuestResultState decodeQuestResult(PacketReader& in);
QuestRecordState decodeQuestRecordMessage(PacketReader& in);
std::vector<MacroState> decodeMacros(PacketReader& in);
std::vector<FunctionKeyState> decodeFunctionKeys(PacketReader& in);
std::array<std::uint32_t, 8> decodeQuickslots(PacketReader& in);
SkillCooldownState decodeSkillCooldown(PacketReader& in);
ShopState decodeOpenShop(PacketReader& in);
ShopResultState decodeShopResult(PacketReader& in);

std::optional<RemoteUser> decodeRemoteUserEnter(PacketReader& in);
std::uint32_t decodeRemoteUserLeave(PacketReader& in);
std::vector<AttackHit> decodeUserAttack(PacketReader& in);

struct MobEnterResult {
    std::uint32_t objectId{};
    std::optional<MobState> state;
};
MobEnterResult decodeMobEnter(PacketReader& in);
std::uint32_t decodeMobLeave(PacketReader& in);

struct MobControllerResult {
    std::uint32_t objectId{};
    bool controlled{};
    std::optional<MobState> state;
};
struct MobControllerAckResult { std::uint32_t objectId{}; std::int16_t sequence{}; bool nextAttackPossible{}; std::uint16_t mp{}; std::uint8_t skillCommand{}, skillLevel{}; };
MobControllerAckResult decodeMobControllerAck(PacketReader& in);
MobControllerResult decodeMobController(PacketReader& in);

// Consumes the fixed movement header (attack/target/time blocks) and returns
// the object id. The movement tail is decoded by decodeMovement.
std::uint32_t decodeMobMoveHeader(PacketReader& in);
struct MobDamageResult { std::uint32_t objectId{}, damage{}, hp{}, maxHp{}; bool hasHp{}; };
MobDamageResult decodeMobDamaged(PacketReader& in);
struct MobHpResult { std::uint32_t objectId{}; std::uint8_t percentage{}; };
MobHpResult decodeMobHpIndicator(PacketReader& in);

struct NpcEnterResult {
    std::uint32_t objectId{};
    NpcState state;
};
NpcEnterResult decodeNpcEnter(PacketReader& in);
std::uint32_t decodeNpcLeave(PacketReader& in);

struct NpcControllerResult {
    std::uint32_t objectId{};
    bool controlled{};
    std::optional<NpcState> state;
};
NpcControllerResult decodeNpcController(PacketReader& in);

// Consumes the object id and the NPC move prefix and returns the object id.
std::uint32_t decodeNpcMoveHeader(PacketReader& in);

DropState decodeDropEnter(PacketReader& in);
std::uint32_t decodeDropLeave(PacketReader& in);
ReactorState decodeReactorEnter(PacketReader& in);
std::uint32_t decodeReactorLeave(PacketReader& in);
ReactorState decodeReactorChange(PacketReader& in);

// Applies the variable-length movement block to the supplied state. The
// supplied values are only written once the whole block decoded successfully.
void decodeMovement(PacketReader& in, std::int16_t& x, std::int16_t& y,
                    std::int16_t& foothold, std::uint8_t& action);

enum class FieldApply : std::uint8_t {
    Handled,
    KeepAlive,
    Unknown,
};

// Owns the mutable per-channel field state. Applying a packet commits a
// complete update or throws without changing any state, so a malformed,
// truncated, or unsupported packet cannot partially corrupt the channel.
class FieldState {
public:
    FieldApply apply(std::uint16_t opcode, PacketReader& in);
    void clear();

    const std::unordered_map<std::uint32_t, NpcState>& npcs() const { return npcs_; }
    const std::unordered_map<std::uint32_t, DropState>& drops() const { return drops_; }
    const std::unordered_map<std::uint32_t, RemoteUser>& users() const { return users_; }
    const std::unordered_map<std::uint32_t, MobState>& mobs() const { return mobs_; }
    const std::unordered_map<std::uint32_t, ReactorState>& reactors() const { return reactors_; }

private:
    std::unordered_map<std::uint32_t, NpcState> npcs_;
    std::unordered_map<std::uint32_t, DropState> drops_;
    std::unordered_map<std::uint32_t, RemoteUser> users_;
    std::unordered_map<std::uint32_t, MobState> mobs_;
    std::unordered_map<std::uint32_t, ReactorState> reactors_;
};

}  // namespace archive::v95
