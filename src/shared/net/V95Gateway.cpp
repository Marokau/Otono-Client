#include "V95Gateway.hpp"
#include "V95Session.hpp"

#include <map>
#include <stdexcept>
#include <utility>

namespace archive::v95 {
namespace {

// The v95 profile keeps login, channel, and field opcodes in separate
// namespaces. Keeping the values named here makes packet construction and
// dispatch reviewable without scattering magic numbers through Gateway.
constexpr std::uint16_t kCheckPasswordResult = 0;
constexpr std::uint16_t kCheckPasswordRequest = 1;
constexpr std::uint16_t kWorldRequest = 4;
constexpr std::uint16_t kSelectWorld = 5;
constexpr std::uint16_t kWorldInfo = 10;
constexpr std::uint16_t kSelectWorldResult = 11;
constexpr std::uint16_t kMigrationResult = 12;
constexpr std::uint16_t kChannelConnect = 20;
constexpr std::uint16_t kChannelKeepAliveRequest = 25;
constexpr std::uint16_t kMigrationRejected = 27;
constexpr std::uint16_t kEnableSecondaryPassword = 28;
constexpr std::uint16_t kSelectCharacter = 29;
constexpr std::uint16_t kDeleteCharacter = 24;
constexpr std::uint16_t kDeleteCharacterResult = 15;
constexpr std::uint16_t kCreateCharacter = 22;
constexpr std::uint16_t kCreateCharacterResult = 14;
constexpr std::uint16_t kStatChanged = 30;
constexpr std::uint16_t kInventoryOperation = 28;
constexpr std::uint16_t kTemporaryStatSet = 31;
constexpr std::uint16_t kTemporaryStatReset = 32;
constexpr std::uint16_t kSkillRecords = 35;
constexpr std::uint16_t kTransferField = 41;
constexpr std::uint16_t kMovement = 44;
constexpr std::uint16_t kMobMovement = 227;
constexpr std::uint16_t kBasicMeleeAttack = 47;
constexpr std::uint16_t kConsumeItem = 78;
constexpr std::uint16_t kSelectNpc = 63;
constexpr std::uint16_t kScriptAnswer = 65;
constexpr std::uint16_t kPortalScript = 112;
constexpr std::uint16_t kQuestRequest = 119;
constexpr std::uint16_t kSetField = 141;
constexpr std::uint16_t kDropPickup = 246;
constexpr std::uint16_t kScriptMessage = 363;
constexpr std::uint16_t kOpenShop = 364;
constexpr std::uint16_t kShopResult = 365;
constexpr std::uint16_t kShopRequest = 66;
constexpr std::uint16_t kUserTeleport = 234;
constexpr std::uint16_t kQuestResult = 242;
constexpr std::uint16_t kMessage = 38;
constexpr std::uint16_t kMacroInit = 140;
constexpr std::uint16_t kQuickslotInit = 175;
constexpr std::uint16_t kSkillCooldown = 276;
constexpr std::uint16_t kFunctionKeyInit = 398;

struct Writer {
    std::vector<std::uint8_t> bytes;

    void u8(std::uint8_t value) { bytes.push_back(value); }

    void u16(std::uint16_t value) {
        u8(static_cast<std::uint8_t>(value));
        u8(static_cast<std::uint8_t>(value >> 8));
    }

    void u32(std::uint32_t value) {
        u16(static_cast<std::uint16_t>(value));
        u16(static_cast<std::uint16_t>(value >> 16));
    }

