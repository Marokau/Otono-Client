#include "StarterCatalog.hpp"

#include <algorithm>

namespace archive {

StarterCatalog::StarterCatalog(const std::filesystem::path& file, std::string_view groupRoot) {
    if (!std::filesystem::exists(file)) return;
    const wz::WzArchive archive(file, 95);
    const auto info = archive.loadImage("MakeCharInfo.img");
    for (std::size_t group = 0; group < choices_.size(); ++group) {
        const auto* rows = info.find(std::string(groupRoot) + "/" + std::to_string(group));
        if (!rows) throw wz::Error("Missing starter choice group " + std::to_string(group));
        auto& options = choices_[group];
        for (const auto& child : rows->children) {
            if (const auto* id = std::get_if<std::int64_t>(&child.value); id && *id >= 0 &&
                std::find(options.begin(), options.end(), *id) == options.end()) options.push_back(*id);
        }
        if (options.empty()) throw wz::Error("Empty starter choice group " + std::to_string(group));
    }
}

StarterLook StarterCatalog::defaults() const {
    StarterLook look{};
    for (std::size_t i = 0; i < look.size(); ++i)
        if (!choices_[i].empty()) look[i] = choices_[i].front();
    return look;
}

bool StarterCatalog::valid(const StarterLook& look) const {
    for (std::size_t i = 0; i < look.size(); ++i)
        if (std::find(choices_[i].begin(), choices_[i].end(), look[i]) == choices_[i].end()) return false;
    return true;
}

}
