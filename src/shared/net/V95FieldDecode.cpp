#include "V95FieldDecode.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <stdexcept>

namespace archive::v95 {

void PacketReader::need(std::size_t count) const {
    if (position_ + count > bytes_.size())
        throw std::runtime_error("truncated v95 packet");
}

std::uint8_t PacketReader::u8() {
    need(1);
    return bytes_[position_++];
}

std::uint16_t PacketReader::u16() {
    const auto low = u8();
    return std::uint16_t(low | std::uint16_t(u8()) << 8);
}

std::int16_t PacketReader::i16() {
    return static_cast<std::int16_t>(u16());
}

std::uint32_t PacketReader::u32() {
    const auto low = u16();
    return std::uint32_t(low) | std::uint32_t(u16()) << 16;
}

std::uint64_t PacketReader::u64() {
    const auto low = u32();
    return std::uint64_t(low) | std::uint64_t(u32()) << 32;
}

double PacketReader::f64() { return std::bit_cast<double>(u64()); }

void PacketReader::skip(std::size_t count) {
    need(count);
    position_ += count;
}

std::string PacketReader::string() {
    const auto length = u16();
    need(length);
    std::string value(reinterpret_cast<const char*>(bytes_.data() + position_), length);
    position_ += length;
    return value;
}

std::string PacketReader::fixed(std::size_t count) {
    need(count);
    std::size_t length = 0;
    while (length < count && bytes_[position_ + length]) ++length;
    std::string value(reinterpret_cast<const char*>(bytes_.data() + position_), length);
    position_ += count;
    return value;
}

bool isExtendedJob(std::uint16_t job) {
    return job / 1000 == 3 || job / 100 == 22 || job == 2001;
}

namespace {

bool needsMasterLevel(std::uint32_t skillId) {
    constexpr auto ignored = std::to_array<std::uint32_t>({1120012,1220013,1320011,2120009,2220009,
        2320010,3120010,3120011,3220009,3220010,4120010,4220009,5120011,5220012,32120009,33120010});
    if (std::find(ignored.begin(), ignored.end(), skillId) != ignored.end()) return false;
    const auto job = skillId / 10000;
    const bool evan = job / 100 == 22 || job == 2001;
    const bool dual = job / 10 == 43;
    const auto jobLevel = job % 100 == 0 || job == 2001 ? 1U :
        (dual ? (job - 430) / 2 : job % 10) + 2;
    if (evan) return jobLevel == 9 || jobLevel == 10 || skillId == 22111001 ||
        skillId == 22141002 || skillId == 22140000;
    if (dual) return jobLevel == 4 || skillId == 4311003 || skillId == 4321000 ||
        skillId == 4331002 || skillId == 4331005;
    return job != 100 * (job / 100) && job % 10 == 2;
}

InventoryItemState decodeItem(PacketReader& in, std::uint8_t inventory, std::int16_t position) {
    InventoryItemState item; item.inventory=inventory; item.position=position;
    item.itemType=in.u8(); item.itemId=in.u32(); item.cash=in.u8()!=0;
    if(item.cash) in.u64();
    in.u64();
    switch(item.itemType) {
        case 1:
            item.upgradeSlots=in.u8(); item.upgrades=in.u8();
            in.skip(15 * 2);
            in.string(); item.attributes=in.u16(); in.u8(); item.level=in.u8();
            in.skip(4 + 4 + 4); item.grade=in.u8(); in.u8(); in.skip(5 * 2);
            if(!item.cash) in.u64();
            in.skip(8 + 4);
            item.quantity=1;
            break;
        case 2:
            item.quantity=in.i16(); in.string(); item.attributes=in.u16();
            if(item.itemId/10000==207 || item.itemId/10000==233) in.u64();
            break;
        case 3:
            in.skip(13); item.level=in.u8(); in.skip(2 + 1 + 8 + 2 + 2 + 4);
            item.attributes=in.u16(); item.quantity=1;
            break;
        default: throw std::runtime_error("unsupported inventory item type");
    }
    return item;
}

void decodeEquipList(PacketReader& in, std::uint8_t inventory, std::vector<InventoryItemState>& items) {
    for (auto position=in.i16(); position!=0; position=in.i16())
        items.push_back(decodeItem(in, inventory, position));
}

void decodeBundleList(PacketReader& in, std::uint8_t inventory, std::vector<InventoryItemState>& items) {
    for (auto position=in.u8(); position!=0; position=in.u8())
        items.push_back(decodeItem(in, inventory, position));
}

} // namespace

FieldEntry decodeFieldEntry(PacketReader& in) {
    FieldEntry entry;
    in.skip(2 + 4 + 4);
    entry.fieldKey = in.u8();
    const auto characterData = in.u8();
    if (!characterData) {
        // Non-migration SetField used for portal warps, scripted warps,
        // death, and revive. It carries only the destination map/portal and
        // current HP, followed by the server timestamp.
        in.skip(2); // notifier check
        in.u8(); // isRevive
        entry.map = in.u32();
        entry.portal = in.u8();
        entry.hp = in.u32();
        in.u8(); // chase-enable flag
        in.skip(8); // FILETIME server timestamp
        return entry;
    }
    in.skip(2 + 12 + 8 + 1 + 1);
    entry.characterId = in.u32();
    entry.name = in.fixed(13);
    in.skip(1 + 1 + 4 + 4 + 24);
    entry.level = in.u8();
    entry.job = in.u16();
    in.skip(8);
    entry.hp = in.u32();
    entry.maxHp = in.u32();
    entry.mp = in.u32();
    entry.maxMp = in.u32();
    in.skip(2);
    if (isExtendedJob(entry.job)) {
        const auto count = in.u8();
        in.skip(std::size_t(count) * 2);
    } else {
        in.skip(2);
    }
    entry.experience = in.u32();
    in.skip(2 + 4);
    entry.map = in.u32();
    entry.portal = in.u8();
    in.skip(4 + 2); // play time, sub-job
    in.skip(1 + 1); // friend maximum, linked-character flag
    entry.mesos = in.u32();
    in.skip(5); // inventory capacities
    in.skip(8); // extended equip expiry
    decodeEquipList(in, 0, entry.inventory); // worn
    decodeEquipList(in, 0, entry.inventory); // worn cash
    decodeEquipList(in, 1, entry.inventory);
    decodeEquipList(in, 0, entry.inventory); // dragon
    decodeEquipList(in, 0, entry.inventory); // mechanic
    decodeBundleList(in, 2, entry.inventory);
    decodeBundleList(in, 3, entry.inventory);
    decodeBundleList(in, 4, entry.inventory);
    decodeBundleList(in, 5, entry.inventory);
    const auto skillCount=in.u16(); entry.skills.reserve(skillCount);
    for(unsigned i=0;i<skillCount;++i) {
        SkillRecordState skill; skill.skillId=in.u32(); skill.level=in.u32(); in.u64();
        if(needsMasterLevel(skill.skillId)) skill.masterLevel=in.u32();
        entry.skills.push_back(skill);
    }
    const auto cooldownCount=in.u16(); entry.cooldowns.reserve(cooldownCount);
    for(unsigned i=0;i<cooldownCount;++i)
        entry.cooldowns.push_back({in.u32(),in.u16()});
    const auto startedCount=in.u16(); entry.quests.reserve(startedCount);
    for(unsigned i=0;i<startedCount;++i)
        entry.quests.push_back({in.u16(),1,in.string(),0});
    const auto completedCount=in.u16();
    for(unsigned i=0;i<completedCount;++i)
        entry.quests.push_back({in.u16(),2,{},in.u64()});
    return entry;
}

void applySetFieldUpdate(FieldEntry& current, FieldEntry update) {
    if (update.characterId != 0 && current.characterId != 0 &&
        update.characterId != current.characterId)
        throw std::runtime_error("SetField character changed");
    if (update.characterId == 0) {
        current.fieldKey = update.fieldKey;
        current.map = update.map;
        current.portal = update.portal;
        current.hp = update.hp;
    } else {
        current = std::move(update);
    }
}

StatUpdate decodeStatChanged(PacketReader& in) {
    StatUpdate update;
    in.u8(); // exclusive-request flag
    const auto mask = in.u32();
    for (unsigned bit = 0; bit < 23; ++bit) {
        if (!(mask & (std::uint32_t(1) << bit))) continue;
        switch (bit) {
            case 4: update.level = in.u8(); break;
            case 5: update.job = in.u16(); break;
            case 10: update.hp = in.u32(); break;
            case 11: update.maxHp = in.u32(); break;
            case 12: update.mp = in.u32(); break;
            case 13: update.maxMp = in.u32(); break;
            case 16: update.experience = in.u32(); break;
            case 0: case 1: case 2: in.skip(bit == 0 ? 1 : 4); break;
            case 3: case 19: case 20: in.skip(8); break;
            case 6: case 7: case 8: case 9: case 17: in.skip(2); break;
            case 14: case 15: in.skip(2); break;
            case 18: update.mesos = in.u32(); break;
            case 21: in.skip(4); break;
            case 22: in.skip(4); break;
            default: throw std::runtime_error("unsupported StatChanged field");
        }
    }
    in.u8();
    in.u8();
    return update;
}

TemporaryStatUpdate decodeTemporaryStat(PacketReader& in, bool reset) {
    TemporaryStatUpdate update; update.reset = reset;
    for (std::size_t i = update.mask.size(); i-- > 0;) update.mask[i] = in.u32();
    if (reset) { in.u8(); return update; }

    constexpr auto order = std::to_array<std::uint16_t>({
        0,1,2,3,4,5,6,7,8,93,94,95,96,97,9,10,11,12,98,99,100,13,14,15,16,17,18,19,20,21,22,23,
        24,25,26,27,28,29,30,31,32,33,49,34,35,36,37,38,39,40,41,42,43,44,45,46,47,50,62,51,48,52,53,
        54,55,56,59,60,61,63,64,65,66,67,68,69,70,71,72,73,74,57,58,75,76,77,78,79,80,81,82,83,84,85,
        86,87,88,89,90,91,92,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,
        119,120,121,129
    });
    const auto active = [&](std::uint16_t index) {
        return index < 128 && (update.mask[index / 32] & (std::uint32_t{1} << (index % 32)));
    };
    for (const auto index : order) if (active(index)) {
        TemporaryStatOption option; option.index=index; option.value=in.u16(); option.reason=in.u32(); option.duration=in.u32();
        update.options.push_back(option);
    }
    in.u8(); // DefenseAtt_Elem
    in.u8(); // DefenseState_Stat
    if (active(90)||active(102)||active(103)||active(104)||active(105)) in.u8();
    if (active(116)) in.skip(22 * 4);
    if (active(117)) in.u32();
    const auto twoState = [&](std::uint16_t index, int kind) {
        if (!active(index)) return;
        in.u32(); in.u32(); in.u8(); in.u32();
        if (kind == 1) { in.u8(); in.u32(); }
        if (kind != 2) in.u16();
        if (index == 127) in.u32();
    };
    twoState(122,0); twoState(123,0); twoState(124,0); twoState(125,2); twoState(126,1); twoState(127,2);
    update.delay = in.u16();
    in.u8();
    return update;
}

ScriptMessageState decodeScriptMessage(PacketReader& in) {
    ScriptMessageState message;
    in.u8();
    message.speaker = in.u32();
    message.type = in.u8();
    message.param = in.u8();
    switch (message.type) {
        case 0:
            if (message.param & 0x04) in.u32();
            message.text = in.string();
            message.hasPrev = in.u8() != 0;
            message.hasNext = in.u8() != 0;
            break;
        case 2: case 5: case 13:
            message.text = in.string();
            break;
        case 3:
            message.text = in.string();
            in.string(); in.skip(4);
            break;
        case 4:
            message.text = in.string(); in.skip(12);
            break;
        default:
            throw std::runtime_error("unsupported ScriptMessage type");
    }
    return message;
}

std::vector<InventoryOperationState> decodeInventoryOperation(PacketReader& in) {
    in.u8();
    const auto count = in.u8();
    std::vector<InventoryOperationState> result; result.reserve(count);
    for (unsigned i=0;i<count;++i) {
        InventoryOperationState op; op.operation=in.u8(); op.inventory=in.u8(); op.position=in.i16();
        switch(op.operation) {
            case 0: {
                op.item=decodeItem(in,op.inventory,op.position); op.itemType=op.item->itemType;
                op.itemId=op.item->itemId; op.quantity=op.item->quantity;
                break;
            }
            case 1: op.quantity=in.i16(); break;
            case 2: op.newPosition=in.i16(); break;
            case 3: break;
            case 4: op.experience=in.u32(); break;
            default: throw std::runtime_error("unsupported inventory operation");
        }
        result.push_back(op);
    }
    in.u8();
    return result;
}

std::vector<SkillRecordState> decodeSkillRecords(PacketReader& in) {
    in.u8(); const auto count=in.u16(); std::vector<SkillRecordState> result; result.reserve(count);
    for(unsigned i=0;i<count;++i) { SkillRecordState skill; skill.skillId=in.u32(); skill.level=in.u32(); skill.masterLevel=in.u32(); in.u64(); result.push_back(skill); }
    in.u8(); return result;
}

QuestResultState decodeQuestResult(PacketReader& in) {
    QuestResultState result; result.type=in.u8();
    switch(result.type) {
        case 6: { const auto count=in.u16(); if(count!=1) throw std::runtime_error("unsupported quest timer count"); result.questId=in.u16(); result.time=in.u32(); break; }
        case 7: { const auto count=in.u16(); if(count!=1) throw std::runtime_error("unsupported quest timer count"); result.questId=in.u16(); break; }
        case 8: result.questId=in.u16(); result.time=in.u32(); break;
        case 9: result.questId=in.u16(); break;
        case 10: result.questId=in.u16(); result.templateId=in.u32(); result.nextQuestId=in.u16(); break;
        case 11: case 13: case 14: case 15: case 16: case 17: case 18: break;
        case 12: result.questId=in.u16(); break;
        default: throw std::runtime_error("unsupported quest result");
    }
    return result;
}

QuestRecordState decodeQuestRecordMessage(PacketReader& in) {
    const auto type=in.u8();
    QuestRecordState result;
    if(type==1) {
        result.questId=in.u16(); result.state=in.u8();
        if(result.state==0) in.u8();
        else if(result.state==1) result.value=in.string();
        else if(result.state==2) result.completedTime=in.u64();
        else throw std::runtime_error("unsupported quest record state");
    } else if(type==11) {
        result.questId=in.u16(); result.state=3; result.value=in.string();
    } else throw std::runtime_error("unsupported message type");
    return result;
}

std::vector<MacroState> decodeMacros(PacketReader& in) {
    const auto count=in.u8(); std::vector<MacroState> result; result.reserve(count);
    for(unsigned i=0;i<count;++i) { MacroState macro; macro.name=in.string(); macro.muted=in.u8()!=0;
        for(auto& skill:macro.skills) skill=in.u32(); result.push_back(std::move(macro)); }
    return result;
}

std::vector<FunctionKeyState> decodeFunctionKeys(PacketReader& in) {
    const auto defaults=in.u8()!=0; std::vector<FunctionKeyState> result;
    if(defaults) return result;
    result.reserve(89); for(unsigned i=0;i<89;++i) result.push_back({in.u8(),in.u32()});
    return result;
}

std::array<std::uint32_t,8> decodeQuickslots(PacketReader& in) {
    const auto custom=in.u8()!=0; std::array<std::uint32_t,8> result{};
    if(custom) for(auto& key:result) key=in.u32();
    return result;
}

SkillCooldownState decodeSkillCooldown(PacketReader& in) { return {in.u32(),in.u16()}; }

ShopState decodeOpenShop(PacketReader& in) {
    ShopState shop;
    shop.npcTemplateId = in.u32();
    const auto count = in.u16();
    shop.items.reserve(count);
    for (std::uint16_t index = 0; index < count; ++index) {
        ShopItemState item;
        item.itemId = in.u32(); item.price = in.u32(); item.discountRate = in.u8();
        item.tokenItemId = in.u32(); item.tokenPrice = in.u32();
        item.itemPeriod = in.u32(); item.levelLimited = in.u32();
        item.rechargeable = item.itemId / 10000 == 207 || item.itemId / 10000 == 233;
        if (item.rechargeable) { item.unitPrice = in.f64(); item.maxPerSlot = in.u16(); }
        else { item.quantity = in.u16(); item.maxPerSlot = in.u16(); }
        shop.items.push_back(item);
    }
    return shop;
}

ShopResultState decodeShopResult(PacketReader& in) { return {in.u8()}; }

std::optional<RemoteUser> decodeRemoteUserEnter(PacketReader& in) {
    RemoteUser user;
    user.characterId = in.u32();
    user.level = in.u8();
    user.name = in.string();
    in.string();
    in.skip(6);
    bool temporary = false;
    for (unsigned i = 0; i < 16; ++i) temporary |= in.u8() != 0;
    if (temporary) return std::nullopt;
    in.skip(2);
    user.job = in.u16();
    user.look[3] = in.u8();
    in.u8();
    user.look[0] = in.u32();
    in.u8();
    const auto hair = in.u32();
    user.look[1] = hair - hair % 10;
    user.look[2] = hair % 10;
    std::map<std::uint8_t, std::uint32_t> equip;
    for (auto part = in.u8(); part != 0xFF; part = in.u8()) equip[part] = in.u32();
    for (auto part = in.u8(); part != 0xFF; part = in.u8()) in.u32();
    in.skip(4 + 12);
    user.look[4] = equip[5];
    user.look[5] = equip[6];
    user.look[6] = equip[7];
    user.look[7] = equip[11];
    in.skip(24);
    user.x = in.i16();
    user.y = in.i16();
    user.action = in.u8();
    user.foothold = in.i16();
    return user;
}

std::uint32_t decodeRemoteUserLeave(PacketReader& in) {
    return in.u32();
}

std::vector<AttackHit> decodeUserAttack(PacketReader& in) {
    const auto characterId = in.u32();
    const auto mask = in.u8();
    in.u8();
    const auto slv = in.u8();
    if (slv) in.u32();
    in.u8();
    in.u16();
    const auto mobCount = static_cast<unsigned>((mask >> 4) & 0x0F);
    const auto damagePerMob = static_cast<unsigned>(mask & 0x0F);
    if (in.remaining() < 6) throw std::runtime_error("truncated v95 user attack");
    in.u8(); in.u8(); in.u32();
    std::vector<AttackHit> hits;
    hits.reserve(mobCount);
    for (unsigned i = 0; i < mobCount; ++i) {
        AttackHit hit; hit.characterId = characterId; hit.mobId = in.u32();
        if (!hit.mobId) continue;
        hit.action = in.u8();
        for (unsigned j = 0; j < damagePerMob; ++j) { hit.critical = in.u8(); hit.damage = in.u32(); }
        hits.push_back(hit);
    }
    return hits;
}

namespace {

NpcState decodeNpcState(PacketReader& in, std::uint32_t objectId, std::uint32_t templateId,
                        bool controlled) {
    NpcState npc;
    npc.objectId = objectId;
    npc.templateId = templateId;
    npc.x = in.i16();
    npc.y = in.i16();
    npc.action = in.u8();
    npc.foothold = in.i16();
    npc.left = in.i16();
    npc.right = in.i16();
    npc.enabled = in.u8() != 0;
    npc.controlled = controlled;
    return npc;
}

void decodeMobTemporary(PacketReader& in, MobState& mob) {
    for (std::size_t i = mob.temporaryMask.size(); i-- > 0;) mob.temporaryMask[i] = in.u32();
    const auto has = [&](unsigned index) { return (mob.temporaryMask[index / 32] & (1U << (index % 32))) != 0; };
    constexpr std::array<std::uint8_t, 36> order{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
        18,19,16,17,21,22,24,25,26,28,29,30,32,33,34,35,20,36,23,37};
    for (const auto index : order) if (has(index))
        mob.temporaryOptions.push_back({index, in.i16(), in.u32(), in.u16()});
    if (has(27)) {
        mob.burnedCount = in.u32();
        for (std::uint32_t i = 0; i < mob.burnedCount; ++i) in.skip(24);
    }
    if (has(29)) in.u32();
    if (has(30)) in.u32();
    if (has(29) || has(30)) in.u32();
    if (has(31)) { mob.invincible = in.u8() != 0; mob.disabled = in.u8() != 0; }
}

}  // namespace

MobEnterResult decodeMobEnter(PacketReader& in) {
    MobEnterResult result;
    result.objectId = in.u32();
    MobState mob;
    mob.objectId = result.objectId;
    in.u8();
    mob.templateId = in.u32();
    decodeMobTemporary(in, mob);
    {
        mob.x = in.i16();
        mob.y = in.i16();
        mob.action = in.u8();
        mob.foothold = in.i16();
        mob.startFoothold = in.i16();
        const auto summon = static_cast<std::int8_t>(in.u8());
        if (summon == -3 || summon >= 0) in.skip(4);
        in.skip(1 + 4 + 4);
        mob.controlled = false;
        result.state = mob;
    }
    return result;
}

std::uint32_t decodeMobLeave(PacketReader& in) {
    return in.u32();
}

MobControllerResult decodeMobController(PacketReader& in) {
    MobControllerResult result;
    result.controlled = in.u8() != 0;
    result.objectId = in.u32();
    if (result.controlled) {
        MobState mob;
        mob.objectId = result.objectId;
        in.u8();
        mob.templateId = in.u32();
        decodeMobTemporary(in, mob);
        {
            mob.x = in.i16();
            mob.y = in.i16();
            mob.action = in.u8();
            mob.foothold = in.i16();
            mob.startFoothold = in.i16();
            const auto summon = static_cast<std::int8_t>(in.u8());
            if (summon == -3 || summon >= 0) in.skip(4);
            in.skip(1 + 4 + 4);
            mob.controlled = true;
            result.state = mob;
        }
    }
    return result;
}

MobControllerAckResult decodeMobControllerAck(PacketReader& in) {
    MobControllerAckResult result;
    result.objectId = in.u32();
    result.sequence = in.i16();
    result.nextAttackPossible = in.u8() != 0;
    result.mp = in.u16();
    result.skillCommand = in.u8();
    result.skillLevel = in.u8();
    return result;
}

std::uint32_t decodeMobMoveHeader(PacketReader& in) {
    const auto objectId = in.u32();
    in.skip(2);
    in.skip(2 + 4);
    const auto targets = in.u32();
    in.skip(std::size_t(targets) * 8);
    const auto times = in.u32();
    in.skip(std::size_t(times) * 4);
    return objectId;
}

MobDamageResult decodeMobDamaged(PacketReader& in) {
    MobDamageResult result;
    result.objectId = in.u32();
    const auto displayType = in.u8();
    (void)displayType;
    result.damage = in.u32();
    if (in.remaining() >= 8) {
        result.hp = in.u32();
        result.maxHp = in.u32();
        result.hasHp = true;
    }
    return result;
}

MobHpResult decodeMobHpIndicator(PacketReader& in) {
    MobHpResult result;
    result.objectId = in.u32();
    result.percentage = in.u8();
    return result;
}

NpcEnterResult decodeNpcEnter(PacketReader& in) {
    NpcEnterResult result;
    result.objectId = in.u32();
    result.state = decodeNpcState(in, result.objectId, in.u32(), false);
    return result;
}

std::uint32_t decodeNpcLeave(PacketReader& in) {
    return in.u32();
}

NpcControllerResult decodeNpcController(PacketReader& in) {
    NpcControllerResult result;
    result.controlled = in.u8() != 0;
    result.objectId = in.u32();
    if (result.controlled)
        result.state = decodeNpcState(in, result.objectId, in.u32(), true);
    return result;
}

std::uint32_t decodeNpcMoveHeader(PacketReader& in) {
    const auto objectId = in.u32();
    in.skip(2);
    return objectId;
}

DropState decodeDropEnter(PacketReader& in) {
    const auto enterType = in.u8();
    DropState drop;
    drop.objectId = in.u32();
    drop.money = in.u8() != 0;
    drop.info = in.u32();
    drop.ownerId = in.u32();
    in.u8();
    drop.x = in.i16();
    drop.y = in.i16();
    drop.sourceId = in.u32();
    if (enterType != 2) in.skip(6);
    if (!drop.money) in.skip(8);
    in.skip(2);
    return drop;
}

std::uint32_t decodeDropLeave(PacketReader& in) {
    in.u8();
    return in.u32();
}

ReactorState decodeReactorEnter(PacketReader& in) {
    ReactorState reactor;
    reactor.objectId = in.u32();
    reactor.templateId = in.u32();
    reactor.state = in.u8();
    reactor.x = in.i16();
    reactor.y = in.i16();
    reactor.flipped = in.u8() != 0;
    reactor.name = in.string();
    return reactor;
}

std::uint32_t decodeReactorLeave(PacketReader& in) {
    const auto objectId = in.u32();
    in.u8();
    in.i16();
    in.i16();
    return objectId;
}

ReactorState decodeReactorChange(PacketReader& in) {
    ReactorState reactor;
    reactor.objectId = in.u32();
    reactor.state = in.u8();
    reactor.x = in.i16();
    reactor.y = in.i16();
    in.i16();
    in.u8();
    in.u8();
    return reactor;
}

void decodeMovement(PacketReader& in, std::int16_t& x, std::int16_t& y,
                    std::int16_t& foothold, std::uint8_t& action) {
    std::int16_t nextX = x;
    std::int16_t nextY = y;
    std::int16_t nextFoothold = foothold;
    std::uint8_t nextAction = action;
    in.i16();
    in.i16();
    in.i16();
    in.i16();
    const auto count = in.u8();
    for (unsigned index = 0; index < count; ++index) {
        const auto attr = in.u8();
        switch (attr) {
            case 0:
            case 5:
            case 14:
            case 35:
            case 36:
                nextX = in.i16();
                nextY = in.i16();
                in.skip(4);
                nextFoothold = in.i16();
                in.skip(4);
                break;
            case 12:
                nextX = in.i16();
                nextY = in.i16();
                in.skip(4);
                nextFoothold = in.i16();
                in.skip(2 + 4);
                break;
            case 1:
            case 2:
            case 13:
            case 16:
            case 18:
            case 31:
            case 32:
            case 33:
            case 34:
                in.skip(4);
                break;
            case 3:
            case 4:
            case 6:
            case 7:
            case 8:
            case 10:
                nextX = in.i16();
                nextY = in.i16();
                nextFoothold = in.i16();
                break;
            case 9:
                in.skip(1);
                continue;
            case 11:
                in.skip(6);
                break;
            case 17:
                nextX = in.i16();
                nextY = in.i16();
                in.skip(4);
                break;
            default:
                throw std::runtime_error("unsupported v95 movement attribute");
        }
        nextAction = in.u8();
        in.skip(2);
    }
    x = nextX;
    y = nextY;
    foothold = nextFoothold;
    action = nextAction;
}

FieldApply FieldState::apply(std::uint16_t opcode, PacketReader& in) {
    switch (static_cast<FieldOpcode>(opcode)) {
        case FieldOpcode::KeepAlive:
            return FieldApply::KeepAlive;
        case FieldOpcode::RemoteUserEnter:
            if (auto user = decodeRemoteUserEnter(in))
                users_.insert_or_assign(user->characterId, std::move(*user));
            return FieldApply::Handled;
        case FieldOpcode::RemoteUserLeave:
            users_.erase(decodeRemoteUserLeave(in));
            return FieldApply::Handled;
        case FieldOpcode::RemoteUserMove: {
            const auto id = in.u32();
            if (auto found = users_.find(id); found != users_.end())
                decodeMovement(in, found->second.x, found->second.y,
                               found->second.foothold, found->second.action);
            return FieldApply::Handled;
        }
        case FieldOpcode::MobEnter: {
            auto result = decodeMobEnter(in);
            if (result.state) mobs_.insert_or_assign(result.objectId, *result.state);
            return FieldApply::Handled;
        }
        case FieldOpcode::MobLeave:
            mobs_.erase(decodeMobLeave(in));
            return FieldApply::Handled;
        case FieldOpcode::MobController: {
            auto result = decodeMobController(in);
            if (result.controlled) {
                if (result.state) mobs_.insert_or_assign(result.objectId, *result.state);
            } else if (auto found = mobs_.find(result.objectId); found != mobs_.end()) {
                found->second.controlled = false;
            }
            return FieldApply::Handled;
        }
        case FieldOpcode::MobMove: {
            const auto id = decodeMobMoveHeader(in);
            if (auto found = mobs_.find(id); found != mobs_.end())
                decodeMovement(in, found->second.x, found->second.y,
                               found->second.foothold, found->second.action);
            return FieldApply::Handled;
        }
        case FieldOpcode::MobControllerAck: {
            const auto result = decodeMobControllerAck(in);
            if (auto found = mobs_.find(result.objectId); found != mobs_.end()) {
                found->second.controllerSequence = result.sequence;
                found->second.nextAttackPossible = result.nextAttackPossible;
                found->second.mp = result.mp;
                found->second.nextSkillCommand = result.skillCommand;
                found->second.nextSkillLevel = result.skillLevel;
            }
            return FieldApply::Handled;
        }
        case FieldOpcode::MobDamaged: {
            const auto result = decodeMobDamaged(in);
            if (auto found = mobs_.find(result.objectId); found != mobs_.end()) {
                if (result.hasHp) {
                    found->second.hp = result.hp;
                    found->second.maxHp = result.maxHp;
                }
            }
            return FieldApply::Handled;
        }
        case FieldOpcode::MobHPIndicator: {
            const auto result = decodeMobHpIndicator(in);
            if (auto found = mobs_.find(result.objectId); found != mobs_.end())
                found->second.hpPercent = result.percentage;
            return FieldApply::Handled;
        }
        case FieldOpcode::NpcEnter: {
            auto result = decodeNpcEnter(in);
            npcs_.insert_or_assign(result.objectId, std::move(result.state));
            return FieldApply::Handled;
        }
        case FieldOpcode::NpcLeave:
            npcs_.erase(decodeNpcLeave(in));
            return FieldApply::Handled;
        case FieldOpcode::NpcController: {
            auto result = decodeNpcController(in);
            if (result.controlled) {
                if (result.state) npcs_.insert_or_assign(result.objectId, std::move(*result.state));
            } else if (auto found = npcs_.find(result.objectId); found != npcs_.end()) {
                found->second.controlled = false;
            }
            return FieldApply::Handled;
        }
        case FieldOpcode::NpcMove: {
            const auto id = decodeNpcMoveHeader(in);
            if (auto found = npcs_.find(id); found != npcs_.end() && in.remaining())
                decodeMovement(in, found->second.x, found->second.y,
                               found->second.foothold, found->second.action);
            return FieldApply::Handled;
        }
        case FieldOpcode::DropEnter: {
            auto drop = decodeDropEnter(in);
            drops_.insert_or_assign(drop.objectId, drop);
            return FieldApply::Handled;
        }
        case FieldOpcode::DropLeave:
            drops_.erase(decodeDropLeave(in));
            return FieldApply::Handled;
        case FieldOpcode::ReactorEnter: {
            auto reactor = decodeReactorEnter(in);
            reactors_.insert_or_assign(reactor.objectId, std::move(reactor));
            return FieldApply::Handled;
        }
        case FieldOpcode::ReactorLeave:
            reactors_.erase(decodeReactorLeave(in));
            return FieldApply::Handled;
        case FieldOpcode::ReactorChangeState: {
            const auto update = decodeReactorChange(in);
            if (auto found = reactors_.find(update.objectId); found != reactors_.end()) {
                found->second.state = update.state;
                found->second.x = update.x;
                found->second.y = update.y;
            }
            return FieldApply::Handled;
        }
        default:
            return FieldApply::Unknown;
    }
}

void FieldState::clear() {
    npcs_.clear();
    drops_.clear();
    users_.clear();
    mobs_.clear();
    reactors_.clear();
}

}  // namespace archive::v95
