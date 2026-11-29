#pragma once

#include "physics/Field.hpp"

#include <map>

namespace archive {

struct MobFrame {
    wz::Canvas canvas;
    wz::Vector2D origin;
    int delayMs;
};

struct MobSpecies {
    std::int64_t hp{};
    int speed{};
    wz::Vector2D upperLeft{}, lowerRight{};
    std::array<std::vector<MobFrame>, 4> stances;
};

class MobCatalog {
public:
    void load(const std::filesystem::path& file, const Field& field);
    const MobSpecies& at(const std::string& id) const { return types_.at(id); }
    bool contains(const std::string& id) const { return types_.contains(id); }
    bool empty() const { return types_.empty(); }
private:
    std::map<std::string, MobSpecies> types_;
};

}
