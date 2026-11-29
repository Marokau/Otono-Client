#pragma once

#include "net/InMemoryTransport.hpp"

namespace archive {

class SaveGame;

struct ServerConfig {
    double expRate = 1, mesoRate = 1, dropRate = 1;
    std::uint32_t startMap = 10000;
    std::string v95Host;
    std::uint16_t v95Port = 8484;
    PlayerVitals startingVitals;
    std::string startingImage() const;
    static ServerConfig load(const std::filesystem::path& file);
    static ServerConfig load(const std::filesystem::path& file, const SaveGame& save);
};

}
