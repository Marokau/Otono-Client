#include "net/V95FieldDecode.hpp"
#include "V95FieldFixture.hpp"

#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>

using field_fixture::load;
using field_fixture::require;

int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("fixture path required");
    const auto vectors = load(argv[1]);

    {
        const auto& bytes = vectors.at("drop_enter_meso_322");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 322, "meso drop fixture opcode changed");
        const auto drop = archive::v95::decodeDropEnter(packet);
        require(drop.objectId == 888 && drop.money && drop.info == 4000000 &&
                    drop.ownerId == 12345 && drop.x == -700 && drop.y == -800 &&
                    drop.sourceId == 100100,
                "meso drop fixture field state changed");
        require(packet.remaining() == 0, "meso drop fixture length changed");
    }
    {
        const auto& bytes = vectors.at("drop_enter_item_322");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 322, "item drop fixture opcode changed");
        const auto drop = archive::v95::decodeDropEnter(packet);
        require(drop.objectId == 889 && !drop.money && drop.info == 1 &&
                    drop.ownerId == 2 && drop.x == 1 && drop.y == 2 &&
                    drop.sourceId == 3,
                "item drop fixture field state changed");
        require(packet.remaining() == 0, "item drop fixture length changed");
    }
    {
        const auto& bytes = vectors.at("drop_leave_324");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 324, "drop leave fixture opcode changed");
        require(archive::v95::decodeDropLeave(packet) == 888,
                "drop leave fixture object changed");
        require(packet.remaining() == 0, "drop leave fixture length changed");
    }

    std::cout << "v95 drop field fixtures decode deterministically\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
