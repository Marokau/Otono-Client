#include "WorldServer.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

namespace {

void check(bool condition, const char* failure) {
    if (!condition) throw std::runtime_error(failure);
}

void checkTraversal() {
    archive::Field field{};
    field.spawn = {25, 0};
    field.left = 0;
    field.right = 200;
    field.bottom = 150;
    field.speed = 120;
    field.drag = 300;
    field.jumpSpeed = 180;
    field.gravity = 600;
    field.fallSpeed = 400;
    field.footholds = {{1, 0, 0, {0, 0}, {100, 100}}, {2, 0, 0, {0, 120}, {200, 120}},
        {3, 0, 0, {100, 0}, {100, 100}}};
    field.ladders = {{25, 25, 120}};
    archive::Simulation sim(field);
    for (int i = 0; i < 120; ++i) sim.tick({});
    check(sim.player().ground == 1, "Player missed the slope");
    sim.tick({1});
    check(std::abs(sim.player().position.x - (25 + std::sqrt(0.5))) < 0.0001,
        "Walking speed did not project onto the slope");
    sim.tick({0, true, false, 1});
    check(sim.player().ground == 0 && std::abs(sim.player().vy + 115) < 0.001,
        "Down-jump did not apply the requested impulse before gravity");
    for (int i = 0; i < 120; ++i) sim.tick({});
    check(sim.player().ground == 2, "Down-jump missed the lower floor");

    check(sim.restore({95, 95}), "Could not place the player beside the wall");
    sim.tick({});
    for (int i = 0; i < 30; ++i) sim.tick({1});
    check(sim.player().position.x > 100,
        "Vertical foothold linkage incorrectly blocked ground movement");
    check(sim.restore({95, 50}), "Could not stage airborne wall collision");
    for (int i = 0; i < 30; ++i) sim.tick({1});
    check(sim.player().position.x > 100, "Vertical foothold linkage incorrectly blocked airborne movement");

    field.footholds.front().forbidFallDown = true;
    check(sim.restore({25, 25}), "Could not place the player on the protected slope");
    sim.tick({});
    sim.tick({0, true, false, 1});
    check(sim.player().ground == 1, "Drop-down ignored the foothold restriction");
    sim.tick({0, true});
    check(sim.player().ground == 0 && sim.player().vy < -120,
        "Protected foothold prevented a regular jump");
    for (int i = 0; i < 140; ++i) sim.tick({});
    check(sim.player().ground == 1, "The slope did not catch a regular jump");

    check(sim.restore({25, 120}), "Could not place the player at the ladder base");
    for (int i = 0; i < 20; ++i) sim.tick({0, false, false, -1});
    check(sim.player().climbing && sim.player().position.y < 120 && sim.player().position.x == 25,
        "Player did not attach and climb");
    for (int i = 0; i < 120; ++i) sim.tick({0, false, false, -1});
    check(!sim.player().climbing && sim.player().ground == 1, "Player did not dismount at the top");
    for (int i = 0; i < 25; ++i) sim.tick({0, false, false, 1});
    check(sim.player().climbing && sim.player().position.y > 25, "Player did not descend the ladder");
    for (int i = 0; i < 120; ++i) sim.tick({0, false, false, 1});
    check(!sim.player().climbing && sim.player().ground == 2, "Player did not dismount at the bottom");
}
}

