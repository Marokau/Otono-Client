#pragma once

#include "wz/WzTextureCache.hpp"

namespace archive {

class MapRenderer {
public:
    MapRenderer(const wz::WzArchive& archive, std::string_view path);
    MapRenderer(const wz::WzArchive& archive, const wz::WzImage& map, bool allowMissingCanvas = false);
    void draw(Camera2D camera, double seconds, bool foreground = false, bool scrollHorizontal = false,
              bool hideRosterSignboard = false) const;
    std::size_t size() const { return sprites_.size(); }
    std::size_t animatedCount() const;

private:
    struct Frame {
        wz::WzTextureCache::Handle texture;
        Vector2 origin{};
        std::uint64_t endMs{};
    };
    struct Sprite {
        std::vector<Frame> frames;
        Vector2 position{}, parallax{}, spacing{};
        int layer{}, z{}, order{}, scrollX{};
        bool flip{}, repeatX{}, repeatY{}, rosterSignboard{};
        unsigned char alpha{255};
    };

    wz::WzTextureCache textures_;
    std::vector<Sprite> sprites_;
};

}
