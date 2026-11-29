#pragma once

#include "wz/WzArchive.hpp"

namespace archive {

inline constexpr std::array<const char*, 8> starterLabels{
    "Face", "Hair", "Hair color", "Skin", "Coat", "Pants", "Shoes", "Weapon"
};

using StarterLook = std::array<std::int64_t, starterLabels.size()>;

class StarterCatalog {
public:
    explicit StarterCatalog(const std::filesystem::path& file, std::string_view groupRoot = "Info/CharMale");
    const std::vector<std::int64_t>& options(std::size_t group) const { return choices_.at(group); }
    StarterLook defaults() const;
    bool valid(const StarterLook& look) const;
private:
    std::array<std::vector<std::int64_t>, starterLabels.size()> choices_;
};

}
