#pragma once
#include "physics/Field.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {
class PortalRenderer {
public:
    explicit PortalRenderer(const std::filesystem::path& mapArchive);
    bool ready() const { return !frames_.empty(); }
    void draw(const Field& field, double seconds) const;
private:
    struct Frame { wz::WzTextureCache::Handle texture; Vector2 origin{}; double endMs{}; };
    wz::WzTextureCache cache_;
    std::vector<Frame> frames_;
};
}
