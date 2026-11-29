#include "net/V95FieldDecode.hpp"

#include <cstdint>
#include <bit>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Bytes {
    std::vector<std::uint8_t> data;

    Bytes& u8(std::uint8_t value) {
        data.push_back(value);
        return *this;
    }
    Bytes& u16(std::uint16_t value) {
        u8(std::uint8_t(value));
        u8(std::uint8_t(value >> 8));
        return *this;
    }
    Bytes& u32(std::uint32_t value) {
        u16(std::uint16_t(value));
        u16(std::uint16_t(value >> 16));
        return *this;
    }
    Bytes& u64(std::uint64_t value) { u32(static_cast<std::uint32_t>(value)); u32(static_cast<std::uint32_t>(value >> 32)); return *this; }
    Bytes& i16(std::int16_t value) {
        return u16(static_cast<std::uint16_t>(value));
    }
    Bytes& skip(std::size_t count) {
        data.insert(data.end(), count, 0);
        return *this;
    }
    Bytes& text(std::string_view value) {
        u16(std::uint16_t(value.size()));
        data.insert(data.end(), value.begin(), value.end());
        return *this;
    }
    Bytes& fixed(std::string_view value, std::size_t width) {
        data.insert(data.end(), value.begin(), value.end());
        data.insert(data.end(), width - value.size(), 0);
        return *this;
    }
};

