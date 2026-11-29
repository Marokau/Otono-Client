#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace field_fixture {

inline std::vector<std::uint8_t> hex(std::string_view value) {
    auto digit = [](char c) -> std::uint8_t {
        if (c >= '0' && c <= '9') return std::uint8_t(c - '0');
        if (c >= 'A' && c <= 'F') return std::uint8_t(c - 'A' + 10);
        if (c >= 'a' && c <= 'f') return std::uint8_t(c - 'a' + 10);
        throw std::runtime_error("bad fixture hex digit");
    };
    if (value.size() % 2) throw std::runtime_error("odd fixture hex length");
    std::vector<std::uint8_t> out(value.size() / 2);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = std::uint8_t(digit(value[i * 2]) << 4 | digit(value[i * 2 + 1]));
    return out;
}

inline std::map<std::string, std::vector<std::uint8_t>> load(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("could not open field fixture");
    std::map<std::string, std::vector<std::uint8_t>> values;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const auto at = line.find('=');
        if (at == std::string::npos) throw std::runtime_error("bad fixture line");
        values.emplace(line.substr(0, at), hex(line.substr(at + 1)));
    }
    return values;
}

inline void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

}  // namespace field_fixture
