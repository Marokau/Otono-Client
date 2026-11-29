#pragma once

#include "MobCatalog.hpp"
#include "SkillCatalog.hpp"
#include "net/InMemoryTransport.hpp"

namespace archive {

class MobLoop {
public:
    struct Hit { bool hit{}, defeated{}; std::size_t spawnIndex{}; std::string species; Point position; int damage{}; };
    MobLoop(const std::filesystem::path& file, const Field& field);
    int tick(Point player, ITransport& transport);
    Hit attack(Point player, bool facingRight, bool skill, const SkillHitbox* hitbox = nullptr);
    bool defeat(std::size_t spawnIndex);
    const MobCatalog& catalog() const { return catalog_; }
private:
    struct Mob {
        MobSnapshot snapshot;
        Point spawn;
        const Foothold* floor{};
        double left{}, right{};
        double respawnDelay{}, remaining{};
        std::int64_t hp{};
        double retaliation{};
        double hitRemaining{};
    };
    MobCatalog catalog_;
    std::vector<Mob> mobs_;
};

}
