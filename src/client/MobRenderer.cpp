#include "MobRenderer.hpp"

#include <cmath>
#include <numeric>

namespace archive {

std::size_t MobRenderer::draw(const MobCatalog* catalog, const std::vector<MobSnapshot>& mobs, double seconds) {
    if (!catalog) return 0;
    std::size_t drawn = 0;
    for (const auto& mob : mobs) {
        const auto& type = catalog->at(mob.species);
        std::size_t stance = mob.state == MobState::defeated ? 3 :
            mob.state == MobState::hit ? 2 : mob.state == MobState::idle ? 0 : 1;
        if (type.stances[stance].empty()) {
            if (stance == 3) continue;
            stance = 0;
        }
        const auto& frames = type.stances[stance];
        const auto duration = std::accumulate(frames.begin(), frames.end(), 0.0,
            [](double sum, const MobFrame& frame) { return sum + frame.delayMs; });
        auto elapsed = std::fmod(seconds * 1000, duration);
        std::size_t index = 0;
        for (; index + 1 < frames.size() && elapsed >= frames[index].delayMs; ++index)
            elapsed -= frames[index].delayMs;
        const auto& frame = frames[index];
        const auto key = mob.species + "/" + std::to_string(stance) + "/" + std::to_string(index);
        auto texture = retained_.find(key);
        if (texture == retained_.end()) texture = retained_.try_emplace(key, cache_.load(key, frame.canvas)).first;
        const auto width = static_cast<float>(frame.canvas.width);
        const auto height = static_cast<float>(frame.canvas.height);
        const auto origin = static_cast<float>(frame.origin.x);
        const Vector2 position{static_cast<float>(mob.position.x) - (mob.facingRight ? width - origin : origin),
            static_cast<float>(mob.position.y) - static_cast<float>(frame.origin.y)};
        DrawTextureRec(*texture->second, {0, 0, mob.facingRight ? -width : width, height}, position, WHITE);
        ++drawn;
    }
    return drawn;
}

}
