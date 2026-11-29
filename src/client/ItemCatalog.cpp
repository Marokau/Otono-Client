#include "ItemCatalog.hpp"

namespace archive {
ItemCatalog::ItemCatalog(const std::filesystem::path& assets) {
    if (std::filesystem::exists(assets / "Item.wz"))
        items_ = std::make_unique<wz::WzArchive>(assets / "Item.wz", 95);
    if (std::filesystem::exists(assets / "String.wz"))
        strings_ = std::make_unique<wz::WzArchive>(assets / "String.wz", 95);
}

const ItemView* ItemCatalog::view(std::int32_t itemId) const {
    if (const auto found = cacheById_.find(itemId); found != cacheById_.end())
        return found->second ? &*found->second : nullptr;
    auto& result = cacheById_[itemId];
    if (!items_ || itemId <= 0) return nullptr;
    auto id = std::to_string(itemId);
    if (id.size() > 8) return nullptr;
    id.insert(0, 8 - id.size(), '0');
    const auto category = itemId / 1'000'000;
    const char* folder = category == 2 ? "Consume" : category == 3 ? "Ins" :
        category == 4 ? "Etc" : category == 5 ? "Cash" : nullptr;
    if (!folder) return nullptr;
    const auto imagePath = std::string(category == 3 ? "Install" : folder) + "/" + id.substr(0, 4) + ".img";
    if (!items_->root().image(imagePath)) return nullptr;
    const auto image = items_->loadImage(imagePath);
    const auto nodePath = id + "/info/icon";
    const auto* node = image.find(nodePath);
    const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
    if (!canvas) return nullptr;
    ItemView value;
    value.icon = cache_.load(imagePath + "/" + nodePath, *canvas);
    if (const auto* child = node->child("origin"))
        if (const auto* origin = std::get_if<wz::Vector2D>(&child->value))
            value.origin = {static_cast<float>(origin->x), static_cast<float>(origin->y)};
    if (strings_) try {
        auto found = stringImages_.find(folder);
        if (found == stringImages_.end())
            found = stringImages_.try_emplace(folder, strings_->loadImage(std::string(folder) + ".img")).first;
        if (const auto* entry = found->second.find(std::to_string(itemId))) {
            if (const auto* child = entry->child("name"))
                if (const auto* text = std::get_if<std::string>(&child->value)) value.name = *text;
            if (const auto* child = entry->child("desc"))
                if (const auto* text = std::get_if<std::string>(&child->value)) value.description = *text;
        }
    } catch (const std::exception&) {}
    result = std::move(value);
    return &*result;
}
}
