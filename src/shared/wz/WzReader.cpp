#include "WzReader.hpp"

#include <algorithm>

namespace wz {
namespace {

using Byte = std::uint8_t;

constexpr Byte doubleByte(Byte value) {
    return static_cast<Byte>((value << 1) ^ ((value & 0x80) ? 0x1b : 0));
}

constexpr Byte multiply(Byte a, Byte b) {
    Byte product = 0;
    for (; b; b >>= 1, a = doubleByte(a))
        if (b & 1) product ^= a;
    return product;
}

constexpr auto substitutionTable() {
    std::array<Byte, 256> table{};
    for (unsigned i = 0; i < table.size(); ++i) {
        Byte inverse = i ? 1 : 0;
        auto power = static_cast<Byte>(i);
        for (unsigned exponent = 254; exponent; exponent >>= 1) {
            if (exponent & 1) inverse = multiply(inverse, power);
            power = multiply(power, power);
        }
        table[i] = inverse ^ std::rotl(inverse, 1) ^ std::rotl(inverse, 2)
                           ^ std::rotl(inverse, 3) ^ std::rotl(inverse, 4) ^ 0x63;
    }
    return table;
}

constexpr auto sbox = substitutionTable();

constexpr auto roundKeys() {
    // WZ uses the same AES-256 key for both regional IVs.
    std::array<Byte, 240> keys{0x13,0,0,0, 0x08,0,0,0, 0x06,0,0,0, 0xb4,0,0,0,
                              0x1b,0,0,0, 0x0f,0,0,0, 0x33,0,0,0, 0x52,0,0,0};
    Byte roundConstant = 1;
    for (unsigned i = 32; i < keys.size(); i += 4) {
        std::array<Byte, 4> word{};
        std::copy_n(keys.begin() + i - 4, 4, word.begin());
        if (i % 32 == 0) {
            std::rotate(word.begin(), word.begin() + 1, word.end());
            for (auto& byte : word) byte = sbox[byte];
            word[0] ^= roundConstant;
            roundConstant = doubleByte(roundConstant);
        } else if (i % 32 == 16) {
            for (auto& byte : word) byte = sbox[byte];
        }
        for (unsigned j = 0; j < 4; ++j) keys[i + j] = keys[i + j - 32] ^ word[j];
    }
    return keys;
}

constexpr auto keys = roundKeys();

void encrypt(std::array<Byte, 16>& state) {
    for (unsigned i = 0; i < state.size(); ++i) state[i] ^= keys[i];
    for (unsigned round = 1; round <= 14; ++round) {
        const auto input = state;
        for (unsigned col = 0; col < 4; ++col)
            for (unsigned row = 0; row < 4; ++row)
                state[4 * col + row] = sbox[input[4 * ((col + row) % 4) + row]];
        if (round != 14) {
            for (unsigned col = 0; col < 16; col += 4) {
                const auto a = state[col], b = state[col + 1];
                const auto c = state[col + 2], d = state[col + 3];
                const auto sum = a ^ b ^ c ^ d;
                state[col] = static_cast<Byte>(a ^ sum ^ doubleByte(a ^ b));
                state[col + 1] = static_cast<Byte>(b ^ sum ^ doubleByte(b ^ c));
                state[col + 2] = static_cast<Byte>(c ^ sum ^ doubleByte(c ^ d));
                state[col + 3] = static_cast<Byte>(d ^ sum ^ doubleByte(d ^ a));
            }
        }
        for (unsigned i = 0; i < state.size(); ++i) state[i] ^= keys[16 * round + i];
    }
}

void appendUtf8(std::string& output, std::uint32_t code) {
    if (code < 0x80) {
        output.push_back(static_cast<char>(code));
        return;
    }
    const int count = code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
    const unsigned prefix = count == 2 ? 0xc0 : count == 3 ? 0xe0 : 0xf0;
    output.push_back(static_cast<char>(prefix | (code >> (6 * (count - 1)))));
    for (int i = count - 2; i >= 0; --i)
        output.push_back(static_cast<char>(0x80 | ((code >> (6 * i)) & 0x3f)));
}

}

WzReader::WzReader(const std::filesystem::path& path, Encryption encryption)
    : stream_(path, std::ios::binary | std::ios::ate), encryption_(encryption) {
    const auto size = stream_.tellg();
    if (size < 0) throw Error("Cannot open WZ archive: " + path.string());
    end_ = static_cast<std::uint64_t>(size);
    const std::array<Byte, 4> iv = encryption == Encryption::gms
        ? std::array<Byte, 4>{0x4d, 0x23, 0xc7, 0x2b}
        : std::array<Byte, 4>{0xb9, 0x7d, 0x63, 0xe9};
    for (std::size_t i = 0; i < block_.size(); ++i) block_[i] = iv[i % iv.size()];
    seek(0);
}

void WzReader::seek(std::uint64_t position) {
    if (position < start_ || position > end_) throw Error("WZ seek outside data bounds");
    stream_.seekg(static_cast<std::streamoff>(position));
    if (!stream_) throw Error("WZ seek failed");
    position_ = position;
}

void WzReader::restrictTo(std::uint64_t start, std::uint64_t end) {
    if (start < start_ || start > end || end > end_) throw Error("Invalid WZ data bounds");
    start_ = start;
    end_ = end;
    seek(start);
}

void WzReader::skip(std::uint64_t count) {
    if (count > remaining()) throw Error("Truncated WZ data");
    seek(position_ + count);
}

void WzReader::read(char* output, std::size_t count) {
    if (count > remaining()) throw Error("Truncated WZ data");
    if (count && !stream_.read(output, static_cast<std::streamsize>(count)))
        throw Error("WZ read failed");
    position_ += count;
}

std::vector<Byte> WzReader::bytes(std::size_t count) {
    if (count > remaining()) throw Error("Truncated WZ byte array");
    std::vector<Byte> result(count);
    read(reinterpret_cast<char*>(result.data()), count);
    return result;
}

Header WzReader::header() {
    if (little<std::uint32_t>() != 0x31474b50) throw Error("Expected PKG1 signature");
    Header result{};
    result.dataSize = little<std::uint64_t>();
    result.dataStart = little<std::uint32_t>();
    if (result.dataStart <= position_ || result.dataStart > end_ ||
        result.dataSize != end_ - result.dataStart || result.dataSize < 3)
        throw Error("Invalid PKG1 header bounds");
    while (position_ < result.dataStart) {
        const auto c = little<char>();
        if (c == '\0') {
            seek(result.dataStart);
            result.versionCheck = little<std::uint16_t>();
            return result;
        }
        result.description.push_back(c);
    }
    throw Error("Missing PKG1 description terminator");
}

std::uint32_t WzReader::versionHash(unsigned version) {
    std::uint32_t hash = 0;
    for (const auto digit : std::to_string(version))
        hash = (hash << 5) + static_cast<Byte>(digit) + 1;
    return hash;
}

Byte WzReader::versionCheck(std::uint32_t hash) {
    return static_cast<Byte>(0xff ^ hash ^ (hash >> 8) ^ (hash >> 16) ^ (hash >> 24));
}

Byte WzReader::keyByte(std::size_t index) {
    if (encryption_ == Encryption::none) return 0;
    while (index >= key_.size()) {
        encrypt(block_);
        key_.insert(key_.end(), block_.begin(), block_.end());
    }
    return key_[index];
}

std::string WzReader::string() {
    const auto prefix = little<std::int8_t>();
    if (!prefix) return {};
    const bool wide = prefix > 0;
    const auto length = prefix == 127 || prefix == -128
        ? little<std::int32_t>() : wide ? prefix : -prefix;
    if (length < 0 || length > 1'048'576 ||
        static_cast<std::uint64_t>(length) * (wide ? 2 : 1) > remaining())
        throw Error("Invalid WZ string length");
    std::string output;
    output.reserve(static_cast<std::size_t>(length));
    std::uint16_t highSurrogate = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(length); ++i) {
        if (!wide) {
            output.push_back(static_cast<char>(little<Byte>() ^ static_cast<Byte>(0xaa + i) ^ keyByte(i)));
            continue;
        }
        const auto unit = little<std::uint16_t>() ^ static_cast<std::uint16_t>(0xaaaa + i)
            ^ keyByte(2 * i) ^ (static_cast<unsigned>(keyByte(2 * i + 1)) << 8);
        if (highSurrogate) {
            if (unit < 0xdc00 || unit > 0xdfff) throw Error("Invalid UTF-16 in WZ string");
            appendUtf8(output, 0x10000u + ((highSurrogate - 0xd800u) << 10) + (unit - 0xdc00u));
            highSurrogate = 0;
        } else if (unit >= 0xd800 && unit <= 0xdbff) {
            highSurrogate = static_cast<std::uint16_t>(unit);
        } else {
            if (unit >= 0xdc00 && unit <= 0xdfff) throw Error("Invalid UTF-16 in WZ string");
            appendUtf8(output, unit);
        }
    }
    if (highSurrogate) throw Error("Incomplete UTF-16 in WZ string");
    return output;
}

std::string WzReader::stringBlock(std::uint64_t imageStart) {
    switch (little<Byte>()) {
    case 0x00: case 0x73: return string();
    case 0x01: case 0x1b: {
        const auto relative = little<std::uint32_t>();
        const auto saved = position();
        seek(imageStart + relative);
        auto result = string();
        seek(saved);
        return result;
    }
    default: throw Error("Invalid WZ string block tag");
    }
}

std::uint32_t WzReader::offset(std::uint32_t dataStart, std::uint32_t hash) {
    auto mask = ~(static_cast<std::uint32_t>(position_) - dataStart);
    mask = mask * hash - 0x581c3f6du;
    return (std::rotl(mask, static_cast<int>(mask & 31)) ^ little<std::uint32_t>())
        + dataStart * 2u;
}

}
