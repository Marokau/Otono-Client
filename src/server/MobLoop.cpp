#include "MobLoop.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace archive {

MobLoop::MobLoop(const std::filesystem::path& file, const Field& field) {
    if (std::none_of(field.actors.begin(), field.actors.end(), [](const auto& actor) { return !actor.npc; })) return;
    catalog_.load(file, field);
    if (catalog_.empty()) return;
    for (const auto& spawn : field.actors) {
        if (spawn.npc) continue;
        const Foothold* floor = nullptr;
        double nearest = 40;
        for (const auto& candidate : field.footholds) {
            if (candidate.left.x >= candidate.right.x || spawn.position.x < candidate.left.x ||
                spawn.position.x > candidate.right.x) continue;
            const auto distance = std::abs(candidate.surface(spawn.position.x) - spawn.position.y);
            if (candidate.id == spawn.foothold || distance < nearest) {
                nearest = distance;
                floor = &candidate;
                if (candidate.id == spawn.foothold) break;
            }
        }
        auto position = spawn.position;
        double left = position.x;
        double right = position.x;
        if (floor) {
            position.y = floor->surface(position.x);
            left = std::max(floor->left.x, std::min(spawn.patrolLeft, position.x));
            right = std::min(floor->right.x, std::max(spawn.patrolRight, position.x));
        }
        const double delay = spawn.respawnSeconds > 0 ? spawn.respawnSeconds : 5;
        const auto hp = catalog_.at(spawn.id).hp;
        mobs_.push_back({{mobs_.size(), spawn.id, position, MobState::idle, true, hp, hp}, position, floor, left, right, delay, 0, hp, 0, 0});
    }
}

int MobLoop::tick(Point player, ITransport& transport) {
    int contactDamage = 0;
    std::vector<MobSnapshot> snapshots;
    snapshots.reserve(mobs_.size());
    for (auto& mob : mobs_) {
        auto& state = mob.snapshot;
        if (state.state == MobState::defeated) {
            mob.remaining -= Simulation::stepSeconds;
            if (mob.remaining > 0) {
                snapshots.push_back(state);
                continue;
            }
            state.position = mob.spawn;
            state.state = MobState::idle;
            mob.hp = catalog_.at(state.species).hp;
            state.hp = mob.hp;
        }

        const auto& type = catalog_.at(state.species);
        if (state.state == MobState::hit && mob.hitRemaining > 0) {
            mob.hitRemaining -= Simulation::stepSeconds;
            state.hp = mob.hp;
            snapshots.push_back(state);
            continue;
        }
        const auto distance = std::hypot(state.position.x - player.x, state.position.y - player.y);
        const bool alert = distance < (state.state == MobState::alert ? 145 : 100);
        const bool mobile = mob.floor && mob.left < mob.right && !type.stances[1].empty();
        state.state = alert ? MobState::alert : mobile ? MobState::patrol : MobState::idle;
        if (mobile) {
            const auto previous = state.position.x;
            if (alert) {
                state.facingRight = player.x >= previous;
            } else if (previous >= mob.right || previous <= mob.left) {
                state.facingRight = previous <= mob.left;
            }
            const auto travel = 75 * (100 + type.speed) / 100.0 * Simulation::stepSeconds;
            const auto goal = alert ? std::clamp(player.x, mob.left, mob.right) :
                state.facingRight ? mob.right : mob.left;
            state.position.x += std::clamp(goal - previous, -travel, travel);
            state.position.y = mob.floor->surface(state.position.x);
        }
        mob.retaliation = std::max(0.0, mob.retaliation - Simulation::stepSeconds);
        if (distance < 28 && mob.retaliation <= 0) { contactDamage += 2; mob.retaliation = 1.0; }
        state.hp = mob.hp;
        snapshots.push_back(state);
    }
    transport.publishMobs(std::move(snapshots));
    return contactDamage;
}

MobLoop::Hit MobLoop::attack(Point player, bool facingRight, bool skill, const SkillHitbox* hitbox) {
    Mob* target = nullptr; double nearest = skill ? 130 : 85;
    for (auto& mob : mobs_) {
        if (mob.snapshot.state == MobState::defeated) continue;
        const auto dx = mob.snapshot.position.x - player.x;
        const auto dy = mob.snapshot.position.y - player.y;
        if (skill && hitbox) {
            const auto left = facingRight ? -std::max(hitbox->lt.x, hitbox->rb.x) : std::min(hitbox->lt.x, hitbox->rb.x);
            const auto right = facingRight ? -std::min(hitbox->lt.x, hitbox->rb.x) : std::max(hitbox->lt.x, hitbox->rb.x);
            if (dx < left || dx > right || dy < std::min(hitbox->lt.y, hitbox->rb.y) ||
                dy > std::max(hitbox->lt.y, hitbox->rb.y)) continue;
        } else if (std::abs(dy) > 60 || (facingRight ? dx < -12 : dx > 12)) continue;
        const auto distance = std::abs(dx);
        if ((skill && hitbox) || distance <= nearest) { nearest = distance; target = &mob; }
    }
    if (!target) return {};
    static std::mt19937 random(0x4f746f6e);
    const int damage = (5 + static_cast<int>(random() % 4)) * (skill ? 2 : 1);
    target->hp = std::max<std::int64_t>(0, target->hp - damage);
    target->snapshot.hp = target->hp;
    const auto knockback = facingRight ? 12.0 : -12.0;
    target->snapshot.position.x = std::clamp(target->snapshot.position.x + knockback, target->left, target->right);
    if (target->floor) target->snapshot.position.y = target->floor->surface(target->snapshot.position.x);
    const bool defeated = target->hp == 0;
    if (defeated) defeat(target->snapshot.spawnIndex);
    else {
        target->snapshot.state = MobState::hit;
        target->hitRemaining = 0.25;
    }
    return {true, defeated, target->snapshot.spawnIndex, target->snapshot.species, target->snapshot.position, damage};
}

bool MobLoop::defeat(std::size_t spawnIndex) {
    if (spawnIndex >= mobs_.size()) return false;
    auto& mob = mobs_[spawnIndex];
    if (mob.snapshot.state == MobState::defeated) return false;
    mob.snapshot.state = MobState::defeated;
    mob.hp = 0;
    mob.snapshot.hp = 0;
    mob.remaining = mob.respawnDelay;
    return true;
}

}
