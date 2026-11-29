#include "QuestMarkerRenderer.hpp"
#include <algorithm>
#include <cmath>

namespace archive {
QuestMarkerRenderer::QuestMarkerRenderer(const std::filesystem::path& uiArchive) {
    if (!std::filesystem::exists(uiArchive)) return;
    const wz::WzArchive archive(uiArchive, 95);
    const auto image = archive.loadImage("UIWindow.img");
    constexpr std::array<const char*, 3> nodes{"QuestIcon/0", "QuestIcon/1", "QuestIcon/2"};
    for (std::size_t kind = 0; kind < nodes.size(); ++kind) {
        const auto* root = image.find(nodes[kind]);
        if (!root) continue;
        const auto append = [&](const wz::Property& node, std::string path) {
            const auto* canvas = std::get_if<wz::Canvas>(&node.value);
            if (!canvas) return;
            Vector2 origin{};
            if (const auto* child = node.child("origin"))
                if (const auto* point = std::get_if<wz::Vector2D>(&child->value))
                    origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
            std::int64_t delay = 100;
            if (const auto* child = node.child("delay"))
                if (const auto* value = std::get_if<std::int64_t>(&child->value)) delay = *value;
            const auto prior = frames_[kind].empty() ? 0.0 : frames_[kind].back().endMs;
            frames_[kind].push_back({cache_.load("UIWindow.img/" + path, *canvas), origin,
                prior + static_cast<double>(std::max<std::int64_t>(1, delay))});
        };
        for (std::size_t index = 0; index < root->children.size(); ++index) {
            const auto path = std::string(nodes[kind]) + "/" + std::to_string(index);
            if (const auto* frame = image.find(path)) append(*frame, path);
        }
    }
}
bool QuestMarkerRenderer::ready() const {
    return std::ranges::all_of(frames_, [](const auto& frames) { return !frames.empty(); });
}
void QuestMarkerRenderer::draw(Rectangle bounds, QuestMarker marker, double seconds) const {
    const auto& frames = frames_[static_cast<std::size_t>(marker)];
    if (frames.empty() || bounds.width <= 0) return;
    const auto time = std::fmod(seconds * 1000.0, frames.back().endMs);
    const auto& frame = *std::upper_bound(frames.begin(), frames.end(), time,
        [](double value, const Frame& candidate) { return value < candidate.endMs; });
    const Vector2 anchor{bounds.x + bounds.width / 2, bounds.y - 8};
    DrawTextureV(*frame.texture, {anchor.x - frame.origin.x, anchor.y - frame.origin.y}, WHITE);
}
}
