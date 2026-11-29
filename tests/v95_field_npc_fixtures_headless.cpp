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
        const auto& bytes = vectors.at("npc_enter_311");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 311, "npc enter fixture opcode changed");
        const auto result = archive::v95::decodeNpcEnter(packet);
        require(result.objectId == 555 && result.state.templateId == 2000,
                "npc enter fixture identity changed");
        require(result.state.x == -100 && result.state.y == -200 && result.state.action == 1 &&
                    result.state.foothold == 11 && result.state.left == -50 &&
                    result.state.right == 50 && result.state.enabled &&
                    !result.state.controlled,
                "npc enter fixture field state changed");
        require(packet.remaining() == 0, "npc enter fixture length changed");
    }
    {
        const auto& bytes = vectors.at("npc_leave_312");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 312, "npc leave fixture opcode changed");
        require(archive::v95::decodeNpcLeave(packet) == 555,
                "npc leave fixture object changed");
        require(packet.remaining() == 0, "npc leave fixture length changed");
    }
    {
        const auto& bytes = vectors.at("npc_controller_acquire_313");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 313, "npc controller fixture opcode changed");
        const auto result = archive::v95::decodeNpcController(packet);
        require(result.objectId == 556 && result.controlled && result.state.has_value(),
                "npc controller acquire fixture was rejected");
        require(result.state->templateId == 2001 && result.state->x == -150 &&
                    result.state->y == -250 && result.state->action == 2 &&
                    result.state->foothold == 12 && result.state->left == -60 &&
                    result.state->right == 60 && result.state->enabled &&
                    result.state->controlled,
                "npc controller acquire fixture field state changed");
        require(packet.remaining() == 0, "npc controller acquire fixture length changed");
    }
    {
        const auto& bytes = vectors.at("npc_controller_release_313");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 313, "npc controller release fixture opcode changed");
        const auto result = archive::v95::decodeNpcController(packet);
        require(result.objectId == 557 && !result.controlled && !result.state.has_value(),
                "npc controller release fixture changed");
        require(packet.remaining() == 0, "npc controller release fixture length changed");
    }
    {
        const auto& bytes = vectors.at("npc_move_314");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 314, "npc move fixture opcode changed");
        require(archive::v95::decodeNpcMoveHeader(packet) == 555,
                "npc move fixture object changed");
        std::int16_t x = 1, y = 2, foothold = 3;
        std::uint8_t action = 4;
        archive::v95::decodeMovement(packet, x, y, foothold, action);
        require(x == -123 && y == -456 && foothold == 42 && action == 7,
                "npc move fixture field state changed");
        require(packet.remaining() == 0, "npc move fixture length changed");
    }

    std::cout << "v95 npc field fixtures decode deterministically\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
