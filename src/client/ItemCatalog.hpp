#pragma once
#include "wz/WzTextureCache.hpp"
#include <map>
#include <memory>
#include <optional>

namespace archive {
struct ItemView {
    wz::WzTextureCache::Handle icon;
    Vector2 origin{};
    std::string name, description;
};

class ItemCatalog {
public:
    explicit ItemCatalog(const std::filesystem::path& assets);
    const ItemView* view(std::int32_t itemId) const;
private:
    std::unique_ptr<wz::WzArchive> items_, strings_;
    mutable wz::WzTextureCache cache_;
    mutable std::map<std::int32_t, std::optional<ItemView>> cacheById_;
    mutable std::map<std::string, wz::WzImage> stringImages_;
};
}
