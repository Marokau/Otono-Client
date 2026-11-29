#pragma once

#include "StarterCatalog.hpp"
#include "physics/Field.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {

class CharacterRenderer {
public:
    explicit CharacterRenderer(const std::filesystem::path& assets, const StarterLook& look);
    bool draw(const Player& player, double time, bool flipped, bool attacking = false) const;
    std::size_t partCount() const;
private:
    struct Part {
        wz::WzTextureCache::Handle texture;
        Vector2 offset;
        std::optional<std::size_t> z;
    };
    struct Frame {
        std::vector<Part> parts;
        std::uint64_t end{};
    };
    wz::WzTextureCache cache_;
    std::array<std::vector<Frame>, 5> poses_;
};

}
