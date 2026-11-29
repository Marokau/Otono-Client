#include "net/V95FieldDecode.hpp"

#include <cstdint>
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
    Bytes& i16(std::int16_t value) { return u16(static_cast<std::uint16_t>(value)); }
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

// Returns true when applying the body throws, leaving state untouched.
bool applyThrows(archive::v95::FieldState& state, std::uint16_t opcode, Bytes& body) {
    auto in = reader(body);
    try {
        (void)state.apply(opcode, in);
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

Bytes remoteUserBody(std::uint32_t id, std::uint8_t level, std::string_view name,
                     std::int16_t x, std::int16_t y, std::uint8_t action,
                     std::int16_t foothold, bool temporary = false) {
    Bytes b;
    b.u32(id);
    b.u8(level);
    b.text(name);
    b.text("");
    b.skip(6);
    for (int i = 0; i < 16; ++i) b.u8(std::uint8_t(temporary && i == 0 ? 1 : 0));
    if (temporary) return b;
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
    b.i16(x);
    b.i16(y);
    b.u8(action);
    b.i16(foothold);
    return b;
}

Bytes mobBody(std::uint32_t objectId, std::uint32_t templateId, std::int16_t x,
              std::int16_t y, bool temporary = false) {
    Bytes b;
    b.u32(objectId);
    b.u8(0);
    b.u32(templateId);
    for (int i = 0; i < 16; ++i) b.u8(std::uint8_t(temporary && i == 0 ? 1 : 0));
    if (temporary) return b;
    b.i16(x);
    b.i16(y);
    b.u8(2);
    b.i16(9);
    b.i16(10);
    b.u8(0);
    b.skip(4);
    b.skip(1 + 4 + 4);
    return b;
}

Bytes npcBody(std::uint32_t objectId, std::uint32_t templateId, std::int16_t x,
              std::int16_t y) {
    Bytes b;
    b.u32(objectId);
    b.u32(templateId);
    b.i16(x);
    b.i16(y);
    b.u8(1);
    b.i16(11);
    b.i16(-50);
    b.i16(50);
    b.u8(1);
    return b;
}

Bytes dropBody(std::uint32_t objectId, std::uint32_t info, std::int16_t x,
               std::int16_t y) {
    Bytes b;
    b.u8(2);  // enter type: no trailing block
    b.u32(objectId);
    b.u8(1);  // money: no trailing block
    b.u32(info);
    b.u32(12345);
    b.u8(0);
    b.i16(x);
    b.i16(y);
    b.u32(100100);
    b.skip(2);
    return b;
}

void appendGroundSegment(Bytes& b, std::int16_t x, std::int16_t y,
                         std::int16_t foothold, std::uint8_t action) {
    b.u8(0);
    b.i16(x);
    b.i16(y);
    b.skip(4);
    b.i16(foothold);
    b.skip(4);
    b.u8(action);
    b.skip(2);
}

Bytes movementBody(const std::vector<std::uint8_t>& attrs, std::int16_t x,
                   std::int16_t y, std::int16_t foothold, std::uint8_t action) {
    Bytes b;
    b.i16(0).i16(0).i16(0).i16(0);
    b.u8(std::uint8_t(attrs.size()));
    for (const auto attr : attrs) {
        if (attr == 0) {
            appendGroundSegment(b, x, y, foothold, action);
        } else {
            b.u8(attr);
            b.u8(action);
            b.skip(2);
        }
    }
    return b;
}

Bytes twoSegmentMovement(std::int16_t x1, std::int16_t y1, std::int16_t fh1,
                         std::uint8_t a1, std::int16_t x2, std::int16_t y2,
                         std::int16_t fh2, std::uint8_t a2) {
    Bytes b;
    b.i16(0).i16(0).i16(0).i16(0);
    b.u8(2);
    appendGroundSegment(b, x1, y1, fh1, a1);
    appendGroundSegment(b, x2, y2, fh2, a2);
    return b;
}

}  // namespace

int main() try {
    using archive::v95::FieldApply;
    using archive::v95::FieldState;

    // Signed coordinate extremes survive enter and movement decoding.
    {
        FieldState state;
        auto body = remoteUserBody(1, 10, "Edge", -32768, 32767, 14, -1);
        require(state.apply(179, reader(body)) == FieldApply::Handled,
                "extreme enter was not handled");
        const auto& user = state.users().at(1);
        require(user.x == -32768 && user.y == 32767 && user.foothold == -1 &&
                    user.action == 14,
                "extreme signed enter coordinates changed");
    }
    {
        FieldState state;
        auto enter = remoteUserBody(1, 10, "Edge", 0, 0, 0, 0);
        (void)state.apply(179, reader(enter));
        Bytes move;
        move.u32(1);
        auto block = movementBody({0}, -32768, 32767, -2, 3);
        move.data.insert(move.data.end(), block.data.begin(), block.data.end());
        require(state.apply(210, reader(move)) == FieldApply::Handled,
                "extreme move was not handled");
        const auto& user = state.users().at(1);
        require(user.x == -32768 && user.y == 32767 && user.foothold == -2 &&
                    user.action == 3,
                "extreme signed move coordinates changed");
    }

    // Re-entering an object replaces its state instead of duplicating it.
    {
        FieldState state;
        auto first = remoteUserBody(7, 10, "One", 1, 2, 0, 3);
        auto second = remoteUserBody(7, 20, "Two", 4, 5, 0, 6);
        (void)state.apply(179, reader(first));
        (void)state.apply(179, reader(second));
        require(state.users().size() == 1, "remote user was duplicated");
        require(state.users().at(7).level == 20 && state.users().at(7).name == "Two",
                "remote user replacement failed");
    }
    {
        FieldState state;
        auto first = mobBody(8, 100100, 1, 2);
        auto second = mobBody(8, 100200, 3, 4);
        (void)state.apply(284, reader(first));
        (void)state.apply(284, reader(second));
        require(state.mobs().size() == 1, "mob was duplicated");
        require(state.mobs().at(8).templateId == 100200,
                "mob replacement failed");
    }
    {
        FieldState state;
        auto first = npcBody(9, 2000, 1, 2);
        auto second = npcBody(9, 3000, 3, 4);
        (void)state.apply(311, reader(first));
        (void)state.apply(311, reader(second));
        require(state.npcs().size() == 1, "npc was duplicated");
        require(state.npcs().at(9).templateId == 3000, "npc replacement failed");
    }
    {
        FieldState state;
        auto first = dropBody(10, 111, 1, 2);
        auto second = dropBody(10, 222, 3, 4);
        (void)state.apply(322, reader(first));
        (void)state.apply(322, reader(second));
        require(state.drops().size() == 1, "drop was duplicated");
        require(state.drops().at(10).info == 222, "drop replacement failed");
    }

    // Leave packets remove the object.
    {
        FieldState state;
        auto enter = npcBody(9, 2000, 1, 2);
        (void)state.apply(311, reader(enter));
        Bytes leave;
        leave.u32(9);
        (void)state.apply(312, reader(leave));
        require(state.npcs().empty(), "npc leave did not remove the object");
    }

    // The last movement segment is the final authoritative state.
    {
        FieldState state;
        auto enter = remoteUserBody(11, 10, "Move", 0, 0, 0, 0);
        (void)state.apply(179, reader(enter));
        Bytes move;
        move.u32(11);
        auto block = twoSegmentMovement(1, 2, 3, 4, -10, -20, 30, 14);
        move.data.insert(move.data.end(), block.data.begin(), block.data.end());
        (void)state.apply(210, reader(move));
        const auto& user = state.users().at(11);
        require(user.x == -10 && user.y == -20 && user.foothold == 30 &&
                    user.action == 14,
                "final movement segment did not win");
    }

    // A truncated enter throws and leaves the existing state untouched.
    {
        FieldState state;
        auto enter = remoteUserBody(12, 10, "Keep", 5, 6, 7, 8);
        (void)state.apply(179, reader(enter));
        auto truncated = remoteUserBody(13, 11, "Drop", 1, 2, 3, 4);
        truncated.data.resize(truncated.data.size() - 4);
        require(applyThrows(state, 179, truncated), "truncated enter was accepted");
        require(state.users().size() == 1 && state.users().count(13) == 0,
                "truncated enter corrupted user state");
        require(state.users().at(12).x == 5 && state.users().at(12).y == 6,
                "truncated enter changed the existing user");
    }

    // A movement block that promises more segments than it carries throws and
    // leaves the previous final position intact.
    {
        FieldState state;
        auto enter = remoteUserBody(14, 10, "Hold", 5, 6, 7, 8);
        (void)state.apply(179, reader(enter));
        Bytes move;
        move.u32(14);
        move.i16(0).i16(0).i16(0).i16(0);
        move.u8(2);
        appendGroundSegment(move, 9, 10, 11, 12);
        require(applyThrows(state, 210, move), "short movement was accepted");
        const auto& user = state.users().at(14);
        require(user.x == 5 && user.y == 6 && user.foothold == 7 && user.action == 8,
                "short movement corrupted the final state");
    }

    // Truncation inside a segment is rejected transactionally.
    {
        FieldState state;
        auto enter = remoteUserBody(15, 10, "Trim", 5, 6, 7, 8);
        (void)state.apply(179, reader(enter));
        Bytes move;
        move.u32(15);
        move.i16(0).i16(0).i16(0).i16(0);
        move.u8(1);
        move.u8(0);
        move.i16(-100);
        move.i16(-200);
        // Stop before the foothold and action bytes.
        require(applyThrows(state, 210, move), "truncated movement was accepted");
        const auto& user = state.users().at(15);
        require(user.x == 5 && user.y == 6 && user.foothold == 7 && user.action == 8,
                "truncated movement corrupted the final state");
    }

    // Unsupported temporary stats are ignored, not inserted.
    {
        FieldState state;
        auto body = mobBody(16, 100100, 1, 2, true);
        require(state.apply(284, reader(body)) == FieldApply::Handled,
                "temporary mob enter was not handled");
        require(state.mobs().empty(), "temporary mob enter inserted state");
    }

    // An unsupported movement attribute is rejected without changing state.
    {
        FieldState state;
        auto enter = remoteUserBody(17, 10, "Attr", 5, 6, 7, 8);
        (void)state.apply(179, reader(enter));
        Bytes move;
        move.u32(17);
        auto block = movementBody({15}, 1, 2, 3, 4);
        move.data.insert(move.data.end(), block.data.begin(), block.data.end());
        require(applyThrows(state, 210, move), "unsupported movement attr was accepted");
        const auto& user = state.users().at(17);
        require(user.x == 5 && user.y == 6 && user.foothold == 7 && user.action == 8,
                "unsupported movement attr corrupted state");
    }

    // Unknown opcodes and keepalives are classified without touching state.
    {
        FieldState state;
        Bytes body;
        body.u8(0xAA);
        require(state.apply(999, reader(body)) == FieldApply::Unknown,
                "unknown opcode was not classified");
        require(state.apply(17, reader(body)) == FieldApply::KeepAlive,
                "keepalive was not classified");
        require(state.users().empty() && state.mobs().empty() && state.npcs().empty() &&
                    state.drops().empty(),
                "unknown or keepalive packet changed state");
    }

    std::cout << "v95 field state replacement and rejection rules hold\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