archive::v95::PacketReader reader(const Bytes& bytes) {
    return archive::v95::PacketReader{std::span<const std::uint8_t>(bytes.data)};
}

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template <typename Decoder>
void expectThrow(Bytes& bytes, Decoder decode, const char* message) {
    auto in = reader(bytes);
    bool threw = false;
    try {
        (void)decode(in);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    require(threw, message);
}

Bytes remoteUserEnter(bool temporary) {
    Bytes b;
    b.u32(12345);
    b.u8(42);
    b.text("Remote");
    b.text("");
    b.skip(6);
    for (int i = 0; i < 16; ++i) b.u8(std::uint8_t(temporary && i == 12 ? 1 : 0));
    if (temporary) b.i16(5).u32(123).u16(10);
    b.skip(2);
    b.u16(100);
    b.u8(0);
    b.u8(0);
    b.u32(2000000);
    b.u8(0);
    b.u32(30123);
    b.u8(5).u32(111);
    b.u8(6).u32(222);
    b.u8(7).u32(333);
    b.u8(11).u32(444);
    b.u8(0xFF);
    b.u8(0xFF);
    b.skip(4 + 12);
    b.skip(24);
    b.i16(-300);
    b.i16(-400);
    b.u8(5);
    b.i16(7);
    return b;
}

Bytes mobBody(std::uint32_t objectId, std::uint32_t templateId, bool temporary) {
    Bytes b;
    b.u32(objectId);
    b.u8(0);
    b.u32(templateId);
    for (int i = 0; i < 16; ++i) b.u8(std::uint8_t(temporary && i == 12 ? 1 : 0));
    if (temporary) b.i16(5).u32(123).u16(10);
    b.i16(-500);
    b.i16(-600);
    b.u8(2);
    b.i16(9);
    b.i16(10);
    b.u8(0);
    b.skip(4);
    b.skip(1 + 4 + 4);
    return b;
}

Bytes mobBodyWithTemporaryTails() {
    Bytes b;
    b.u32(782).u8(0).u32(100104);
    b.u32(0).u32(0).u32(0).u32(0xE8000000);
    b.i16(7).u32(111).u16(8);   // PCounter
    b.i16(9).u32(222).u16(10);  // MCounter
    b.u32(1).skip(24);           // one BurnedInfo
    b.u32(3).u32(4).u32(100);    // physical/magic counters and probability
    b.u8(1).u8(0);               // invincible, not disabled
    b.i16(-200).i16(-300).u8(3).i16(11).i16(12).u8(0).skip(4).skip(9);
    return b;
}

Bytes npcEnter() {
    Bytes b;
    b.u32(555);
    b.u32(2000);
    b.i16(-100);
    b.i16(-200);
    b.u8(1);
    b.i16(11);
    b.i16(-50);
    b.i16(50);
    b.u8(1);
    return b;
}

Bytes dropEnter(bool money, std::uint8_t enterType) {
    Bytes b;
    b.u8(enterType);
    b.u32(888);
    b.u8(money ? 1 : 0);
    b.u32(4000000);
    b.u32(12345);
    b.u8(0);
    b.i16(-700);
    b.i16(-800);
    b.u32(100100);
    if (enterType != 2) b.skip(6);
    if (!money) b.skip(8);
    b.skip(2);
    return b;
}

Bytes fieldEntry(std::uint16_t job, bool extended) {
    Bytes b;
    b.skip(2 + 4 + 4);
    b.u8(3);
    b.u8(1);
    b.skip(2 + 12 + 8 + 1 + 1);
    b.u32(1234);
    b.fixed("Hero", 13);
    b.skip(1 + 1 + 4 + 4 + 24);
    b.u8(10);
    b.u16(job);
    b.skip(8);
    b.u32(50);
    b.u32(100);
    b.u32(20);
    b.u32(50);
    b.skip(2);
    if (extended) {
        b.u8(2);
        b.skip(4);
    } else {
        b.skip(2);
    }
    b.u32(999);
    b.skip(2 + 4);
    b.u32(100000000);
    b.u8(2);
    b.skip(4 + 2); // play time, sub-job
    b.u8(30).u8(0); // friend maximum, linked character
    b.u32(123456); // mesos
    b.skip(5 + 8); // inventory capacities, equip extension
    b.u16(0).u16(0); // worn and cash worn
    b.u16(1).u8(2).u32(2000000).u8(0).u64(0).u16(7).text("").u16(0).u16(0);
    b.u16(0).u16(0); // dragon and mechanic equipment
    b.u8(0).u8(0).u8(0).u8(0); // bundle inventories
    b.u16(1).u32(1000).u32(3).u64(0); // skill without master level
    b.u16(1).u32(1001004).u16(12); // cooldown
    b.u16(1).u16(1020).text("1"); // active quest
    b.u16(1).u16(1000).u64(123); // completed quest
    return b;
}

Bytes movement() {
    Bytes b;
    b.i16(0).i16(0).i16(0).i16(0);
    b.u8(1);
    b.u8(0);
    b.i16(-123);
    b.i16(-456);
    b.skip(4);
    b.i16(42);
    b.skip(4);
    b.u8(7);
    b.skip(2);
    return b;
}

}  // namespace

