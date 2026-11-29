#include "PortalRenderer.hpp"
#include <algorithm>
#include <cmath>

namespace archive {
PortalRenderer::PortalRenderer(const std::filesystem::path& mapArchive) {
    if (!std::filesystem::exists(mapArchive)) return;
    const wz::WzArchive archive(mapArchive, 95);
    const auto image = archive.loadImage("MapHelper.img");
    const auto* animation = image.find("portal/game/pv");
    if (!animation) return;
    for (std::size_t index = 0; index < animation->children.size(); ++index) {
        const auto path = "portal/game/pv/" + std::to_string(index);
        const auto* node = image.find(path);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) continue;
        Vector2 origin{};
        if (const auto* child = node->child("origin"))
            if (const auto* point = std::get_if<wz::Vector2D>(&child->value))
                origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
        const auto prior = frames_.empty() ? 0.0 : frames_.back().endMs;
        frames_.push_back({cache_.load("MapHelper.img/" + path, *canvas), origin, prior + 100.0});
    }
}

void PortalRenderer::draw(const Field& field, double seconds) const {
    if (frames_.empty()) return;
    const auto time = std::fmod(seconds * 1000.0, frames_.back().endMs);
    const auto& frame = *std::upper_bound(frames_.begin(), frames_.end(), time,
        [](double value, const Frame& candidate) { return value < candidate.endMs; });
    for (const auto& portal : field.portals) {
        if (portal.type != 2 || portal.targetMap < 0 || portal.targetMap >= 999999999) continue;
        DrawTextureV(*frame.texture,
            {static_cast<float>(portal.position.x) - frame.origin.x,
             static_cast<float>(portal.position.y) - frame.origin.y}, WHITE);
    }
}
}