    void string(std::string_view value) {
        if (value.size() > 0xFFFF)
            throw std::length_error("v95 string too long");
        u16(static_cast<std::uint16_t>(value.size()));
        bytes.insert(bytes.end(), value.begin(), value.end());
    }
};

std::map<std::uint8_t, std::uint32_t> readEquipment(PacketReader& packet) {
    std::map<std::uint8_t, std::uint32_t> equipment;
    for (auto part = packet.u8(); part != 0xFF; part = packet.u8())
        equipment[part] = packet.u32();
    for (auto part = packet.u8(); part != 0xFF; part = packet.u8())
        packet.u32();
    return equipment;
}

Avatar decodeAvatarImpl(PacketReader& packet, bool rosterTail) {
    Avatar avatar;
    avatar.id = packet.u32();
    avatar.name = packet.fixed(13);
    avatar.gender = packet.u8();
    avatar.look[3] = packet.u8();
    avatar.look[0] = packet.u32();
    const auto hair = packet.u32();
    avatar.look[1] = hair - hair % 10;
    avatar.look[2] = hair % 10;

    packet.skip(24);
    avatar.level = packet.u8();
    avatar.job = packet.u16();
    packet.skip(8);
    avatar.hp = packet.u32();
    avatar.maxHp = packet.u32();
    avatar.mp = packet.u32();
    avatar.maxMp = packet.u32();
    packet.skip(2);
    if (isExtendedJob(avatar.job)) {
        const auto statCount = packet.u8();
        packet.skip(static_cast<std::size_t>(statCount) * 2);
    } else {
        packet.skip(2);
    }

    packet.skip(4 + 2 + 4);
    avatar.map = packet.u32();
    packet.u8();
    packet.u32();
    avatar.subJob = packet.u16();
    packet.skip(1 + 1 + 4 + 1 + 4);
    const auto equipment = readEquipment(packet);
    packet.skip(4 + 12);
    avatar.look[4] = equipment.contains(5) ? equipment.at(5) : 0;
    avatar.look[5] = equipment.contains(6) ? equipment.at(6) : 0;
    avatar.look[6] = equipment.contains(7) ? equipment.at(7) : 0;
    avatar.look[7] = equipment.contains(11) ? equipment.at(11) : 0;
    if (rosterTail) {
        packet.skip(1);
        if (packet.u8()) packet.skip(16);
    }
    return avatar;
}

void sendKeepAlive(Session& channel) {
    Writer alive;
    alive.u16(kChannelKeepAliveRequest);
    channel.send(alive.bytes);
}

void applyStatUpdate(FieldEntry& entry, const StatUpdate& update) {
    if (update.level) entry.level = *update.level;
    if (update.job) entry.job = *update.job;
    if (update.hp) entry.hp = *update.hp;
    if (update.maxHp) entry.maxHp = *update.maxHp;
    if (update.mp) entry.mp = *update.mp;
    if (update.maxMp) entry.maxMp = *update.maxMp;
    if (update.experience) entry.experience = *update.experience;
    if (update.mesos) entry.mesos = *update.mesos;
}

void applyInventory(FieldEntry& entry, const std::vector<InventoryOperationState>& operations) {
    for (const auto& operation : operations) {
        const auto inventory = static_cast<std::uint8_t>(
            operation.inventory == 1 && operation.position < 0 ? 0 : operation.inventory);
        const auto find = [&](std::int16_t position) {
            return std::find_if(entry.inventory.begin(), entry.inventory.end(), [&](const auto& item) {
                return item.inventory == inventory && item.position == position;
            });
        };
        auto item = find(operation.position);
        switch (operation.operation) {
            case 0:
                if (!operation.item) break;
                { auto incoming=*operation.item; incoming.inventory=inventory;
                  if (item == entry.inventory.end()) entry.inventory.push_back(std::move(incoming));
                  else *item = std::move(incoming); }
                break;
            case 1: if (item != entry.inventory.end()) item->quantity = operation.quantity; break;
            case 2: if (item != entry.inventory.end()) {
                item->position = operation.newPosition;
                item->inventory = static_cast<std::uint8_t>(
                    operation.inventory == 1 && operation.newPosition < 0 ? 0 : operation.inventory);
            } break;
            case 3: if (item != entry.inventory.end()) entry.inventory.erase(item); break;
            case 4: break; // equipment growth EXP does not change the window's item identity
            default: break;
        }
    }
}

void applySkills(FieldEntry& entry, const std::vector<SkillRecordState>& updates) {
    for (const auto& update : updates) {
        auto found=std::find_if(entry.skills.begin(),entry.skills.end(),[&](const auto& skill){return skill.skillId==update.skillId;});
        if(update.level==0) { if(found!=entry.skills.end()) entry.skills.erase(found); }
        else if(found==entry.skills.end()) entry.skills.push_back(update);
        else *found=update;
    }
}

void applyQuest(FieldEntry& entry, QuestRecordState update) {
    auto found=std::find_if(entry.quests.begin(),entry.quests.end(),[&](const auto& quest){return quest.questId==update.questId;});
    if(update.state==0) { if(found!=entry.quests.end()) entry.quests.erase(found); }
    else if(found==entry.quests.end()) entry.quests.push_back(std::move(update));
    else *found=std::move(update);
}

}  // namespace

Avatar decodeAvatarData(PacketReader& packet, bool rosterTail) {
    return decodeAvatarImpl(packet, rosterTail);
}

Gateway::Gateway(std::string host, std::uint16_t port)
    : host_(std::move(host)), port_(port) {
    for (std::uint8_t index = 0; index < machineId_.size(); ++index)
        machineId_[index] = static_cast<std::uint8_t>(0xA0 + index);
}

Gateway::~Gateway() = default;

LoginResult Gateway::login(std::string_view username, std::string_view password) {
    login_ = std::make_unique<Session>(host_, port_);

    Writer request;
    request.u16(kCheckPasswordRequest);
    request.string(username);
    request.string(password);
    for (const auto value : machineId_) request.u8(value);
    request.u32(0);
    request.u8(2);
    request.u8(0);
    request.u8(0);
    request.u32(0);
    login_->send(request.bytes);

    const auto bytes = login_->receive();
    PacketReader packet{bytes};
    if (packet.u16() != kCheckPasswordResult)
        throw std::runtime_error("expected CheckPasswordResult");

    LoginResult result;
    result.code = packet.u8();
    packet.skip(1);
    packet.u32();
    if (result.code) return result;

    packet.u32();
    packet.skip(1 + 1 + 2 + 1);
    packet.string();
    packet.skip(1 + 1 + 8 + 8);
    result.slots = packet.u32();
    packet.skip(1 + 1);
    for (auto& value : clientKey_) value = packet.u8();
    return result;
}

std::vector<World> Gateway::worlds() {
    if (!login_) throw std::logic_error("v95 login required");

    Writer request;
    request.u16(kWorldRequest);
    login_->send(request.bytes);

    std::vector<World> worlds;
    for (;;) {
        const auto bytes = login_->receive();
        PacketReader packet{bytes};
        if (packet.u16() != kWorldInfo) continue;

        const auto id = packet.u8();
        if (id == 0xFF) break;
        World world{id, packet.string(), {}};
        packet.skip(1);
        packet.string();
        packet.skip(2 + 2 + 1);
        const auto channelCount = packet.u8();
        for (unsigned index = 0; index < channelCount; ++index) {
            Channel channel;
            channel.name = packet.string();
            channel.users = packet.u32();
            packet.u8();
            channel.id = packet.u8();
            packet.u8();
            world.channels.push_back(std::move(channel));
        }
        const auto balloons = packet.u16();
        if (balloons) throw std::runtime_error("unsupported v95 world balloons");
        worlds.push_back(std::move(world));
    }
    return worlds;
}

std::vector<Avatar> Gateway::characters(std::uint8_t world, std::uint8_t channel) {
    Writer request;
    request.u16(kSelectWorld);
    request.u8(2);
    request.u8(world);
    request.u8(channel);
    request.u32(0);
    login_->send(request.bytes);

    for (;;) {
        const auto bytes = login_->receive();
        PacketReader packet{bytes};
        if (packet.u16() != kSelectWorldResult) continue;
        if (const auto code = packet.u8())
            throw std::runtime_error("SelectWorld rejected: " + std::to_string(code));
        const auto count = packet.u8();
        roster_.clear();
        for (unsigned index = 0; index < count; ++index)
            roster_.push_back(decodeAvatarData(packet, true));
        const auto secondaryPasswordMode = packet.u8();
        if (secondaryPasswordMode > static_cast<std::uint8_t>(SecondaryPasswordMode::disabled))
            throw std::runtime_error("unsupported v95 secondary-password mode");
        secondaryPasswordMode_ = static_cast<SecondaryPasswordMode>(secondaryPasswordMode);
        packet.skip(4 + 4);
        return roster_;
    }
}

bool Gateway::migrate(std::size_t character, std::string_view pic) {
    if (character >= roster_.size()) throw std::out_of_range("v95 character index");

    Writer select;
    if (secondaryPasswordMode_ == SecondaryPasswordMode::initialize) {
        select.u16(kEnableSecondaryPassword);
        select.u8(1);
        select.u32(roster_[character].id);
        select.string("");
        select.string("");
        select.string(pic);
    } else {
        select.u16(kSelectCharacter);
        select.string(pic);
        select.u32(roster_[character].id);
        select.string("");
        select.string("");
    }
    login_->send(select.bytes);

    std::array<std::uint8_t, 4> address{};
    std::uint16_t port{};
    for (;;) {
        const auto bytes = login_->receive();
        PacketReader packet{bytes};
        const auto opcode = packet.u16();
        if (opcode == kMigrationRejected) return false;
        if (opcode != kMigrationResult) continue;
        if (packet.u8()) return false;
        packet.u8();
        for (auto& value : address) value = packet.u8();
        port = packet.u16();
        if (packet.u32() != roster_[character].id)
            throw std::runtime_error("migration character changed");
        break;
    }

    login_->close();
    const auto host = std::to_string(address[0]) + "." + std::to_string(address[1]) + "."
        + std::to_string(address[2]) + "." + std::to_string(address[3]);
    channel_ = std::make_unique<Session>(host, port);

    Writer connect;
    connect.u16(kChannelConnect);
    connect.u32(roster_[character].id);
    for (const auto value : machineId_) connect.u8(value);
    connect.u8(0);
    connect.u8(0);
    for (const auto value : clientKey_) connect.u8(value);
    channel_->send(connect.bytes);

    for (unsigned index = 0; index < 64; ++index) {
        const auto bytes = channel_->receive();
        PacketReader packet{bytes};
        const auto opcode = packet.u16();
        if (opcode == static_cast<std::uint16_t>(FieldOpcode::KeepAlive))
            sendKeepAlive(*channel_);
        if (opcode == kSetField) {
            fieldEntry_ = decodeFieldEntry(packet);
            if (fieldEntry_.characterId != roster_[character].id)
                throw std::runtime_error("SetField character changed");
            enteredField_ = true;
            return true;
        }
    }
    throw std::runtime_error("migration produced no SetField");
}

std::vector<std::uint8_t> buildDeleteCharacterPacket(std::string_view pic,
                                                      std::uint32_t characterId) {
    Writer request;
    request.u16(kDeleteCharacter);
    request.string(pic);
    request.u32(characterId);
    return request.bytes;
}

std::uint8_t Gateway::deleteCharacter(std::size_t character, std::string_view pic) {
    if (!login_) throw std::logic_error("v95 login required");
    if (character >= roster_.size()) throw std::out_of_range("v95 character index");
    const auto characterId = roster_[character].id;
    login_->send(buildDeleteCharacterPacket(pic, characterId));
    for (unsigned index = 0; index < 64; ++index) {
        const auto bytes = login_->receive();
        PacketReader packet{bytes};
        if (packet.u16() != kDeleteCharacterResult) continue;
        if (packet.u32() != characterId)
            throw std::runtime_error("DeleteCharacterResult character changed");
        const auto result = packet.u8();
        if (result == 0) roster_.erase(roster_.begin() + static_cast<std::ptrdiff_t>(character));
        return result;
    }
    throw std::runtime_error("delete produced no DeleteCharacterResult");
}

std::vector<std::uint8_t> buildCreateCharacterPacket(std::string_view name, std::uint32_t race,
    std::uint16_t subJob, const std::array<std::int64_t, 8>& look, std::uint8_t gender) {
    Writer request;
    request.u16(kCreateCharacter);
    request.string(name);
    request.u32(race);
    request.u16(subJob);
    for (const auto value : look) {
        if (value < 0 || value > UINT32_MAX) throw std::out_of_range("v95 starter item id");
        request.u32(static_cast<std::uint32_t>(value));
    }
    request.u8(gender);
    return request.bytes;
}

std::uint8_t Gateway::createCharacter(std::string_view name, std::uint32_t race,
    std::uint16_t subJob, const std::array<std::int64_t, 8>& look, std::uint8_t gender) {
    if (!login_) throw std::logic_error("v95 login required");
    login_->send(buildCreateCharacterPacket(name, race, subJob, look, gender));
    for (unsigned index = 0; index < 64; ++index) {
        const auto bytes = login_->receive();
        PacketReader packet{bytes};
        if (packet.u16() != kCreateCharacterResult) continue;
        const auto result = packet.u8();
        if (result == 0) roster_.push_back(decodeAvatarData(packet, false));
        return result;
    }
    throw std::runtime_error("create produced no CreateNewCharacterResult");
}

std::vector<std::uint16_t> Gateway::pollChannel() {
    if (!channel_) return {};

    std::vector<std::uint16_t> opcodes;
    for (auto& bytes : channel_->poll()) {
        PacketReader packet{bytes};
        const auto opcode = packet.u16();
        opcodes.push_back(opcode);
        try {
            if (opcode == kSetField) {
                auto update = decodeFieldEntry(packet);
                // Ordinary transfers use a compact SetField without a
                // character block; merge it into the established state.
                applySetFieldUpdate(fieldEntry_, std::move(update));
                fieldState_.clear();
                fieldUpdatePending_ = true;
            } else if (opcode == kInventoryOperation) {
                inventoryOperations_ = decodeInventoryOperation(packet);
                applyInventory(fieldEntry_, inventoryOperations_);
            } else if (opcode == kStatChanged) {
                applyStatUpdate(fieldEntry_, decodeStatChanged(packet));
            } else if (opcode == kTemporaryStatSet) {
                temporaryStats_ = decodeTemporaryStat(packet, false);
            } else if (opcode == kTemporaryStatReset) {
                temporaryStats_ = decodeTemporaryStat(packet, true);
            } else if (opcode == kSkillRecords) {
                skillRecords_ = decodeSkillRecords(packet);
                applySkills(fieldEntry_, skillRecords_);
            } else if (opcode == kSkillCooldown) {
                const auto update=decodeSkillCooldown(packet);
                auto found=std::find_if(fieldEntry_.cooldowns.begin(),fieldEntry_.cooldowns.end(),[&](const auto& value){return value.skillId==update.skillId;});
                if(update.seconds==0) { if(found!=fieldEntry_.cooldowns.end()) fieldEntry_.cooldowns.erase(found); }
                else if(found==fieldEntry_.cooldowns.end()) fieldEntry_.cooldowns.push_back(update);
                else *found=update;
            } else if (opcode == kMacroInit) {
                configState_.macros=decodeMacros(packet); configState_.hasMacros=true;
            } else if (opcode == kFunctionKeyInit) {
                configState_.functionKeys=decodeFunctionKeys(packet); configState_.hasFunctionKeys=true;
            } else if (opcode == kQuickslotInit) {
                configState_.quickslots=decodeQuickslots(packet); configState_.hasQuickslots=true;
            } else if (opcode == kMessage) {
                applyQuest(fieldEntry_,decodeQuestRecordMessage(packet));
            } else if (opcode == kScriptMessage) {
                scriptMessage_ = decodeScriptMessage(packet);
            } else if (opcode == kUserTeleport) {
                packet.u8();
                teleportPending_ = packet.u8();
            } else if (opcode == kQuestResult) {
                questResult_ = decodeQuestResult(packet);
            } else if (opcode == kOpenShop) {
                shop_ = decodeOpenShop(packet);
            } else if (opcode == kShopResult) {
                shopResult_ = decodeShopResult(packet);
            } else if (opcode >= 211 && opcode <= 214) {
                attackHits_ = decodeUserAttack(packet);
            } else {
                const auto result = fieldState_.apply(opcode, packet);
                if (result == FieldApply::Unknown)
                    diagnostics_.push_back({opcode, bytes.size()});
                if (result == FieldApply::KeepAlive)
                    sendKeepAlive(*channel_);
            }
        } catch (const std::runtime_error&) {
            // A malformed or unsupported packet is skipped without touching
            // field state; the opcode stays recorded for diagnostics.
        }
    }
    return opcodes;
}

std::optional<FieldEntry> Gateway::takeFieldUpdate() {
    if (!fieldUpdatePending_) return std::nullopt;
    fieldUpdatePending_ = false;
    return fieldEntry_;
}

std::optional<std::uint8_t> Gateway::takeTeleport() {
    auto result = teleportPending_;
    teleportPending_.reset();
    return result;
}

std::optional<QuestResultState> Gateway::takeQuestResult() {
    auto result = questResult_;
    questResult_.reset();
    return result;
}

std::optional<ShopResultState> Gateway::takeShopResult() {
    auto result = shopResult_;
    shopResult_.reset();
    return result;
}

std::vector<std::uint8_t> buildMovementPacket(std::uint8_t fieldKey, std::int16_t fromX,
                                              std::int16_t fromY, std::int16_t toX,
                                              std::int16_t toY, std::int16_t vx,
                                              std::int16_t vy, std::int16_t foothold,
                                              std::uint8_t action,
                                              std::uint16_t elapsedMilliseconds) {
    Writer movement;
    movement.u16(kMovement);
    movement.u32(0);
    movement.u32(0);
    movement.u8(fieldKey);
    movement.u32(0);
    movement.u32(0);
    // Field CRC is diagnostic-only on this server; remaining client CRC fields
    // are unused.
    movement.u32(0);
    movement.u32(0);
    movement.u32(0);
    movement.u16(static_cast<std::uint16_t>(fromX));
    movement.u16(static_cast<std::uint16_t>(fromY));
    movement.u16(static_cast<std::uint16_t>(vx));
    movement.u16(static_cast<std::uint16_t>(vy));
    movement.u8(1);
    movement.u8(0);
    movement.u16(static_cast<std::uint16_t>(toX));
    movement.u16(static_cast<std::uint16_t>(toY));
    movement.u16(static_cast<std::uint16_t>(vx));
    movement.u16(static_cast<std::uint16_t>(vy));
    movement.u16(static_cast<std::uint16_t>(foothold));
    movement.u16(0);
    movement.u16(0);
    movement.u8(action);
    movement.u16(elapsedMilliseconds);
    return movement.bytes;
}

std::vector<std::uint8_t> buildMobMovementPacket(std::uint32_t objectId,
                                                  std::int16_t sequence,
                                                  std::int16_t x, std::int16_t y,
                                                  std::int16_t foothold,
                                                  std::uint8_t action,
                                                  std::uint16_t elapsedMilliseconds) {
    Writer movement;
    movement.u16(kMobMovement);
    movement.u32(objectId);
    movement.u16(static_cast<std::uint16_t>(sequence));
    movement.u8(0);
    movement.u8(action);
    movement.u32(0);
    movement.u32(0);
    movement.u32(0);
    movement.u8(0);
    movement.u32(0);
    movement.u32(static_cast<std::uint32_t>(static_cast<std::int32_t>(x)));
    movement.u32(static_cast<std::uint32_t>(static_cast<std::int32_t>(y)));
    movement.u32(0);
    movement.u16(static_cast<std::uint16_t>(x));
    movement.u16(static_cast<std::uint16_t>(y));
    movement.u16(0);
    movement.u16(0);
    movement.u8(1);
    movement.u8(0);
    movement.u16(static_cast<std::uint16_t>(x));
    movement.u16(static_cast<std::uint16_t>(y));
    movement.u16(0);
    movement.u16(0);
    movement.u16(static_cast<std::uint16_t>(foothold));
    movement.u16(0);
    movement.u16(0);
    movement.u8(action);
    movement.u16(elapsedMilliseconds);
    movement.u8(0);
    movement.u8(0);
    movement.u8(0);
    movement.u8(0);
    movement.u32(0);
    return movement.bytes;
}

std::vector<std::uint8_t> buildTransferFieldPacket(std::uint8_t fieldKey, std::uint32_t targetMap) {
    Writer transfer;
    transfer.u16(kTransferField);
    transfer.u8(fieldKey);
    transfer.u32(targetMap);
    transfer.string({});
    transfer.u8(0);
    transfer.u8(0);
    transfer.u8(0);
    return transfer.bytes;
}

std::vector<std::uint8_t> buildPortalTransferPacket(std::uint8_t fieldKey, std::uint32_t targetMap,
                                                     std::string_view portalName,
                                                     std::int16_t x, std::int16_t y) {
    Writer transfer;
    transfer.u16(kTransferField);
    transfer.u8(fieldKey);
    transfer.u32(targetMap);
    transfer.string(portalName);
    transfer.u16(static_cast<std::uint16_t>(x));
    transfer.u16(static_cast<std::uint16_t>(y));
    transfer.u8(0);
    transfer.u8(0);
    transfer.u8(0);
    return transfer.bytes;
}

std::vector<std::uint8_t> buildQuestScriptPacket(std::uint16_t questId, std::uint32_t npcTemplateId,
                                                  bool completion, std::int16_t x, std::int16_t y) {
    Writer request;
    request.u16(kQuestRequest);
    request.u8(completion ? 5 : 4);
    request.u16(questId);
    request.u32(npcTemplateId);
    request.u16(static_cast<std::uint16_t>(x));
    request.u16(static_cast<std::uint16_t>(y));
    return request.bytes;
}

std::vector<std::uint8_t> buildQuestCompletePacket(std::uint16_t questId, std::uint32_t npcTemplateId,
                                                    std::int16_t x, std::int16_t y, std::int32_t rewardIndex) {
    Writer request;
    request.u16(kQuestRequest);
    request.u8(2);
    request.u16(questId);
    request.u32(npcTemplateId);
    request.u32(0);
    request.u16(static_cast<std::uint16_t>(x));
    request.u16(static_cast<std::uint16_t>(y));
    request.u32(static_cast<std::uint32_t>(rewardIndex));
    return request.bytes;
}

std::vector<std::uint8_t> buildConsumeItemPacket(std::int16_t position, std::uint32_t itemId) {
    Writer request;
    request.u16(kConsumeItem);
    request.u32(0);
    request.u16(static_cast<std::uint16_t>(position));
    request.u32(itemId);
    return request.bytes;
}

void Gateway::sendMovement(std::int16_t fromX, std::int16_t fromY, std::int16_t toX,
                           std::int16_t toY, std::int16_t vx, std::int16_t vy,
                           std::int16_t foothold, std::uint8_t action,
                           std::uint16_t elapsedMilliseconds) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildMovementPacket(fieldEntry_.fieldKey, fromX, fromY, toX, toY, vx, vy,
        foothold, action, elapsedMilliseconds));
}