int main() try {
    {
        auto bytes = remoteUserEnter(false);
        auto in = reader(bytes);
        auto user = archive::v95::decodeRemoteUserEnter(in);
        require(user.has_value(), "remote user was rejected");
        require(user->characterId == 12345 && user->level == 42 && user->name == "Remote",
                "remote user identity changed");
        require(user->job == 100 && user->x == -300 && user->y == -400 && user->action == 5 &&
                    user->foothold == 7,
                "remote user field state changed");
        require(user->look[0] == 2000000 && user->look[1] == 30120 && user->look[2] == 3 &&
                    user->look[3] == 0 && user->look[4] == 111 && user->look[5] == 222 &&
                    user->look[6] == 333 && user->look[7] == 444,
                "remote user appearance changed");
    }
    {
        auto bytes = remoteUserEnter(true);
        auto in = reader(bytes);
        require(!archive::v95::decodeRemoteUserEnter(in).has_value(),
                "temporary remote user was accepted");
    }
    {
        auto bytes = mobBody(777, 100100, false);
        auto in = reader(bytes);
        auto result = archive::v95::decodeMobEnter(in);
        require(result.objectId == 777 && result.state.has_value(), "mob enter was rejected");
        require(result.state->templateId == 100100 && result.state->x == -500 &&
                    result.state->y == -600 && result.state->action == 2 &&
                    result.state->foothold == 9 && result.state->startFoothold == 10 &&
                    !result.state->controlled,
                "mob enter field state changed");
    }
    {
        auto bytes = mobBody(778, 100101, true);
        auto in = reader(bytes);
        auto result = archive::v95::decodeMobEnter(in);
        require(result.objectId == 778 && result.state.has_value(),
                "temporary mob was rejected");
        require(result.state->temporaryMask[0] == 1 && result.state->temporaryOptions.size() == 1 &&
                    result.state->temporaryOptions[0].index == 0 && result.state->temporaryOptions[0].value == 5 &&
                    result.state->temporaryOptions[0].reason == 123 && result.state->temporaryOptions[0].durationUnits == 10,
                "temporary mob option changed");
    }
    {
        auto bytes = mobBodyWithTemporaryTails();
        auto in = reader(bytes);
        const auto result = archive::v95::decodeMobEnter(in);
        require(result.state && result.state->temporaryOptions.size() == 2 &&
                    result.state->temporaryOptions[0].index == 29 &&
                    result.state->temporaryOptions[1].index == 30 &&
                    result.state->burnedCount == 1 && result.state->invincible && !result.state->disabled &&
                    in.remaining() == 0,
                "mob temporary-stat special tails changed");
    }
    {
        auto body = mobBody(779, 100102, false);
        Bytes bytes;
        bytes.u8(1).u32(779);
        bytes.data.insert(bytes.data.end(), body.data.begin() + 4, body.data.end());
        auto in = reader(bytes);
        auto result = archive::v95::decodeMobController(in);
        require(result.objectId == 779 && result.controlled && result.state.has_value(),
                "mob controller was rejected");
        require(result.state->controlled, "controlled mob flag changed");
    }
    {
        Bytes bytes;
        bytes.u8(0).u32(780);
        auto in = reader(bytes);
        auto result = archive::v95::decodeMobController(in);
        require(result.objectId == 780 && !result.controlled && !result.state.has_value(),
                "mob release controller changed");
    }
    {
        archive::v95::FieldState state;
        auto controlled = mobBody(781, 100103, false);
        Bytes controller;
        controller.u8(1).u32(781);
        controller.data.insert(controller.data.end(), controlled.data.begin() + 4, controlled.data.end());
        auto controllerReader = reader(controller);
        require(state.apply(286, controllerReader) == archive::v95::FieldApply::Handled,
            "mob controller state was not handled");
        Bytes ack;
        ack.u32(781).u16(9).u8(1).u16(17).u8(3).u8(2);
        auto ackReader = reader(ack);
        require(state.apply(288, ackReader) == archive::v95::FieldApply::Handled,
            "mob controller ack was not handled");
        const auto& mob = state.mobs().at(781);
        require(mob.controllerSequence == 9 && mob.nextAttackPossible && mob.mp == 17 &&
                    mob.nextSkillCommand == 3 && mob.nextSkillLevel == 2,
            "mob controller acknowledgement state changed");
    }
    {
        auto bytes = npcEnter();
        auto in = reader(bytes);
        auto result = archive::v95::decodeNpcEnter(in);
        require(result.objectId == 555 && result.state.templateId == 2000 &&
                    result.state.x == -100 && result.state.y == -200 && result.state.action == 1 &&
                    result.state.foothold == 11 && result.state.left == -50 &&
                    result.state.right == 50 && result.state.enabled && !result.state.controlled,
                "npc enter field state changed");
    }
    {
        auto bytes = dropEnter(true, 2);
        auto in = reader(bytes);
        auto drop = archive::v95::decodeDropEnter(in);
        require(drop.objectId == 888 && drop.money && drop.info == 4000000 &&
                    drop.ownerId == 12345 && drop.x == -700 && drop.y == -800 &&
                    drop.sourceId == 100100,
                "drop enter field state changed");
    }
    {
        auto bytes = dropEnter(false, 1);
        auto in = reader(bytes);
        auto drop = archive::v95::decodeDropEnter(in);
        require(drop.objectId == 888 && !drop.money && drop.info == 4000000 &&
                    drop.ownerId == 12345 && drop.x == -700 && drop.y == -800 &&
                    drop.sourceId == 100100,
                "non-meso drop enter field state changed");
    }
    {
        auto bytes = fieldEntry(100, false);
        auto in = reader(bytes);
        auto entry = archive::v95::decodeFieldEntry(in);
        require(entry.fieldKey == 3 && entry.characterId == 1234 && entry.name == "Hero" &&
                    entry.level == 10 && entry.job == 100 && entry.hp == 50 &&
                    entry.maxHp == 100 && entry.mp == 20 && entry.maxMp == 50 &&
                    entry.experience == 999 && entry.map == 100000000 && entry.portal == 2,
                "SetField entry changed");
        require(entry.mesos==123456 && entry.inventory.size()==1 && entry.inventory[0].itemId==2000000 &&
                    entry.inventory[0].quantity==7 && entry.skills.size()==1 && entry.cooldowns.size()==1 &&
                    entry.quests.size()==2, "SetField character data snapshot changed");
    }
    {
        auto bytes = fieldEntry(3000, true);
        auto in = reader(bytes);
        auto entry = archive::v95::decodeFieldEntry(in);
        require(entry.job == 3000 && entry.characterId == 1234 && entry.map == 100000000,
                "extended-job SetField entry changed");
    }
    {
        Bytes bytes;
        bytes.u8(0).u32(0x10 | 0x400 | 0x10000).u8(31).u32(77).u32(1234).u8(0).u8(0);
        auto in = reader(bytes);
        const auto update = archive::v95::decodeStatChanged(in);
        require(update.level && *update.level == 31 && update.hp && *update.hp == 77 &&
                    update.experience && *update.experience == 1234,
                "StatChanged update changed");
    }
    {
        Bytes bytes;
        bytes.u32(0).u32(0).u32(0).u32(1U << 7);
        bytes.u16(20).u32(1001004).u32(30000).u8(0).u8(0).u16(12).u8(0);
        auto in = reader(bytes);
        const auto update = archive::v95::decodeTemporaryStat(in, false);
        require(update.options.size() == 1 && update.options[0].index == 7 &&
                    update.options[0].value == 20 && update.options[0].reason == 1001004 &&
                    update.options[0].duration == 30000 && update.delay == 12 && in.remaining() == 0,
                "TemporaryStatSet update changed");
    }
    {
        Bytes bytes;
        bytes.u32(0).u32(0).u32(0).u32(1U << 7).u8(0);
        auto in = reader(bytes);
        const auto update = archive::v95::decodeTemporaryStat(in, true);
        require(update.reset && (update.mask[0] & (1U << 7)) && in.remaining() == 0,
                "TemporaryStatReset update changed");
    }
    {
        Bytes bytes;
        bytes.u8(0).u8(1).u8(1).u8(4).u16(3).u16(12).u8(0);
        auto in = reader(bytes);
        const auto operations = archive::v95::decodeInventoryOperation(in);
        require(operations.size()==1 && operations[0].operation==1 && operations[0].inventory==4 &&
                    operations[0].position==3 && operations[0].quantity==12 && in.remaining()==0,
                "InventoryOperation quantity update changed");
    }
    {
        Bytes bytes; bytes.u8(0).u8(1).u8(0).u8(1).u16(2);
        bytes.u8(1).u32(1002000).u8(0).u64(0).u8(7).u8(2).skip(15*2).text("made")
            .u16(4).u8(0).u8(3).u32(10).u32(20).u32(1).u8(5).u8(0).skip(5*2)
            .u64(44).u64(0).u32(0).u8(0);
        auto in=reader(bytes); const auto operations=archive::v95::decodeInventoryOperation(in);
        require(operations.size()==1 && operations[0].item && operations[0].item->itemType==1 &&
            operations[0].item->upgradeSlots==7 && operations[0].item->upgrades==2 &&
            operations[0].item->level==3 && operations[0].item->grade==5,
            "equipment inventory item changed");
    }
    {
        Bytes bytes; bytes.u8(0).u8(1).u8(0).u8(5).u16(1);
        bytes.u8(3).u32(5000000).u8(1).u64(10).u64(0).fixed("Pet",13).u8(2)
            .u16(4).u8(90).u64(0).u16(0).u16(0).u32(30).u16(8).u8(0);
        auto in=reader(bytes); const auto operations=archive::v95::decodeInventoryOperation(in);
        require(operations.size()==1 && operations[0].item && operations[0].item->itemType==3 &&
            operations[0].item->cash && operations[0].item->level==2 && operations[0].item->attributes==8,
            "pet inventory item changed");
    }
    {
        Bytes bytes;
        bytes.u8(0).u16(1).u32(1000).u32(5).u32(10).u32(0).u32(0).u8(0);
        auto in = reader(bytes);
        const auto skills = archive::v95::decodeSkillRecords(in);
        require(skills.size()==1 && skills[0].skillId==1000 && skills[0].level==5 &&
                    skills[0].masterLevel==10 && in.remaining()==0,
                "ChangeSkillRecordResult update changed");
    }
    {
        Bytes bytes; bytes.u8(1).u16(1020).u8(1).text("2");
        auto in=reader(bytes); const auto quest=archive::v95::decodeQuestRecordMessage(in);
        require(quest.questId==1020 && quest.state==1 && quest.value=="2" && in.remaining()==0,
            "quest record message changed");
    }
    {
        Bytes bytes; bytes.u8(10).u16(1000).u32(2100).u16(1001);
        auto in=reader(bytes); const auto result=archive::v95::decodeQuestResult(in);
        require(result.type==10 && result.questId==1000 && result.templateId==2100 &&
                    result.nextQuestId==1001 && in.remaining()==0,
            "quest success result changed");
    }
    {
        Bytes bytes; bytes.u8(12).u16(1000);
        auto in=reader(bytes); const auto result=archive::v95::decodeQuestResult(in);
        require(result.type==12 && result.questId==1000 && in.remaining()==0,
            "quest inventory failure changed");
    }
    for (const auto type : {11, 13, 14, 15, 16, 17, 18}) {
        Bytes bytes; bytes.u8(static_cast<std::uint8_t>(type));
        auto in=reader(bytes); const auto result=archive::v95::decodeQuestResult(in);
        require(result.type==type && in.remaining()==0, "payload-free quest result changed");
    }
    {
        Bytes bytes; bytes.u8(1).text("Attack").u8(0).u32(1000).u32(2000).u32(3000);
        auto in=reader(bytes); const auto macros=archive::v95::decodeMacros(in);
        require(macros.size()==1 && macros[0].name=="Attack" && macros[0].skills[2]==3000,
            "macro initialization changed");
    }
    {
        Bytes bytes; bytes.u8(0); for(unsigned i=0;i<89;++i) bytes.u8(i==2?1:0).u32(i==2?1000:0);
        auto in=reader(bytes); const auto keys=archive::v95::decodeFunctionKeys(in);
        require(keys.size()==89 && keys[2].type==1 && keys[2].id==1000,
            "function-key initialization changed");
    }
    {
        Bytes bytes; bytes.u8(1); for(unsigned i=0;i<8;++i) bytes.u32(i+1);
        auto in=reader(bytes); const auto slots=archive::v95::decodeQuickslots(in);
        require(slots[0]==1 && slots[7]==8, "quickslot initialization changed");
    }
    {
        auto bytes = movement();
        auto in = reader(bytes);
        std::int16_t x = 1, y = 2, foothold = 3;
        std::uint8_t action = 4;
        archive::v95::decodeMovement(in, x, y, foothold, action);
        require(x == -123 && y == -456 && foothold == 42 && action == 7,
                "movement tail changed");
    }
    {
        auto bytes = movement();
        bytes.data.pop_back();
        expectThrow(bytes, [](archive::v95::PacketReader& in) {
            std::int16_t x = 0, y = 0, foothold = 0;
            std::uint8_t action = 0;
            archive::v95::decodeMovement(in, x, y, foothold, action);
            return 0;
        }, "truncated movement was accepted");
    }
    {
        Bytes bytes;
        bytes.skip(2 + 4 + 4).u8(9).u8(0).u16(0).u8(1).u32(100020000).u8(4).u32(37).u8(0).skip(8);
        auto in = reader(bytes);
        const auto entry = archive::v95::decodeFieldEntry(in);
        require(entry.fieldKey == 9 && entry.map == 100020000 && entry.portal == 4 && entry.hp == 37,
                "non-migrating SetField transition changed");
        archive::v95::FieldEntry current;
        current.characterId = 1234;
        current.name = "Hero";
        current.maxHp = 100;
        current.map = 0;
        archive::v95::applySetFieldUpdate(current, entry);
        require(current.characterId == 1234 && current.name == "Hero" && current.maxHp == 100 &&
                    current.fieldKey == 9 && current.map == 100020000 && current.portal == 4 && current.hp == 37,
                "compact SetField did not preserve character state while applying the field transition");
    }
    {
        auto bytes = mobBody(781, 100103, false);
        bytes.data.resize(bytes.data.size() - 3);
        expectThrow(bytes, [](archive::v95::PacketReader& in) {
            return archive::v95::decodeMobEnter(in);
        }, "truncated mob enter was accepted");
    }
    {
        Bytes bytes; bytes.u32(91).u32(2000).u8(1).u16(320).u16(410).u8(1).text("training");
        auto in = reader(bytes);
        const auto reactor = archive::v95::decodeReactorEnter(in);
        require(reactor.objectId == 91 && reactor.templateId == 2000 && reactor.state == 1 &&
            reactor.x == 320 && reactor.y == 410 && reactor.flipped && reactor.name == "training" &&
            in.remaining() == 0, "reactor enter changed");
    }
    {
        Bytes bytes; bytes.u32(91).u8(2).u16(321).u16(411).u16(25).u8(0).u8(3);
        auto in = reader(bytes);
        const auto reactor = archive::v95::decodeReactorChange(in);
        require(reactor.objectId == 91 && reactor.state == 2 && reactor.x == 321 && reactor.y == 411 &&
            in.remaining() == 0, "reactor state change changed");
    }
    {
        Bytes bytes; bytes.u32(91).u8(2).u16(321).u16(411);
        auto in = reader(bytes);
        require(archive::v95::decodeReactorLeave(in) == 91 && in.remaining() == 0,
            "reactor leave changed");
    }
    {
        Bytes bytes;
        bytes.u32(1012004).u16(2);
        bytes.u32(2000000).u32(50).u8(0).u32(0).u32(0).u32(0).u32(0).u16(1).u16(100);
        bytes.u32(2070000).u32(500).u8(5).u32(4000000).u32(2).u32(0).u32(10)
            .u64(std::bit_cast<std::uint64_t>(0.75)).u16(800);
        auto in = reader(bytes);
        const auto shop = archive::v95::decodeOpenShop(in);
        require(shop.npcTemplateId == 1012004 && shop.items.size() == 2 &&
            shop.items[0].itemId == 2000000 && shop.items[0].quantity == 1 &&
            shop.items[1].rechargeable && shop.items[1].unitPrice == 0.75 &&
            shop.items[1].maxPerSlot == 800 && in.remaining() == 0,
            "shop dialog decode changed");
    }
    {
        Bytes bytes; bytes.u8(2);
        auto in = reader(bytes);
        require(archive::v95::decodeShopResult(in).result == 2 && in.remaining() == 0,
            "shop result decode changed");
    }

    std::cout << "v95 field decoders match the documented channel layouts\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
