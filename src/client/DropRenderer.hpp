#pragma once
#include "net/InMemoryTransport.hpp"
#include "wz/WzTextureCache.hpp"
#include <map>
namespace archive {
class DropRenderer {
public:
    explicit DropRenderer(const std::filesystem::path& itemArchive);
    bool draw(const std::vector<DropSnapshot>& drops) const;
    bool ready(std::int32_t itemId) const { return icon(itemId) != nullptr; }
private:
    struct Icon { wz::WzTextureCache::Handle texture; Vector2 origin; };
    const Icon* icon(std::int32_t item) const;
    std::unique_ptr<wz::WzArchive> archive_;
    mutable wz::WzTextureCache cache_;
    mutable std::map<std::int32_t,std::optional<Icon>> icons_;
}; }