void Gateway::sendConsumeItem(std::int16_t position, std::uint32_t itemId) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildConsumeItemPacket(position, itemId));
}

void Gateway::sendMobMovement(std::uint32_t objectId, std::int16_t sequence,
                              std::int16_t x, std::int16_t y, std::int16_t foothold,
                              std::uint8_t action, std::uint16_t elapsedMilliseconds) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildMobMovementPacket(objectId, sequence, x, y, foothold,
        action, elapsedMilliseconds));
}

void Gateway::sendPortal(std::string_view name, std::string_view script, std::uint32_t targetMap, std::int16_t x,
                         std::int16_t y, std::int16_t portalX, std::int16_t portalY) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");

    if (script.empty()) {
        channel_->send(buildPortalTransferPacket(fieldEntry_.fieldKey, targetMap, name, x, y));
        return;
    }
    Writer portal;
    portal.u16(kPortalScript);
    portal.u8(fieldEntry_.fieldKey);
    portal.string(name);
    portal.u16(static_cast<std::uint16_t>(x));
    portal.u16(static_cast<std::uint16_t>(y));
    (void)portalX;
    (void)portalY;
    channel_->send(portal.bytes);
}

void Gateway::sendTransferField(std::uint32_t targetMap) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildTransferFieldPacket(fieldEntry_.fieldKey, targetMap));
}

