#pragma once

#include "FieldGuide.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {

class NpcRenderer {
public:
    NpcRenderer(const std::filesystem::path& file, const Field& field, const FieldGuide& guide);
    bool draw(const FieldActor& actor, double seconds) const;
    bool hasSprite(const FieldActor& actor) const;
    Rectangle bounds(const FieldActor& actor, double seconds) const;
private:
    struct Frame {
        wz::WzTextureCache::Handle texture;
        wz::Vector2D origin;
        double endMs;
    };
    struct Sprite {
        std::string name;
        std::vector<Frame> frames;
    };
    struct NamePlate {
        wz::WzTextureCache::Handle west, center, east;
    } namePlate_;
    wz::WzTextureCache cache_;
    std::map<std::string, Sprite> sprites_;
    const Frame* frame(const FieldActor& actor, double seconds) const;
};

}
