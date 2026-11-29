#include "Field.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

namespace archive {
namespace {

const wz::Property& required(const wz::Property* property, std::string_view name) {
    if (!property) throw wz::Error("Missing field property: " + std::string(name));
    return *property;
}

double number(const wz::Property& property) {
    if (const auto* value = std::get_if<std::int64_t>(&property.value)) return static_cast<double>(*value);
    if (const auto* value = std::get_if<float>(&property.value)) return *value;
    if (const auto* value = std::get_if<double>(&property.value)) return *value;
    throw wz::Error("Expected a numeric field property: " + property.name);
}

double number(const wz::Property& parent, std::string_view name) {
    const auto value = number(required(parent.child(name), name));
    if (!std::isfinite(value)) throw wz::Error("Non-finite field property: " + std::string(name));
    return value;
}

int identifier(const wz::Property& parent, std::string_view name) {
    const auto& property = required(parent.child(name), name);
    const auto* value = std::get_if<std::int64_t>(&property.value);
    if (!value || *value < 0 || *value > std::numeric_limits<int>::max())
        throw wz::Error("Invalid foothold link");
    return static_cast<int>(*value);
}

}

double Foothold::surface(double x) const {
    return left.y + (right.y - left.y) * (x - left.x) / (right.x - left.x);
}

Field Field::read(const wz::WzArchive& archive, std::string_view imagePath) {
    const auto image = archive.loadImage(imagePath);
    const auto physics = archive.loadImage("Physics.img");
    Field result{};
    const auto& tuning = physics.root;
    result.speed = number(tuning, "walkSpeed");
    result.drag = number(tuning, "walkDrag");
    result.jumpSpeed = number(tuning, "jumpSpeed");
    result.gravity = number(tuning, "gravityAcc");
    result.fallSpeed = number(tuning, "fallSpeed");
    if (result.speed <= 0 || result.drag <= 0 || result.jumpSpeed <= 0 ||
        result.gravity <= 0 || result.fallSpeed <= 0)
        throw wz::Error("Invalid field movement constants");

    bool foundSpawn = false;
    if (const auto* portals = image.find("portal")) {
        for (const auto& row : portals->children) {
            const auto* name = row.child("pn");
            const auto* target = row.child("tn");
            const auto* label = name ? std::get_if<std::string>(&name->value) : nullptr;
            const auto* destination = target ? std::get_if<std::string>(&target->value) : nullptr;
            if (!label) continue;
            const Point position{number(row, "x"), number(row, "y")};
            const auto* script = row.child("script");
            const auto* scriptName = script ? std::get_if<std::string>(&script->value) : nullptr;
            result.portals.push_back({*label, destination ? *destination : std::string{}, scriptName ? *scriptName : std::string{}, position,
                row.child("tm") ? identifier(row, "tm") : 999999999,
                row.child("pt") ? identifier(row, "pt") : 0});
            if (*label == "sp" && !foundSpawn) {
                result.spawn = position;
                foundSpawn = true;
            }
        }
    }
    const auto& root = required(image.find("foothold"), "foothold");
    for (const auto& layer : root.children)
        for (const auto& group : layer.children)
            for (const auto& entry : group.children) {
                int id = 0;
                const auto* end = entry.name.data() + entry.name.size();
                const auto parsed = std::from_chars(entry.name.data(), end, id);
                if (parsed.ec != std::errc{} || parsed.ptr != end || id <= 0)
                    throw wz::Error("Invalid foothold ID");
                result.footholds.push_back({id, identifier(entry, "prev"), identifier(entry, "next"),
                    {number(entry, "x1"), number(entry, "y1")},
                    {number(entry, "x2"), number(entry, "y2")},
                    entry.child("forbidFallDown") && number(entry, "forbidFallDown") == 1});
            }

    auto& footholds = result.footholds;
    std::sort(footholds.begin(), footholds.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    if (footholds.empty() || std::adjacent_find(footholds.begin(), footholds.end(),
            [](const auto& a, const auto& b) { return a.id == b.id; }) != footholds.end())
        throw wz::Error("Missing or duplicate field footholds");
    if (!foundSpawn) {
        if (result.portals.empty()) throw wz::Error("Field has no spawn portal");
        result.spawn = result.portals.front().position;
    }
    result.left = result.spawn.x;
    result.right = result.spawn.x;
    result.bottom = result.spawn.y;
    result.top = result.spawn.y;
    for (const auto& foothold : footholds) {
        result.left = std::min({result.left, foothold.left.x, foothold.right.x});
        result.right = std::max({result.right, foothold.left.x, foothold.right.x});
        result.bottom = std::max({result.bottom, foothold.left.y, foothold.right.y});
        result.top = std::min({result.top, foothold.left.y, foothold.right.y});
    }
    result.bottom += 200;
    result.top -= 240;
    if (const auto* info = image.find("info")) {
        if (info->child("VRLeft")) result.left = number(*info, "VRLeft");
        if (info->child("VRRight")) result.right = number(*info, "VRRight");
        if (info->child("VRBottom")) result.bottom = number(*info, "VRBottom");
        if (info->child("VRTop")) result.top = number(*info, "VRTop");
        if (const auto* bgm = info->child("bgm"))
            if (const auto* path = std::get_if<std::string>(&bgm->value)) result.bgm = *path;
    }
    if (result.left >= result.right) throw wz::Error("Invalid field bounds");

    if (const auto* life = image.find("life")) {
        for (const auto& entry : life->children) {
            const auto& id = required(entry.child("id"), "life/id");
            const auto& type = required(entry.child("type"), "life/type");
            const auto* text = std::get_if<std::string>(&id.value);
            const auto* kind = std::get_if<std::string>(&type.value);
            if (!text || !kind || (*kind != "n" && *kind != "m")) continue;
            const auto x = number(entry, "x");
            auto y = number(entry, entry.child("cy") ? "cy" : "y");
            const int foothold = entry.child("fh") ? identifier(entry, "fh") : 0;
            if (*kind == "n" && foothold) {
                const auto ground = std::lower_bound(footholds.begin(), footholds.end(), foothold,
                    [](const Foothold& floor, int id) { return floor.id < id; });
                if (ground != footholds.end() && ground->id == foothold && ground->left.x < ground->right.x &&
                    ground->left.x <= x && x <= ground->right.x)
                    y = ground->surface(x);
            }
            result.actors.push_back({*text, {x, y}, *kind == "n",
                    entry.child("rx0") ? number(entry, "rx0") : result.left,
                    entry.child("rx1") ? number(entry, "rx1") : result.right,
                    foothold,
                    entry.child("mobTime") ? identifier(entry, "mobTime") : 0,
                    entry.child("hide") && identifier(entry, "hide") != 0});
        }
    }
    if (const auto* ladders = image.find("ladderRope")) {
        for (const auto& entry : ladders->children) {
            const auto y1 = number(entry, "y1");
            const auto y2 = number(entry, "y2");
            if (y1 != y2) result.ladders.push_back({number(entry, "x"), std::min(y1, y2), std::max(y1, y2)});
        }
    }
    return result;
}

Simulation::Simulation(const Field& field, PlayerVitals vitals)
    : field_(field), player_{field.spawn, 0, 0, 0, false, vitals} {}

const Foothold* Simulation::foothold(int id) const {
    const auto& fields = field_.footholds;
    const auto entry = std::lower_bound(fields.begin(), fields.end(), id,
        [](const auto& floor, int key) { return floor.id < key; });
    return entry != fields.end() && entry->id == id ? &*entry : nullptr;
}

bool Simulation::restore(Point position) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        position.x < field_.left || position.x > field_.right || position.y > field_.bottom)
        return false;
    player_ = Player{position, 0, 0, 0, false, player_.vitals};
    ladder_.reset();
    ignoredFootholdId_ = 0;
    return true;
}