void Gateway::sendQuestScript(std::uint16_t questId, std::uint32_t npcTemplateId, bool completion,
                              std::int16_t x, std::int16_t y) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildQuestScriptPacket(questId, npcTemplateId, completion, x, y));
}

void Gateway::sendQuestAccept(std::uint16_t questId, std::uint32_t npcTemplateId,
                              std::int16_t x, std::int16_t y) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    Writer request;
    request.u16(kQuestRequest);
    request.u8(1);
    request.u16(questId);
    request.u32(npcTemplateId);
    request.u32(0);
    request.u16(static_cast<std::uint16_t>(x));
    request.u16(static_cast<std::uint16_t>(y));
    channel_->send(request.bytes);
}

void Gateway::sendQuestComplete(std::uint16_t questId, std::uint32_t npcTemplateId,
                                std::int16_t x, std::int16_t y, std::int32_t rewardIndex) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildQuestCompletePacket(questId, npcTemplateId, x, y, rewardIndex));
}

void Gateway::sendPickup(std::uint32_t objectId, std::int16_t x, std::int16_t y) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");

    // DropPickUpRequest: field key, client update time, player point, drop
    // object id, and client CRC. The server validates the key and id; the
    // timestamp and CRC are retained as protocol fields and are zero here.
    Writer pickup;
    pickup.u16(kDropPickup);
    pickup.u8(fieldEntry_.fieldKey);
    pickup.u32(0);
    pickup.u16(static_cast<std::uint16_t>(x));
    pickup.u16(static_cast<std::uint16_t>(y));
    pickup.u32(objectId);
    pickup.u32(0);
    channel_->send(pickup.bytes);
}

