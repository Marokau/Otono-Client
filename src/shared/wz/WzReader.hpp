#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace wz {

enum class Encryption { none, gms, msea };

class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct Header {
    std::uint64_t dataSize;
    std::uint32_t dataStart;
    std::uint16_t versionCheck;
    std::string description;
};

class WzReader {
public:
    explicit WzReader(const std::filesystem::path& path, Encryption encryption);
    Header header();
    static std::uint32_t versionHash(unsigned version);
    static std::uint8_t versionCheck(std::uint32_t hash);

    std::uint64_t position() const { return position_; }
    std::uint64_t end() const { return end_; }
    std::uint64_t remaining() const { return end_ - position_; }
    void seek(std::uint64_t position);
    void restrictTo(std::uint64_t start, std::uint64_t end);
    void skip(std::uint64_t count);
    void read(char* output, std::size_t count);
    std::vector<std::uint8_t> bytes(std::size_t count);

    template<class T> T little() {
        static_assert(sizeof(T) <= sizeof(std::uint64_t));
        std::array<unsigned char, sizeof(T)> data{};
        read(reinterpret_cast<char*>(data.data()), data.size());
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < data.size(); ++i)
            value |= std::uint64_t{data[i]} << (8 * i);
        if constexpr (sizeof(T) == 1) return std::bit_cast<T>(static_cast<std::uint8_t>(value));
        if constexpr (sizeof(T) == 2) return std::bit_cast<T>(static_cast<std::uint16_t>(value));
        if constexpr (sizeof(T) == 4) return std::bit_cast<T>(static_cast<std::uint32_t>(value));
        if constexpr (sizeof(T) == 8) return std::bit_cast<T>(value);
    }

    template<class T> T compressed() {
        const auto prefix = little<std::int8_t>();
        return prefix == -128 ? little<T>() : static_cast<T>(prefix);
    }

    std::string string();
    std::string stringBlock(std::uint64_t imageStart);
    std::uint32_t offset(std::uint32_t dataStart, std::uint32_t hash);
    std::uint8_t keyByte(std::size_t index);

private:
    std::ifstream stream_;
    std::uint64_t start_ = 0;
    std::uint64_t end_ = 0;
    std::uint64_t position_ = 0;
    Encryption encryption_;
    std::array<std::uint8_t, 16> block_{};
    std::vector<std::uint8_t> key_;
};

}
