#include "FieldGuide.hpp"

#include <cmath>

namespace archive {
namespace {
std::string text(const wz::Property& entry, std::string_view key) {
    if (const auto* property = entry.child(key))
        if (const auto* value = std::get_if<std::string>(&property->value)) return *value;
    return {};
}
}

void FieldGuide::loadNames(const std::filesystem::path& stringArchive) {
    if (!std::filesystem::exists(stringArchive)) return;
    const wz::WzArchive archive(stringArchive, 95);
    names_ = archive.loadImage("Npc.img");
}

const FieldActor* FieldGuide::nearby(Point position) const {
    const FieldActor* nearest = nullptr;
    double distance = 72;
    for (const auto& actor : field_.actors) {
        if (!actor.npc || actor.hidden) continue;
        const auto candidate = std::hypot(actor.position.x - position.x, actor.position.y - position.y);
        if (candidate < distance) {
            nearest = &actor;
            distance = candidate;
        }
    }
    return nearest;
}

NpcDetails FieldGuide::details(const FieldActor& npc) const {
    if (names_) {
        const auto first = npc.id.find_first_not_of('0');
        const auto key = first == std::string::npos ? std::string_view("0") : std::string_view(npc.id).substr(first);
        const auto* entry = names_->find(key);
        if (!entry) entry = names_->find(npc.id);
        if (entry) {
            auto name = text(*entry, "name");
            if (!name.empty()) return {std::move(name), text(*entry, "func")};
        }
    }
    return {"NPC " + npc.id, {}};
}

}
