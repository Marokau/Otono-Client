#pragma once
#include "wz/WzTextureCache.hpp"

namespace archive {
enum class QuestMarker { available, progress, complete };
class QuestMarkerRenderer {
public:
    explicit QuestMarkerRenderer(const std::filesystem::path& uiArchive);
    bool ready() const;
    void draw(Rectangle npcBounds, QuestMarker marker, double seconds) const;
private:
    struct Frame { wz::WzTextureCache::Handle texture; Vector2 origin{}; double endMs{}; };
    wz::WzTextureCache cache_;
    std::array<std::vector<Frame>, 3> frames_;
};
}