void Gateway::sendBasicMeleeAttack(std::uint32_t mobId, std::int16_t x, std::int16_t y,
                                   std::uint32_t damage) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");

    // UserMeleeAttack (47), one mob/one damage. The v95 handler consumes the
    // complete fixed header before the per-mob hit record.
    Writer attack;
    attack.u16(kBasicMeleeAttack);
    attack.u8(fieldEntry_.fieldKey);
    attack.u32(0);
    attack.u32(0);
    attack.u8(0x11);
    attack.u32(0);
    attack.u32(0);
    attack.u32(0);
    attack.u8(0);
    attack.u32(0);
    attack.u32(0);
    attack.u32(0);
    attack.u32(0);
    attack.u8(0);
    attack.u16(0);
    attack.u32(0);
    attack.u8(0);
    attack.u8(0);
    attack.u32(0);
    attack.u32(0);
    attack.u8(0);
    attack.u8(0);
    attack.u8(0);
    attack.u8(0);
    attack.u16(0);
    attack.u16(0);
    attack.u16(0);
    attack.u16(0);
    attack.u16(0);
    attack.u32(mobId);
    attack.u8(0);
    attack.u8(0);
    attack.u8(0);
    attack.u8(0);
    attack.u16(static_cast<std::uint16_t>(x));
    attack.u16(static_cast<std::uint16_t>(y));
    attack.u16(0);
    attack.u16(0);
    attack.u16(0);
    attack.u32(damage);
    attack.u32(0);
    attack.u16(static_cast<std::uint16_t>(x));
    attack.u16(static_cast<std::uint16_t>(y));
    channel_->send(attack.bytes);
}