int main(int argc, char** argv) try {
    checkTraversal();
    check(argc == 2, "Expected the path to assets/Map.wz");
    const wz::WzArchive archive(argv[1], 95);
    const auto explorerStart = archive::Field::read(archive, "Map/Map0/000000000.img");
    check(!explorerStart.footholds.empty(), "Explorer starting map has no footholds");
    check(!explorerStart.portals.empty(), "Explorer starting map has no portals");
    const auto field = archive::Field::read(archive, "Map/Map0/000010000.img");
    const auto hiddenNpc = std::ranges::find(field.actors, std::string("0002007"), &archive::FieldActor::id);
    check(hiddenNpc != field.actors.end() && hiddenNpc->hidden,
        "Map.wz hidden NPC metadata was not preserved");
    archive::InMemoryTransport transport;
    archive::WorldServer server(field, transport);
    for (int i = 0; i < 180; ++i) server.tick();
    const auto initial = transport.snapshot();
    check(initial.ground != 0, "Player did not land after spawning");

    transport.send({1, true});
    transport.send({1, false});
    server.tick();
    const auto jump = transport.snapshot();
    check(jump.ground == 0 && jump.position.y < initial.position.y &&
        jump.position.x > initial.position.x, "Queued jump or horizontal motion was lost");
    transport.send({0, false});
    for (int i = 0; i < 180; ++i) server.tick();
    const auto landed = transport.snapshot();
    check(landed.ground != 0 && landed.position.x > initial.position.x, "Player did not land after jumping");

    check(server.restore(landed.position), "Could not restore a valid position");
    const auto restored = transport.snapshot().position;
    check(restored.x == landed.position.x && restored.y == landed.position.y, "Restore changed position");
    check(!server.restore({std::numeric_limits<double>::quiet_NaN(), 0}), "Accepted a non-finite save");
    transport.send({0, false, true});
    server.tick();
    check(std::abs(transport.snapshot().position.x - field.spawn.x) < 0.001, "Reset missed spawn");
    archive::InMemoryTransport travel;
    archive::WorldServer zones(field, travel, &archive);
    const auto source = std::find_if(field.portals.begin(), field.portals.end(), [](const auto& portal) {
        return portal.type != 0 && !portal.targetName.empty() && portal.targetMap < 999999999;
    });
    check(source != field.portals.end(), "Expected a portal linking two archived zones");
    check(zones.restore(source->position), "Could not place player at portal");
    archive::Input enter;
    enter.usePortal = true;
    travel.send(enter);
    zones.tick();
    const auto change = travel.receiveZone();
    check(change.has_value(), "Server did not issue a zone change");
    const auto target = std::find_if(zones.field().portals.begin(), zones.field().portals.end(),
        [&](const auto& portal) { return portal.name == source->targetName; });
    check(target != zones.field().portals.end() && change->spawn.x == target->position.x &&
        change->spawn.y == target->position.y, "Transition did not use the destination portal");
    check(!travel.receiveZone(), "Zone notification was delivered twice");
    const auto destinationMobCount = travel.mobs().size();
    zones.tick();
    check(travel.mobs().size() == destinationMobCount, "Repeated destination tick duplicated mob spawns");
    std::vector<std::size_t> spawnIds;
    for (const auto& mob : travel.mobs()) spawnIds.push_back(mob.spawnIndex);
    std::ranges::sort(spawnIds);
    check(std::adjacent_find(spawnIds.begin(), spawnIds.end()) == spawnIds.end(),
        "Destination contains duplicate mob spawn identities");

    const auto imageFor = [](std::int32_t id) {
        auto digits = std::to_string(id); digits.insert(0, 9 - digits.size(), '0');
        return "Map/Map" + digits.substr(0, 1) + "/" + digits + ".img";
    };
    std::optional<archive::Field> roundSource;
    std::optional<std::int32_t> roundSourceId;
    std::size_t roundPortal = 0;
    for (const auto id : {100000000, 101000000, 102000000, 103000000, 104000000}) {
        const auto sourceImage = imageFor(id);
        if (!archive.root().image(sourceImage)) continue;
        auto candidate = archive::Field::read(archive, sourceImage);
        for (std::size_t i = 0; i < candidate.portals.size(); ++i) {
            const auto& portal = candidate.portals[i];
            if (portal.type == 0 || portal.targetMap >= 999999999 || portal.targetName.empty()) continue;
            const auto destinationImage = imageFor(portal.targetMap);
            if (!archive.root().image(destinationImage)) continue;
            const auto destination = archive::Field::read(archive, destinationImage);
            if (std::ranges::any_of(destination.portals, [&](const auto& back) {
                    return back.type != 0 && back.targetMap == id && !back.targetName.empty();
                })) { roundPortal = i; roundSourceId = id; roundSource = std::move(candidate); break; }
        }
        if (roundSource) break;
    }
    check(roundSource.has_value(), "Could not find a bidirectional archived field pair");
    const auto originalPortal = roundSource->portals[roundPortal];
    archive::InMemoryTransport roundTravel;
    archive::WorldServer roundZones(*roundSource, roundTravel, &archive);
    check(roundZones.restore(originalPortal.position), "Could not stage bidirectional source portal");
    roundTravel.send(enter); roundZones.tick();
    const auto outward = roundTravel.receiveZone();
    check(outward.has_value(), "Bidirectional pair did not transition outward");
    const auto originalImage = imageFor(*roundSourceId);
    const auto returnPortal = std::ranges::find_if(roundZones.field().portals, [&](const auto& portal) {
        return portal.type != 0 && portal.targetMap < 999999999 && imageFor(portal.targetMap) == originalImage;
    });
    check(returnPortal != roundZones.field().portals.end(), "Bidirectional destination lost its return portal");
    check(roundZones.restore(returnPortal->position), "Could not stage return portal");
    roundTravel.send(enter); roundZones.tick();
    const auto returned = roundTravel.receiveZone();
    check(returned && returned->image == originalImage, "Round trip did not return to its source field");

    auto invalidField = field;
    invalidField.portals.push_back({"missing", "nowhere", "", invalidField.spawn, 999999998, 2});
    archive::InMemoryTransport invalidTravel;
    archive::WorldServer invalidZones(invalidField, invalidTravel, &archive);
    check(invalidZones.restore(invalidField.spawn), "Could not stage invalid destination");
    invalidTravel.send(enter);
    invalidZones.tick();
    check(!invalidTravel.receiveZone() && &invalidZones.field() == &invalidField,
        "Missing destination removed the actor from the valid source field");
    std::cout << "Portal target: " << change->image << '\n';
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
