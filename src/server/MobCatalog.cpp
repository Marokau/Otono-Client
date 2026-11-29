#include "MobCatalog.hpp"

#include <algorithm>
#include <set>

namespace archive {
namespace {

std::int64_t integer(const wz::Property& property, std::string_view name, std::int64_t fallback) {
    if (const auto* node = property.child(name))
        if (const auto* value = std::get_if<std::int64_t>(&node->value)) return *value;
    return fallback;
}

wz::Vector2D point(const wz::Property& property, std::string_view name, wz::Vector2D fallback = {}) {
    if (const auto* node = property.child(name))
        if (const auto* value = std::get_if<wz::Vector2D>(&node->value)) return *value;
    return fallback;
}

std::string imagePath(std::string id) {
    if (id.empty() || id.size() > 7 || id.find_first_not_of("0123456789") != id.npos)
        throw wz::Error("Invalid mob archive ID: " + id);
    id.insert(0, 7 - id.size(), '0');
    return id + ".img";
}

}

void MobCatalog::load(const std::filesystem::path& file, const Field& field) {
    types_.clear();
    if (!std::filesystem::exists(file)) return;
    const wz::WzArchive archive(file, 95);
    for (const auto& actor : field.actors) {
        if (actor.npc || types_.contains(actor.id)) continue;
        const auto image = archive.loadImage(imagePath(actor.id));
        const auto* info = image.find("info");
        if (!info) throw wz::Error("Missing mob info: " + actor.id);
        MobSpecies species;
        species.hp = integer(*info, "maxHP", 0);
        species.speed = static_cast<int>(std::clamp<std::int64_t>(integer(*info, "speed", 0), -100, 1000));
        if (species.hp <= 0) throw wz::Error("Missing positive mob HP: " + actor.id);

        std::optional<wz::WzImage> linked;
        const wz::WzImage* graphics = &image;
        std::set<std::string> visited{imagePath(actor.id)};
        while (const auto* link = graphics->find("info/link")) {
            std::string id;
            if (const auto* text = std::get_if<std::string>(&link->value)) id = *text;
            else if (const auto* number = std::get_if<std::int64_t>(&link->value)) id = std::to_string(*number);
            else break;
            const auto path = imagePath(id);
            if (!visited.insert(path).second) throw wz::Error("Cyclic mob image link: " + actor.id);
            linked = archive.loadImage(path);
            graphics = &*linked;
        }
        constexpr std::array<std::string_view, 4> actions{"stand", "move", "hit1", "die1"};
        for (std::size_t stance = 0; stance < actions.size(); ++stance) {
            auto action = std::string(actions[stance]);
            const auto* frames = graphics->find(action);
            if (!frames && stance == 0) {
                action = "fly";
                frames = graphics->find(action);
            }
            if (!frames) continue;
            for (std::size_t index = 0; index < frames->children.size(); ++index) {
                const auto* frame = graphics->find(action + "/" + std::to_string(index));
                const auto* pixels = frame ? std::get_if<wz::Canvas>(&frame->value) : nullptr;
                if (!pixels) continue;
                const auto origin = point(*frame, "origin");
                const auto delay = static_cast<int>(std::clamp<std::int64_t>(integer(*frame, "delay", 100), 1, 100000));
                if (stance == 0 && species.stances[0].empty()) {
                    species.upperLeft = point(*frame, "lt", {-origin.x, -origin.y});
                    species.lowerRight = point(*frame, "rb", {pixels->width - origin.x, pixels->height - origin.y});
                }
                species.stances[stance].push_back({*pixels, origin, delay});
            }
        }
        if (species.stances[0].empty()) throw wz::Error("Missing mob sprite: " + actor.id);
        types_.try_emplace(actor.id, std::move(species));
    }
}

}
