#include "MobLoop.hpp"
#include "WorldServer.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

int main(int argc, char** argv) try {
    if (argc != 4) throw std::runtime_error("Expected map, mob, and skill archive paths");
    const wz::WzArchive archive(argv[1], 95);
    const auto& roots = archive.root().directories;
    const auto mapRoot = std::find_if(roots.begin(), roots.end(), [](const auto& node) { return node.name == "Map"; });
    if (mapRoot == roots.end() || mapRoot->directories.empty()) throw std::runtime_error("Missing Map directory");
    for (const auto& entry : mapRoot->directories.front().images) {
        const auto map = "Map/" + mapRoot->directories.front().name + "/" + entry.name();
        const auto image = archive.loadImage(map);
        const auto* life = image.find("life");
        if (!life || !image.find("foothold") || !image.find("portal")) continue;
        const auto hasMob = std::any_of(life->children.begin(), life->children.end(), [](const auto& row) {
            const auto* type = row.child("type");
            const auto* value = type ? std::get_if<std::string>(&type->value) : nullptr;
            return value && *value == "m";
        });
        if (!hasMob) continue;
        auto field = archive::Field::read(archive, map);
        const auto actor = std::find_if(field.actors.begin(), field.actors.end(), [](const auto& row) { return !row.npc; });
        if (actor == field.actors.end()) continue;
        archive::MobCatalog catalog;
        catalog.load(argv[2], field);
        const auto& mob = catalog.at(actor->id);
        if (mob.hp <= 0 || mob.lowerRight.x <= mob.upperLeft.x || mob.lowerRight.y <= mob.upperLeft.y ||
            mob.stances[0].empty() || mob.stances[0].front().canvas.rgba().empty())
            throw std::runtime_error("Incomplete mob data");
        actor->respawnSeconds = 1;
        archive::MobLoop loop(argv[2], field);
        archive::InMemoryTransport transport;
        const auto retaliation = loop.tick(actor->position, transport);
        if (retaliation <= 0) throw std::runtime_error("Mob did not damage a player in contact range");
        if (transport.mobs().empty() || transport.mobs()[0].state != archive::MobState::alert)
            throw std::runtime_error("Mob did not alert near the player");
        if (!loop.defeat(0)) throw std::runtime_error("Could not mark mob defeated");
        loop.tick(actor->position, transport);
        if (transport.mobs()[0].state != archive::MobState::defeated)
            throw std::runtime_error("Defeated mob respawned early");
        for (int i = 0; i < 120; ++i) loop.tick({1e6, 1e6}, transport);
        if (transport.mobs()[0].state == archive::MobState::defeated ||
            transport.mobs()[0].state == archive::MobState::alert)
            throw std::runtime_error("Mob failed to respawn outside alert range");
        const auto baseline = transport.mobs();
        for (int i = 0; i < 150; ++i) loop.tick({1e6, 1e6}, transport);
        bool moved = false;
        for (const auto& snapshot : transport.mobs()) {
            if (snapshot.state != archive::MobState::patrol) continue;
            moved |= snapshot.position.x != baseline.at(snapshot.spawnIndex).position.x;
            const auto floor = std::find_if(field.footholds.begin(), field.footholds.end(), [&](const auto& segment) {
                return segment.left.x <= snapshot.position.x && snapshot.position.x <= segment.right.x &&
                    segment.left.x < segment.right.x &&
                    std::abs(segment.surface(snapshot.position.x) - snapshot.position.y) < 0.001;
            });
            if (floor == field.footholds.end()) throw std::runtime_error("Patrol left the field's footholds");
        }
        if (!moved) throw std::runtime_error("No patrol moved along a foothold");

        archive::MobLoop fight(argv[2], field);
        archive::InMemoryTransport fightTransport;
        auto attacker = actor->position;
        attacker.x -= 20;
        const auto miss = fight.attack({attacker.x - 500, attacker.y}, true, false);
        if (miss.hit) throw std::runtime_error("Out-of-range attack hit a mob");
        std::int64_t priorHp = mob.hp;
        archive::MobLoop::Hit hit;
        for (int strikes = 0; strikes < 10000 && !hit.defeated; ++strikes) {
            hit = fight.attack(attacker, true, false);
            if (!hit.hit || hit.damage < 5 || hit.damage > 8) throw std::runtime_error("Invalid deterministic melee hit");
            fight.tick(attacker, fightTransport);
            const auto& snapshot = fightTransport.mobs().at(hit.spawnIndex);
            if (snapshot.hp > priorHp || snapshot.hp > snapshot.maxHp) throw std::runtime_error("Mob HP did not decrease");
            priorHp = snapshot.hp;
        }
        if (!hit.defeated || fight.attack(attacker, true, false).hit)
            throw std::runtime_error("Defeat was not final before respawn");

        archive::InMemoryTransport combatTransport;
        int pickups = 0;
        archive::WorldServer::CombatServices services{
            [](std::string_view) { return std::optional<std::int32_t>{2000000}; },
            [&](std::int32_t item) { if (item != 2000000) return false; ++pickups; return true; }};
        archive::PlayerVitals vitals{50,50,25,25,0,5,1};
        archive::WorldServer combat(field, combatTransport, &archive, argv[2], vitals, std::move(services), argv[3]);
        if (!combat.restore(attacker)) throw std::runtime_error("Could not stage server combat");
        archive::Input skill; skill.skill = true;
        combatTransport.send(skill); combat.tick();
        if (combatTransport.snapshot().vitals.mp != 22) throw std::runtime_error("Skill did not consume MP");
        for (int strikes = 0; strikes < 10000 && combatTransport.drops().empty(); ++strikes) {
            archive::Input attack; attack.attack = true; combatTransport.send(attack); combat.tick();
        }
        if (combatTransport.drops().size() != 1 || combatTransport.snapshot().vitals.level != 2)
            throw std::runtime_error("Server defeat did not produce one drop and level-up");
        const auto drop = combatTransport.drops().front();
        if (!combat.restore(drop.position)) throw std::runtime_error("Could not reach combat drop");
        archive::Input pickup; pickup.pickup = true; combatTransport.send(pickup); combat.tick();
        combatTransport.send(pickup); combat.tick();
        if (!combatTransport.drops().empty() || pickups != 1) throw std::runtime_error("Drop pickup was not one-time");

        archive::InMemoryTransport recoveryTransport;
        archive::WorldServer recovery(field, recoveryTransport, &archive, argv[2],
            archive::PlayerVitals{2,50,25,25,0,15,1});
        if (!recovery.restore(actor->position)) throw std::runtime_error("Could not stage player recovery");
        recovery.tick();
        if (recoveryTransport.snapshot().vitals.hp != 0) throw std::runtime_error("Contact did not defeat the player");
        for (int ticks = 0; ticks < 242; ++ticks) recovery.tick();
        if (recoveryTransport.snapshot().vitals.hp != recoveryTransport.snapshot().vitals.maxHp)
            throw std::runtime_error("Defeated player did not recover full HP");
        std::cout << map << " mob " << actor->id << " HP " << mob.hp << '\n';
        return 0;
    }
    throw std::runtime_error("Expected a map containing an archived mob spawn");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
