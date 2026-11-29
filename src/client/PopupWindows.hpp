#pragma once
#include "SaveGame.hpp"
#include "ItemCatalog.hpp"
#include "net/V95FieldDecode.hpp"
#include "quest/QuestCatalog.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {

enum class Popup : std::size_t { equipment, inventory, stats, skills, questLog, count };

struct WzWindow {
    wz::WzTextureCache::Handle frame;
    Vector2 position{}, origin{};
    Rectangle bounds() const;
    Rectangle closeButton() const;
};

class SlotGrid {
public:
    void texture(wz::WzTextureCache::Handle texture) { slot_ = std::move(texture); }
    bool ready() const { return slot_ && slot_->id > 0 && slot_->width > 0; }
    void draw(Rectangle window, const std::vector<InventoryStack>& items, std::size_t first,
              const ItemCatalog* catalog = nullptr) const;
    static constexpr std::size_t page = 24;
private:
    wz::WzTextureCache::Handle slot_;
};

class PopupWindows {
public:
    explicit PopupWindows(const std::filesystem::path& assets);
    bool ready() const;
    void toggle(Popup popup);
    void refresh(const SaveGame& save, std::int64_t character, const StarterLook& look,
                 int weaponUpgrade = 0, int skillLevel = 1);
    void refreshServer(const v95::FieldEntry& entry, const v95::ConfigState* config = nullptr,
                       const QuestCatalog* quests = nullptr);
    bool pointer(Vector2 position, bool pressed, bool down, bool released, float wheel = 0);
    bool closeTop();
    std::optional<v95::InventoryItemState> takeItemUse();
    void draw(const PlayerVitals& stats, const std::string& character) const;
    void verify();
private:
    static constexpr auto count = static_cast<std::size_t>(Popup::count);
    void focus(Popup popup);
    void close(Popup popup);
    WzWindow& window(Popup popup) { return windows_[static_cast<std::size_t>(popup)]; }
    const WzWindow& window(Popup popup) const { return windows_[static_cast<std::size_t>(popup)]; }
    wz::WzTextureCache cache_;
    std::array<WzWindow, count> windows_;
    std::array<wz::WzTextureCache::Handle, 4> close_;
    std::array<Vector2, 4> closeOrigins_{};
    std::vector<Popup> order_;
    std::optional<Popup> dragging_, closing_;
    Vector2 difference_{};
    std::size_t inventoryFrom_{};
    SlotGrid grid_;
    ItemCatalog items_;
    std::vector<InventoryStack> equipment_, inventory_;
    std::vector<v95::InventoryItemState> serverInventory_;
    std::vector<std::string> skills_, quests_;
    std::uint16_t job_{};
    std::uint32_t mesos_{};
    bool serverBacked_{};
    int weaponUpgrade_{}, skillLevel_{1};
    std::optional<v95::InventoryItemState> itemUse_;
    std::optional<std::size_t> lastInventoryClick_;
    double lastInventoryClickAt_{};
};
}