std::vector<std::uint8_t> buildReactorHitPacket(std::uint32_t objectId, std::int16_t delay,
                                                std::uint32_t skillId) {
    Writer packet;
    packet.u16(249);
    packet.u32(objectId);
    packet.u32(0);
    packet.u32(0);
    packet.u16(static_cast<std::uint16_t>(delay));
    packet.u32(skillId);
    return packet.bytes;
}

void Gateway::sendReactorHit(std::uint32_t objectId, std::int16_t delay, std::uint32_t skillId) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildReactorHitPacket(objectId, delay, skillId));
}

std::vector<std::uint8_t> buildShopRequestPacket(std::uint8_t request, std::uint16_t position,
                                                 std::uint32_t itemId, std::uint16_t quantity,
                                                 std::uint32_t price) {
    Writer packet;
    packet.u16(kShopRequest);
    packet.u8(request);
    if (request == 0 || request == 1) {
        packet.u16(position);
        packet.u32(itemId);
        packet.u16(quantity);
        if (request == 0) packet.u32(price);
    } else if (request == 2) {
        packet.u16(position);
    }
    return packet.bytes;
}

void Gateway::sendShopRequest(std::uint8_t request, std::uint16_t position,
                              std::uint32_t itemId, std::uint16_t quantity, std::uint32_t price) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    channel_->send(buildShopRequestPacket(request, position, itemId, quantity, price));
    if (request == 3) shop_.reset();
}

