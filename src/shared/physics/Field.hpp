#pragma once

#include "wz/WzArchive.hpp"

#include <optional>

namespace archive {

struct Point { double x, y; };

struct Foothold {
    int id, previous, next;
    Point left, right;
    bool forbidFallDown = false;
    double surface(double x) const;
};

struct FieldActor {
    std::string id;
    Point position;
    bool npc;
    double patrolLeft{}, patrolRight{};
    int foothold{}, respawnSeconds{};
    bool hidden{};
};

struct Ladder { double x, top, bottom; };

struct Portal {
    std::string name, targetName, script;
    Point position;
    std::int32_t targetMap, type;
};

struct Field {
    Point spawn;
    std::vector<Foothold> footholds;
    std::vector<FieldActor> actors;
    std::vector<Ladder> ladders;
    std::vector<Portal> portals;
    double left, right, top, bottom;
    std::string bgm;
    double speed, drag, jumpSpeed, gravity, fallSpeed;

    static Field read(const wz::WzArchive& archive, std::string_view imagePath);
};

struct Input {
    int horizontal = 0;
    bool jump = false;
    bool reset = false;
    int vertical = 0;
    bool usePortal = false;
    bool attack = false;
    bool skill = false;
    bool pickup = false;
};

struct PlayerVitals {
    int hp = 50, maxHp = 50;
    int mp = 25, maxMp = 25;
    int experience = 0, nextLevel = 15;
    int level = 1;
    bool operator==(const PlayerVitals&) const = default;
};

struct Player {
    Point position;
    double vx = 0, vy = 0;
    int ground = 0;
    bool climbing = false;
    PlayerVitals vitals{};
};

class Simulation {
public:
    static constexpr double stepSeconds = 1.0 / 120;
    explicit Simulation(const Field& field, PlayerVitals vitals = {});
    void tick(Input input);
    const Player& player() const { return player_; }
    bool restore(Point position);
    void setVitals(PlayerVitals vitals);
    void recover();
    void damage(int amount);
    bool spendMp(int amount);
    void gainExperience(int amount);
private:
    const Foothold* foothold(int id) const;
    const Field& field_;
    Player player_;
    std::optional<std::size_t> ladder_;
    int ignoredFootholdId_ = 0;
};

}
