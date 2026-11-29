#pragma once

#include "MobCatalog.hpp"
#include "net/InMemoryTransport.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {

class MobRenderer {
public:
    std::size_t draw(const MobCatalog* catalog, const std::vector<MobSnapshot>& mobs, double seconds);
private:
    wz::WzTextureCache cache_;
    std::map<std::string, wz::WzTextureCache::Handle> retained_;
};

}
