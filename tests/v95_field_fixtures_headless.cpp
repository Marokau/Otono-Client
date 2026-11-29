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
        const auto& bytes = vectors.at("remote_user_enter_179");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 179, "enter fixture opcode changed");
        const auto user = archive::v95::decodeRemoteUserEnter(packet);
        require(user.has_value(), "enter fixture was rejected");
        require(user->characterId == 12345 && user->level == 42 && user->name == "Remote",
                "enter fixture identity changed");
        require(user->job == 100 && user->x == -300 && user->y == -400 &&
                    user->action == 5 && user->foothold == 7,
                "enter fixture field state changed");
        require(user->look[0] == 2000000 && user->look[1] == 30120 && user->look[2] == 3 &&
                    user->look[4] == 111 && user->look[5] == 222 && user->look[6] == 333 &&
                    user->look[7] == 444,
                "enter fixture appearance changed");
        require(packet.remaining() == 0, "enter fixture length changed");
    }
    {
        const auto& bytes = vectors.at("remote_user_enter_temporary_179");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 179, "temporary enter fixture opcode changed");
        require(!archive::v95::decodeRemoteUserEnter(packet).has_value(),
                "temporary enter fixture was accepted");
        require(packet.remaining() == 0, "temporary enter fixture length changed");
    }
    {
        const auto& bytes = vectors.at("remote_user_leave_180");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 180, "leave fixture opcode changed");
        require(archive::v95::decodeRemoteUserLeave(packet) == 12345,
                "leave fixture character changed");
        require(packet.remaining() == 0, "leave fixture length changed");
    }
    {
        const auto& bytes = vectors.at("remote_user_move_210");
        archive::v95::PacketReader packet{std::span<const std::uint8_t>(bytes)};
        require(packet.u16() == 210, "move fixture opcode changed");
        require(packet.u32() == 12345, "move fixture character changed");
        std::int16_t x = 1, y = 2, foothold = 3;
        std::uint8_t action = 4;
        archive::v95::decodeMovement(packet, x, y, foothold, action);
        require(x == -123 && y == -456 && foothold == 42 && action == 7,
                "move fixture field state changed");
        require(packet.remaining() == 0, "move fixture length changed");
    }

    std::cout << "v95 remote-user field fixtures decode deterministically\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
