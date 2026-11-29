#pragma once

#include "physics/Field.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {

enum class HudAction { character, stats, quest, inventory, equipment, skills, keySetting };

class StatusHud {
public:
    explicit StatusHud(const std::filesystem::path& file);
    void draw(const PlayerVitals& stats, std::string_view name, std::string_view job) const;
    void drawPanel(Rectangle bounds) const;
    std::optional<HudAction> pointer(Vector2 position, bool pressed) const;
    bool contains(Vector2 position) const;
    bool ready() const;
private:
    wz::WzTextureCache cache_;
    wz::WzTextureCache::Handle background_, levelBackground_, levelCover_, gaugeBackground_, gaugeCover_, quickslot_, panel_;
    std::array<wz::WzTextureCache::Handle, 12> buttons_;
    std::array<std::array<wz::WzTextureCache::Handle, 3>, 3> gauges_;
    std::array<wz::WzTextureCache::Handle, 10> digits_;
    std::array<wz::WzTextureCache::Handle, 13> gaugeDigits_;
};

}