void Simulation::setVitals(PlayerVitals vitals) {
    player_.vitals = vitals;
}

void Simulation::recover() {
    player_.vitals.hp = player_.vitals.maxHp;
    player_.vitals.mp = player_.vitals.maxMp;
    restore(field_.spawn);
}

void Simulation::damage(int amount) { player_.vitals.hp = std::max(0, player_.vitals.hp - std::max(0, amount)); }
bool Simulation::spendMp(int amount) {
    if (amount < 0 || player_.vitals.mp < amount) return false;
    player_.vitals.mp -= amount; return true;
}
void Simulation::gainExperience(int amount) {
    player_.vitals.experience += std::max(0, amount);
    while (player_.vitals.experience >= player_.vitals.nextLevel) {
        player_.vitals.experience -= player_.vitals.nextLevel;
        ++player_.vitals.level;
        player_.vitals.nextLevel = std::max(player_.vitals.nextLevel + 10, player_.vitals.nextLevel * 3 / 2);
        player_.vitals.maxHp += 5; player_.vitals.maxMp += 3;
        player_.vitals.hp = player_.vitals.maxHp; player_.vitals.mp = player_.vitals.maxMp;
    }
}

void Simulation::tick(Input input) {
    if (input.reset) restore(field_.spawn);
    const auto from = player_.position;
    if (!ladder_ && input.vertical && !input.jump) {
        for (std::size_t index = 0; index < field_.ladders.size(); ++index) {
            const auto& ladder = field_.ladders[index];
            if (std::abs(from.x - ladder.x) <= 8 && from.y >= ladder.top - 4 && from.y <= ladder.bottom + 4 &&
                (input.vertical < 0 ? from.y > ladder.top : from.y < ladder.bottom)) {
                ladder_ = index;
                ignoredFootholdId_ = 0;
                break;
            }
        }
    }
    if (ladder_) {
        const auto& ladder = field_.ladders[*ladder_];
        player_ = Player{{ladder.x, std::clamp(from.y + std::clamp(input.vertical, -1, 1) *
            field_.speed * stepSeconds, ladder.top, ladder.bottom)}, 0, 0, 0, true, player_.vitals};
        if (input.jump || (input.vertical < 0 && player_.position.y == ladder.top) ||
            (input.vertical > 0 && player_.position.y == ladder.bottom)) {
            ladder_.reset();
            player_.climbing = false;
        }
        return;
    }
    if (input.horizontal) {
        player_.vx = std::clamp(input.horizontal, -1, 1) * field_.speed;
    } else {
        const auto speed = std::max(0.0, std::abs(player_.vx) - field_.drag * stepSeconds);
        player_.vx = std::copysign(speed, player_.vx);
    }
    auto* ground = foothold(player_.ground);
    if (input.jump && ground) {
        if (input.vertical <= 0 || !ground->forbidFallDown) {
            if (input.vertical > 0) {
                ignoredFootholdId_ = ground->id;
                player_.vy = -120;
            } else {
                player_.vy = -field_.jumpSpeed;
            }
            player_.ground = 0;
            ground = nullptr;
        }
    }
    double horizontalSpeed = player_.vx;
    if (ground) {
        const auto dx = ground->right.x - ground->left.x;
        const auto dy = ground->right.y - ground->left.y;
        horizontalSpeed *= dx / std::hypot(dx, dy);
    }
    const auto requestedX = std::clamp(from.x + horizontalSpeed * stepSeconds, field_.left, field_.right);
    // Vertical foothold records link adjacent platform segments in the WZ
    // graph. They are not player-blocking walls; treating them as collision
    // strands characters at platform joins such as Mushroom Park x=726.
    const auto x = requestedX;
    for (std::size_t visited = 0; ground && visited < field_.footholds.size(); ++visited) {
        if (x >= ground->left.x && x <= ground->right.x) {
            player_.position = {x, ground->surface(x)};
            player_.ground = ground->id;
            return;
        }
        const bool forward = x > ground->right.x;
        const auto* next = foothold(forward ? ground->next : ground->previous);
        if (!next || next->left.x >= next->right.x) break;
        const auto a = forward ? ground->right : ground->left;
        const auto b = forward ? next->left : next->right;
        if (a.x != b.x || a.y != b.y) break;
        ground = next;
    }

    player_.ground = 0;
    player_.vy = std::min(field_.fallSpeed, player_.vy + field_.gravity * stepSeconds);
    const Point to{x, from.y + player_.vy * stepSeconds};
    double firstContact = 2;
    if (player_.vy >= 0) {
        for (const auto& segment : field_.footholds) {
            if (segment.id == ignoredFootholdId_ || segment.left.x >= segment.right.x) continue;
            const double above = from.y - segment.surface(from.x);
            const double below = to.y - segment.surface(to.x);
            if (above > 0 || below < 0 || below <= above) continue;
            const double t = -above / (below - above);
            const double hitX = from.x + (to.x - from.x) * t;
            if (t < firstContact && hitX >= segment.left.x && hitX <= segment.right.x) {
                firstContact = t;
                ground = &segment;
            }
        }
    }
    if (firstContact <= 1) {
        const double hitX = from.x + (to.x - from.x) * firstContact;
        player_.position = {hitX, ground->surface(hitX)};
        player_.vy = 0;
        player_.ground = ground->id;
        ignoredFootholdId_ = 0;
    } else {
        player_.position = to;
    }
    if (const auto* ignored = foothold(ignoredFootholdId_)) {
        const auto checkX = std::clamp(player_.position.x, ignored->left.x, ignored->right.x);
        if (player_.vy >= 0 && player_.position.y > ignored->surface(checkX))
            ignoredFootholdId_ = 0;
    }
    if (player_.position.y > field_.bottom) restore(field_.spawn);
}

}