void Gateway::sendSelectNpc(std::uint32_t objectId, std::int16_t x, std::int16_t y) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");

    Writer select;
    select.u16(kSelectNpc);
    select.u32(objectId);
    select.u16(static_cast<std::uint16_t>(x));
    select.u16(static_cast<std::uint16_t>(y));
    channel_->send(select.bytes);
}

void Gateway::sendScriptAnswer(std::uint8_t messageType, std::uint8_t action,
                               std::string_view text, std::int32_t value) {
    if (!channel_ || !enteredField_) throw std::logic_error("v95 field entry required");
    if (!scriptMessage_) throw std::logic_error("no active v95 script message");
    if (scriptMessage_->type != messageType) throw std::invalid_argument("stale v95 script message type");
    if (action != 0 && action != 1 && action != 0xFF) throw std::invalid_argument("invalid v95 script action");

    Writer answer;
    answer.u16(kScriptAnswer);
    answer.u8(messageType);
    answer.u8(action);
    if (action == 1) {
        if (messageType == 3 || messageType == 14) {
            answer.string(text);
        } else if (messageType == 4 || messageType == 5 || messageType == 15) {
            answer.u32(static_cast<std::uint32_t>(value));
        }
    }
    channel_->send(answer.bytes);
    scriptMessage_.reset();
}

}  // namespace archive::v95
