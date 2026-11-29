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
        const auto& bytes = vectors.at("mob_enter_284");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 284, "mob enter fixture opcode changed");
        const auto result = archive::v95::decodeMobEnter(packet);
        require(result.objectId == 777 && result.state.has_value(),
                "mob enter fixture was rejected");
        require(result.state->templateId == 100100 && result.state->x == -500 &&
                    result.state->y == -600 && result.state->action == 2 &&
                    result.state->foothold == 9 && result.state->startFoothold == 10 &&
                    !result.state->controlled,
                "mob enter fixture field state changed");
        require(packet.remaining() == 0, "mob enter fixture length changed");
    }
    {
        const auto& bytes = vectors.at("mob_enter_temporary_284");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 284, "temporary mob enter fixture opcode changed");
        const auto result = archive::v95::decodeMobEnter(packet);
        require(result.objectId == 778 && result.state.has_value() &&
                    result.state->temporaryOptions.size() == 1 &&
                    result.state->temporaryOptions[0].index == 0 &&
                    result.state->temporaryOptions[0].value == 5,
                "temporary mob enter fixture was rejected or decoded incorrectly");
        require(packet.remaining() == 0, "temporary mob enter fixture length changed");
    }
    {
        const auto& bytes = vectors.at("mob_leave_285");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 285, "mob leave fixture opcode changed");
        require(archive::v95::decodeMobLeave(packet) == 777,
                "mob leave fixture object changed");
        require(packet.remaining() == 0, "mob leave fixture length changed");
    }
    {
        const auto& bytes = vectors.at("mob_controller_acquire_286");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 286, "mob controller fixture opcode changed");
        const auto result = archive::v95::decodeMobController(packet);
        require(result.objectId == 779 && result.controlled && result.state.has_value(),
                "mob controller acquire fixture was rejected");
        require(result.state->templateId == 100100 && result.state->x == -500 &&
                    result.state->y == -600 && result.state->action == 2 &&
                    result.state->foothold == 9 && result.state->startFoothold == 10 &&
                    result.state->controlled,
                "mob controller acquire fixture field state changed");
        require(packet.remaining() == 0, "mob controller acquire fixture length changed");
    }
    {
        const auto& bytes = vectors.at("mob_controller_release_286");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 286, "mob controller release fixture opcode changed");
        const auto result = archive::v95::decodeMobController(packet);
        require(result.objectId == 780 && !result.controlled && !result.state.has_value(),
                "mob controller release fixture changed");
        require(packet.remaining() == 0, "mob controller release fixture length changed");
    }
    {
        const auto& bytes = vectors.at("mob_move_287");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 287, "mob move fixture opcode changed");
        require(archive::v95::decodeMobMoveHeader(packet) == 777,
                "mob move fixture object changed");
        std::int16_t x = 1, y = 2, foothold = 3;
        std::uint8_t action = 4;
        archive::v95::decodeMovement(packet, x, y, foothold, action);
        require(x == -123 && y == -456 && foothold == 42 && action == 7,
                "mob move fixture field state changed");
        require(packet.remaining() == 0, "mob move fixture length changed");
    }

    std::cout << "v95 mob field fixtures decode deterministically\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
