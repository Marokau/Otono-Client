#include "net/V95Gateway.hpp"
#include "V95FieldFixture.hpp"

#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>

namespace {

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void append8(std::vector<std::uint8_t>& bytes, std::uint8_t value) { bytes.push_back(value); }
void append16(std::vector<std::uint8_t>& bytes, std::uint16_t value) {
    append8(bytes, static_cast<std::uint8_t>(value)); append8(bytes, static_cast<std::uint8_t>(value >> 8));
}
void append32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    append16(bytes, static_cast<std::uint16_t>(value)); append16(bytes, static_cast<std::uint16_t>(value >> 16));
}
void appendZeros(std::vector<std::uint8_t>& bytes, std::size_t count) { bytes.insert(bytes.end(), count, 0); }

std::vector<std::uint8_t> avatarData(bool rosterTail) {
    std::vector<std::uint8_t> bytes;
    append32(bytes, 1234); bytes.insert(bytes.end(), {'N','e','w','H','e','r','o'}); appendZeros(bytes, 6);
    append8(bytes, 1); append8(bytes, 0); append32(bytes, 20000); append32(bytes, 30003);
    appendZeros(bytes, 24); append8(bytes, 1); append16(bytes, 0); appendZeros(bytes, 8);
    append32(bytes, 50); append32(bytes, 50); append32(bytes, 5); append32(bytes, 5);
    append16(bytes, 0); append16(bytes, 0); append32(bytes, 0); append16(bytes, 0);
    append32(bytes, 0); append32(bytes, 0); append8(bytes, 0); append32(bytes, 0); append16(bytes, 0);
    append8(bytes, 1); append8(bytes, 0); append32(bytes, 20000); append8(bytes, 0);
    append32(bytes, 30003); append8(bytes, 0xFF); append8(bytes, 0xFF); appendZeros(bytes, 4 + 12);
    if (rosterTail) { append8(bytes, 0); append8(bytes, 0); }
    return bytes;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "movement fixture path is required");
        const auto fixture = field_fixture::load(argv[1]);
        const auto found = fixture.find("movement");
        require(found != fixture.end(), "movement fixture is missing");

        const auto packet = archive::v95::buildMovementPacket(0x5A, -120, 345, -96, 345,
            24, 0, 17, 5, 120);
        require(packet == found->second, "movement packet changed from server-boundary fixture");

        archive::v95::PacketReader in{std::span<const std::uint8_t>(packet)};
        require(in.u16() == 44, "movement opcode changed");
        require(in.u32() == 0 && in.u32() == 0, "movement reserved header changed");
        require(in.u8() == 0x5A, "movement field key was not carried");
        require(in.u32() == 0 && in.u32() == 0, "movement crc header changed");
        require(in.u32() == 0 && in.u32() == 0 && in.u32() == 0,
            "movement crc fields changed");
        require(in.i16() == -120 && in.i16() == 345 && in.i16() == 24 && in.i16() == 0,
            "movement start state changed");
        require(in.u8() == 1, "movement element count changed");
        require(in.u8() == 0, "movement normal element attribute changed");
        require(in.i16() == -96 && in.i16() == 345 && in.i16() == 24 && in.i16() == 0,
            "movement destination state changed");
        require(in.i16() == 17 && in.i16() == 0 && in.i16() == 0,
            "movement foothold or offsets changed");
        require(in.u8() == 5 && in.u16() == 120, "movement action or duration changed");
        require(in.remaining() == 0, "movement packet has unexpected trailing bytes");

        const auto mobPacket = archive::v95::buildMobMovementPacket(
            0x01020304U, 7, -120, 345, 19, 5, 250);
        archive::v95::PacketReader mob{std::span<const std::uint8_t>(mobPacket)};
        require(mob.u16() == 227 && mob.u32() == 0x01020304U && mob.i16() == 7,
            "mob movement identity or sequence changed");
        require(mob.u8() == 0 && mob.u8() == 5, "mob action header changed");
        require(mob.u32() == 0 && mob.u32() == 0 && mob.u32() == 0,
            "mob target arrays changed");
        mob.skip(1 + 4 + 4 + 4 + 4);
        require(mob.i16() == -120 && mob.i16() == 345 && mob.i16() == 0 && mob.i16() == 0,
            "mob movement start changed");
        require(mob.u8() == 1 && mob.u8() == 0,
            "mob movement fragment changed");
        require(mob.i16() == -120 && mob.i16() == 345 && mob.i16() == 0 && mob.i16() == 0,
            "mob movement destination changed");
        require(mob.i16() == 19 && mob.i16() == 0 && mob.i16() == 0,
            "mob movement foothold changed");
        require(mob.u8() == 5 && mob.u16() == 250,
            "mob movement action or duration changed");
        mob.skip(8);
        require(mob.remaining() == 0, "mob movement packet has trailing bytes");

        const auto transfer = archive::v95::buildTransferFieldPacket(0x23, 10000);
        archive::v95::PacketReader transferReader{std::span<const std::uint8_t>(transfer)};
        require(transferReader.u16() == 41, "transfer opcode mismatch");
        require(transferReader.u8() == 0x23 && transferReader.u32() == 10000 &&
            transferReader.string().empty(), "transfer field header mismatch");
        require(transferReader.u8() == 0 && transferReader.u8() == 0 && transferReader.u8() == 0 &&
            transferReader.remaining() == 0, "transfer field flags mismatch");

        const auto portal = archive::v95::buildPortalTransferPacket(0x23, 20000, "out00", 1077, 480);
        archive::v95::PacketReader portalReader{std::span<const std::uint8_t>(portal)};
        require(portalReader.u16() == 41 && portalReader.u8() == 0x23 && portalReader.u32() == 20000,
            "portal transfer header mismatch");
        require(portalReader.string() == "out00" && portalReader.i16() == 1077 && portalReader.i16() == 480,
            "portal transfer identity or position mismatch");
        require(portalReader.u8() == 0 && portalReader.u8() == 0 && portalReader.u8() == 0 &&
            portalReader.remaining() == 0, "portal transfer flags mismatch");

        const auto complete = archive::v95::buildQuestCompletePacket(1000, 2100, 130, 293);
        archive::v95::PacketReader completeReader{std::span<const std::uint8_t>(complete)};
        require(completeReader.u16() == 119 && completeReader.u8() == 2,
            "complete-quest opcode or action mismatch");
        require(completeReader.u16() == 1000 && completeReader.u32() == 2100 &&
            completeReader.u32() == 0, "complete-quest identity or delivery slot mismatch");
        require(completeReader.i16() == 130 && completeReader.i16() == 293 &&
            completeReader.u32() == 0xFFFFFFFF && completeReader.remaining() == 0,
            "complete-quest position, reward index, or packet tail mismatch");

        const auto consume = archive::v95::buildConsumeItemPacket(3, 2010007);
        archive::v95::PacketReader consumeReader{std::span<const std::uint8_t>(consume)};
        require(consumeReader.u16() == 78 && consumeReader.u32() == 0 &&
            consumeReader.i16() == 3 && consumeReader.u32() == 2010007 &&
            consumeReader.remaining() == 0, "consume-item request changed");

        const auto reactor = archive::v95::buildReactorHitPacket(0x12345678, 25, 0);
        archive::v95::PacketReader reactorReader{std::span<const std::uint8_t>(reactor)};
        require(reactorReader.u16() == 249 && reactorReader.u32() == 0x12345678 &&
            reactorReader.u32() == 0 && reactorReader.u32() == 0 &&
            reactorReader.i16() == 25 && reactorReader.u32() == 0 &&
            reactorReader.remaining() == 0, "reactor-hit request changed");

        const auto buy = archive::v95::buildShopRequestPacket(0, 4, 2000000, 3, 50);
        archive::v95::PacketReader buyReader{std::span<const std::uint8_t>(buy)};
        require(buyReader.u16() == 66 && buyReader.u8() == 0 && buyReader.u16() == 4 &&
            buyReader.u32() == 2000000 && buyReader.u16() == 3 && buyReader.u32() == 50 &&
            buyReader.remaining() == 0,
            "shop buy request changed");
        const auto closeShop = archive::v95::buildShopRequestPacket(3);
        archive::v95::PacketReader closeShopReader{std::span<const std::uint8_t>(closeShop)};
        require(closeShopReader.u16() == 66 && closeShopReader.u8() == 3 &&
            closeShopReader.remaining() == 0, "shop close request changed");

        const auto deletion = archive::v95::buildDeleteCharacterPacket("000000", 0x12345678);
        archive::v95::PacketReader deletionReader{std::span<const std::uint8_t>(deletion)};
        require(deletionReader.u16() == 24, "delete-character opcode changed");
        require(deletionReader.string() == "000000", "delete-character PIC changed");
        require(deletionReader.u32() == 0x12345678 && deletionReader.remaining() == 0,
            "delete-character id or packet length changed");

        const std::array<std::int64_t, 8> look{20000, 30000, 3, 0, 1040002, 1060002, 1072001, 1302000};
        const auto creation = archive::v95::buildCreateCharacterPacket("NewHero", 1, 0, look, 1);
        archive::v95::PacketReader creationReader{std::span<const std::uint8_t>(creation)};
        require(creationReader.u16() == 22 && creationReader.string() == "NewHero",
            "create-character header changed");
        require(creationReader.u32() == 1 && creationReader.u16() == 0,
            "create-character race or sub-job changed");
        for (const auto value : look)
            require(creationReader.u32() == static_cast<std::uint32_t>(value),
                "create-character appearance changed");
        require(creationReader.u8() == 1 && creationReader.remaining() == 0,
            "create-character gender or packet length changed");

        const auto createdAvatarBytes = avatarData(false);
        archive::v95::PacketReader createdAvatarReader{std::span<const std::uint8_t>(createdAvatarBytes)};
        const auto createdAvatar = archive::v95::decodeAvatarData(createdAvatarReader, false);
        require(createdAvatar.id == 1234 && createdAvatar.name == "NewHero" &&
            createdAvatarReader.remaining() == 0,
            "create result consumed a roster-only trailer");
        const auto rosterAvatarBytes = avatarData(true);
        archive::v95::PacketReader rosterAvatarReader{std::span<const std::uint8_t>(rosterAvatarBytes)};
        const auto rosterAvatar = archive::v95::decodeAvatarData(rosterAvatarReader, true);
        require(rosterAvatar.id == 1234 && rosterAvatarReader.remaining() == 0,
            "roster avatar trailer changed");
        std::cout << "v95 movement server-boundary fixture passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

