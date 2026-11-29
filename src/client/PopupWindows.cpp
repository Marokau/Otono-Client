#include "PopupWindows.hpp"

#include <algorithm>

namespace archive {
namespace {

void paint(const wz::WzTextureCache::Handle& texture, Rectangle at, Color tint = WHITE) {
    if (texture)
        DrawTexturePro(*texture, {0, 0, static_cast<float>(texture->width), static_cast<float>(texture->height)},
            at, {}, 0, tint);
}

const wz::Property& requireCanvas(const wz::WzImage& image, std::string_view path) {
    const auto* property = image.find(path);
    if (!property || !std::holds_alternative<wz::Canvas>(property->value))
        throw wz::Error("Missing window Canvas: " + std::string(path));
    return *property;
}

Vector2 anchor(const wz::Property& node) {
    if (const auto* child = node.child("origin"))
        if (const auto* vector = std::get_if<wz::Vector2D>(&child->value))
            return {static_cast<float>(vector->x), static_cast<float>(vector->y)};
    return {};
}

void line(Rectangle area, int row, const std::string& text, Color color = RAYWHITE) {
    DrawText(text.c_str(), static_cast<int>(area.x) + 15, static_cast<int>(area.y) + 38 + row * 22, 14, color);
}

}

Rectangle WzWindow::bounds() const {
    return frame ? Rectangle{position.x - origin.x, position.y - origin.y,
        static_cast<float>(frame->width), static_cast<float>(frame->height)} : Rectangle{};
}

Rectangle WzWindow::closeButton() const {
    const auto area = bounds();
    return {area.x + area.width - 19, area.y + 4, 12, 12};
}

void SlotGrid::draw(Rectangle window, const std::vector<InventoryStack>& items, std::size_t first,
                    const ItemCatalog* catalog) const {
    const auto pointer = GetMousePosition();
    const InventoryStack* hovering = nullptr;
    for (std::size_t i = 0; i < page; ++i) {
        const Rectangle at{window.x + 15 + static_cast<float>(i % 4) * 36,
            window.y + 42 + static_cast<float>(i / 4) * 34, 33, 29};
        const bool hover = CheckCollisionPointRec(pointer, at);
        if (slot_) DrawTexturePro(*slot_, {0, 0, static_cast<float>(slot_->width) / 2,
            static_cast<float>(slot_->height)}, at, {}, 0, hover ? WHITE : Color{108, 130, 157, 255});
        if (first + i >= items.size()) continue;
        const auto& stack = items[first + i];
        if (const auto* item = catalog ? catalog->view(stack.itemId) : nullptr; item && item->icon) {
            DrawTextureV(*item->icon,
                {at.x + (at.width - item->icon->width) / 2.0f,
                 at.y + (at.height - item->icon->height) / 2.0f}, WHITE);
        } else {
            const auto label = "#" + std::to_string(stack.itemId % 1000);
            DrawText(label.c_str(), static_cast<int>(at.x + 2), static_cast<int>(at.y + 4), 10, RAYWHITE);
        }
        if (stack.quantity > 1)
            DrawText(TextFormat("%i", stack.quantity), static_cast<int>(at.x + 18), static_cast<int>(at.y + 18), 10, GOLD);
        if (hover) hovering = &stack;
    }
    if (hovering) {
        if (const auto* item = catalog ? catalog->view(hovering->itemId) : nullptr; item && !item->name.empty()) {
            line(window, 10, item->name, GOLD);
            auto description = item->description;
            std::ranges::replace(description, '\n', ' ');
            if (description.size() > 42) description.resize(42);
            line(window, 11, description, RAYWHITE);
        } else line(window, 10, "Item " + std::to_string(hovering->itemId));
    }
    else if (items.empty()) line(window, 10, "No items", LIGHTGRAY);
    else if (items.size() > page) line(window, 10, "Scroll for more", LIGHTGRAY);
}

PopupWindows::PopupWindows(const std::filesystem::path& assets) : items_(assets) {
    const auto file = assets / "UI.wz";
    if (!std::filesystem::exists(file)) return;
    const wz::WzArchive archive(file, 95);
    const auto ui = archive.loadImage("UIWindow2.img");
    const auto basic = archive.loadImage("Basic.img");
    const auto status = archive.loadImage("StatusBar.img");
    constexpr std::array<const char*, count> paths{"Equip/character/backgrnd", "Item/backgrnd",
        "Stat/main/backgrnd", "Skill/main/backgrnd", "Quest/list/backgrnd"};
    for (std::size_t i = 0; i < count; ++i) {
        const auto& property = requireCanvas(ui, paths[i]);
        auto& window = windows_[i];
        window.origin = anchor(property);
        window.frame = cache_.load(paths[i], std::get<wz::Canvas>(property.value));
        const auto left = std::clamp(24.0f + 54.0f * static_cast<float>(i), 0.0f,
            std::max(0.0f, static_cast<float>(GetScreenWidth() - window.frame->width)));
        const auto top = std::clamp(100.0f + 22.0f * static_cast<float>(i), 0.0f,
            std::max(0.0f, static_cast<float>(GetScreenHeight() - window.frame->height)));
        window.position = {left + window.origin.x, top + window.origin.y};
    }
    constexpr std::array<const char*, 4> states{"normal", "mouseOver", "pressed", "disabled"};
    for (std::size_t i = 0; i < states.size(); ++i) {
        const auto path = std::string("BtClose/") + states[i] + "/0";
        const auto& property = requireCanvas(basic, path);
        close_[i] = cache_.load(path, std::get<wz::Canvas>(property.value));
        closeOrigins_[i] = anchor(property);
    }
    grid_.texture(cache_.load("StatusBar.img/base/box",
        std::get<wz::Canvas>(requireCanvas(status, "base/box").value)));
}

bool PopupWindows::ready() const {
    const auto valid = [](const auto& texture) { return texture && texture->id > 0 && texture->width > 0; };
    return grid_.ready() && std::all_of(close_.begin(), close_.end(), valid) &&
        std::all_of(windows_.begin(), windows_.end(), [&](const WzWindow& window) { return valid(window.frame); });
}

void PopupWindows::focus(Popup popup) {
    std::erase(order_, popup);
    order_.push_back(popup);
}
void PopupWindows::close(Popup popup) {
    std::erase(order_, popup);
    if (dragging_ == popup) dragging_.reset();
    if (closing_ == popup) closing_.reset();
}
void PopupWindows::toggle(Popup popup) {
    if (!ready()) return;
    if (std::find(order_.begin(), order_.end(), popup) == order_.end()) focus(popup);
    else close(popup);
}
bool PopupWindows::closeTop() {
    if (order_.empty()) return false;
    close(order_.back());
    return true;
}
#ifndef OTONO_PRODUCTION_CLIENT
void PopupWindows::refresh(const SaveGame& save, std::int64_t character, const StarterLook& look,
                           int weaponUpgrade, int skillLevel) {
    inventory_ = save.inventory(character);
    if (inventoryFrom_ >= inventory_.size()) inventoryFrom_ = 0;
    equipment_.clear();
    for (std::size_t i = 4; i < look.size(); ++i)
        if (look[i] > 0 && look[i] <= INT32_MAX) equipment_.push_back({static_cast<std::int32_t>(look[i]), 1});
    weaponUpgrade_ = std::max(0, weaponUpgrade);
    skillLevel_ = std::max(1, skillLevel);
    skills_.clear(); quests_.clear(); job_ = 0; mesos_ = 0; serverBacked_ = false;
}
#endif

void PopupWindows::refreshServer(const v95::FieldEntry& entry, const v95::ConfigState* config,
                                 const QuestCatalog* questCatalog) {
    inventory_.clear(); equipment_.clear(); serverInventory_.clear(); skills_.clear(); quests_.clear();
    job_ = entry.job; mesos_ = entry.mesos; serverBacked_ = true;
    for (const auto& item : entry.inventory) {
        InventoryStack stack{static_cast<std::int32_t>(item.itemId),
            std::max(1, static_cast<int>(item.quantity))};
        if (item.inventory == 0) equipment_.push_back(stack);
        else { inventory_.push_back(stack); serverInventory_.push_back(item); }
    }
    std::ranges::sort(inventory_, {}, &InventoryStack::itemId);
    std::ranges::sort(serverInventory_, {}, &v95::InventoryItemState::itemId);
    for (const auto& skill : entry.skills) {
        auto label = std::to_string(skill.skillId) + "  Lv. " + std::to_string(skill.level);
        const auto cooldown = std::ranges::find_if(entry.cooldowns,
            [&](const auto& value) { return value.skillId == skill.skillId; });
        if (cooldown != entry.cooldowns.end()) label += "  " + std::to_string(cooldown->seconds) + "s";
        skills_.push_back(std::move(label));
    }
    if (config) for (const auto& macro : config->macros)
        skills_.push_back("Macro: " + macro.name);
    for (const auto& quest : entry.quests) if (quest.state == 1) {
        auto label = questCatalog ? questCatalog->name(quest.questId) : std::string{};
        if (label.empty()) label = "Quest " + std::to_string(quest.questId);
        if (questCatalog) {
            const auto objective = questCatalog->objective(quest.questId, quest.state);
            if (!objective.empty()) label += " - " + objective;
        }
        quests_.push_back(std::move(label));
    }
    if (inventoryFrom_ >= inventory_.size()) inventoryFrom_ = 0;
    weaponUpgrade_ = 0;
    skillLevel_ = entry.skills.empty() ? 0 : static_cast<int>(entry.skills.front().level);
}

bool PopupWindows::pointer(Vector2 cursor, bool pressed, bool down, bool released, float wheel) {
    if (closing_) {
        if (released) {
            const auto popup = *closing_;
            closing_.reset();
            if (CheckCollisionPointRec(cursor, window(popup).closeButton())) close(popup);
        } else if (!down) closing_.reset();
        return true;
    }
    if (dragging_) {
        if (down) {
            auto& active = window(*dragging_);
            const auto area = active.bounds();
            const auto left = std::clamp(cursor.x - difference_.x, 0.0f,
                std::max(0.0f, static_cast<float>(GetScreenWidth()) - area.width));
            const auto top = std::clamp(cursor.y - difference_.y, 0.0f,
                std::max(0.0f, static_cast<float>(GetScreenHeight()) - area.height));
            active.position = {left + active.origin.x, top + active.origin.y};
        } else dragging_.reset();
        return true;
    }
    const auto found = std::find_if(order_.rbegin(), order_.rend(), [&](Popup popup) {
        return CheckCollisionPointRec(cursor, window(popup).bounds());
    });
    if (found == order_.rend()) return false;
    const auto popup = *found;
    if (popup == Popup::inventory) {
        if (wheel < 0 && inventoryFrom_ + SlotGrid::page < inventory_.size()) inventoryFrom_ += 4;
        if (wheel > 0 && inventoryFrom_ >= 4) inventoryFrom_ -= 4;
        if (pressed) {
            const auto area = window(Popup::inventory).bounds();
            const auto column = static_cast<int>((cursor.x - area.x - 15) / 36);
            const auto row = static_cast<int>((cursor.y - area.y - 42) / 34);
            if (column >= 0 && column < 4 && row >= 0 && row < 6) {
                const auto index = inventoryFrom_ + static_cast<std::size_t>(row * 4 + column);
                const auto now = GetTime();
                if (index < serverInventory_.size() && lastInventoryClick_ == index &&
                    now - lastInventoryClickAt_ <= 0.45 && serverInventory_[index].inventory == 2)
                    itemUse_ = serverInventory_[index];
                lastInventoryClick_ = index;
                lastInventoryClickAt_ = now;
            }
        }
    }
    if (pressed) {
        focus(popup);
        const auto area = window(popup).bounds();
        if (CheckCollisionPointRec(cursor, window(popup).closeButton())) closing_ = popup;
        else if (cursor.y < area.y + 27) {
            dragging_ = popup;
            difference_ = {cursor.x - area.x, cursor.y - area.y};
        }
    }
    return true;
}

std::optional<v95::InventoryItemState> PopupWindows::takeItemUse() {
    auto result = itemUse_;
    itemUse_.reset();
    return result;
}

void PopupWindows::draw(const PlayerVitals& stats, const std::string& character) const {
    for (const auto popup : order_) {
        const auto& active = window(popup);
        const auto area = active.bounds();
        paint(active.frame, area);
        const auto button = active.closeButton();
        const auto index = closing_ == popup ? 2u : CheckCollisionPointRec(GetMousePosition(), button) ? 1u : 0u;
        const Vector2 closeAnchor{button.x + closeOrigins_[index].x, button.y + closeOrigins_[index].y};
        paint(close_[index], {closeAnchor.x - closeOrigins_[index].x,
            closeAnchor.y - closeOrigins_[index].y, button.width, button.height});
        BeginScissorMode(static_cast<int>(area.x), static_cast<int>(area.y),
            static_cast<int>(area.width), static_cast<int>(area.height));
        switch (popup) {
        case Popup::equipment:
            grid_.draw(area, equipment_, 0, &items_);
            line(area, 10, serverBacked_ ? "Equipped " + std::to_string(equipment_.size()) + " items" :
                "Weapon upgrade +" + std::to_string(weaponUpgrade_), GOLD);
            break;
        case Popup::inventory: grid_.draw(area, inventory_, inventoryFrom_, &items_); break;
        case Popup::stats:
            line(area, 0, character, GOLD);
            line(area, 1, "Level " + std::to_string(stats.level));
            line(area, 2, "HP " + std::to_string(stats.hp) + " / " + std::to_string(stats.maxHp));
            line(area, 3, "MP " + std::to_string(stats.mp) + " / " + std::to_string(stats.maxMp));
            line(area, 4, serverBacked_ ? "EXP " + std::to_string(stats.experience) :
                "EXP " + std::to_string(stats.experience) + " / " + std::to_string(stats.nextLevel));
            if (serverBacked_) {
                line(area, 5, "Job " + std::to_string(job_));
                line(area, 6, "Mesos " + std::to_string(mesos_));
            }
            break;
        case Popup::skills:
            if (!serverBacked_) line(area, 0, "Combat Skill Lv. " + std::to_string(skillLevel_), GOLD);
            else {
                if (skills_.empty()) line(area, 0, "No learned skills", LIGHTGRAY);
                for (std::size_t i = 0; i < skills_.size() && i < 8; ++i)
                    line(area, static_cast<int>(i), skills_[i], i == 0 ? GOLD : RAYWHITE);
            }
            break;
        case Popup::questLog:
            if (quests_.empty()) line(area, 0, "No active quests", LIGHTGRAY);
            for (std::size_t i = 0; i < quests_.size() && i < 8; ++i)
                line(area, static_cast<int>(i), quests_[i], i == 0 ? GOLD : RAYWHITE);
            break;
        case Popup::count: break;
        }
        EndScissorMode();
    }
}

void PopupWindows::verify() {
    if (!ready()) throw wz::Error("Missing popup textures");
    for (std::size_t i = 0; i < count; ++i) toggle(static_cast<Popup>(i));
    for (const auto popup : order_) {
        const auto area = window(popup).bounds();
        if (area.x < 0 || area.y < 0 || area.x + area.width > GetScreenWidth() ||
            area.y + area.height > GetScreenHeight())
            throw wz::Error("Popup initial position is outside the gameplay viewport");
    }
    const auto start = window(Popup::equipment).bounds();
    pointer({start.x + 12, start.y + 9}, true, true, false);
    pointer({start.x + 84, start.y + 40}, false, true, false);
    pointer({start.x + 84, start.y + 40}, false, false, true);
    if (order_.size() != count || order_.back() != Popup::equipment ||
        window(Popup::equipment).bounds().x != start.x + 72)
        throw wz::Error("Popup drag or focus verification failed");
    const auto button = window(Popup::equipment).closeButton();
    pointer({button.x + 5, button.y + 5}, true, true, false);
    pointer({button.x + 5, button.y + 5}, false, false, true);
    if (order_.size() != count - 1 ||
        std::find(order_.begin(), order_.end(), Popup::equipment) != order_.end())
        throw wz::Error("Popup close verification failed");
    window(Popup::equipment).position = {start.x + window(Popup::equipment).origin.x,
        start.y + window(Popup::equipment).origin.y};
    toggle(Popup::equipment);
    for (std::size_t i = 0; i < count; ++i) {
        const auto popup = static_cast<Popup>(i);
        toggle(popup);
        if (std::find(order_.begin(), order_.end(), popup) != order_.end())
            throw wz::Error("Popup toggle did not close a window");
        toggle(popup);
        if (order_.empty() || order_.back() != popup)
            throw wz::Error("Popup toggle did not reopen and focus a window");
    }
    const auto top = order_.back();
    const auto beforeEscapeClose = order_.size();
    if (!closeTop() || order_.size() + 1 != beforeEscapeClose ||
        std::find(order_.begin(), order_.end(), top) != order_.end())
        throw wz::Error("Top popup did not close independently");
    toggle(top);
    if (inventory_.size() > SlotGrid::page) {
        focus(Popup::inventory);
        const auto area = window(Popup::inventory).bounds();
        pointer({area.x + area.width / 2, area.y + area.height / 2}, false, false, false, -1);
        if (inventoryFrom_ != 4) throw wz::Error("Inventory did not scroll to the next row");
        pointer({area.x + area.width / 2, area.y + area.height / 2}, false, false, false, 1);
        if (inventoryFrom_ != 0) throw wz::Error("Inventory did not scroll back to the first row");
    }
}
}
