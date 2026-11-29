#pragma once

#include "physics/Field.hpp"
#include "StarterCatalog.hpp"

#include <filesystem>
#include <memory>
#include <optional>

struct sqlite3;

namespace archive {

struct InventoryStack {
    std::int32_t itemId;
    std::int32_t quantity;
    bool operator==(const InventoryStack&) const = default;
};

struct SavedLocation { std::string image; Point position; };
struct CharacterProgress { PlayerVitals vitals; std::int32_t weaponUpgrade{}; std::int32_t skillLevel{1}; bool operator==(const CharacterProgress&) const = default; };

inline constexpr std::array<std::string_view, 6> characterFamilies{
    "Wayfinder", "Vanguard", "Night Scout", "Dawn Guard", "Frostwarden", "Starcaller"
};

struct SavedCharacter {
    std::int64_t id;
    std::string name;
    StarterLook look;
    std::size_t family{};
    std::optional<PlayerVitals> startingVitals{};
};

struct KeyBinding {
    std::int32_t key, kind, value;
    bool operator==(const KeyBinding&) const = default;
};

class SaveGame {
public:
    explicit SaveGame(const std::filesystem::path& database);
    std::int64_t localProfile();
    bool accountExists(std::string_view name) const;
    bool registerAccount(std::string_view name, std::string_view password);
    std::optional<std::int64_t> authenticate(std::string_view name, std::string_view password) const;
    std::string savedLogin() const;
    void saveLogin(std::string_view name);
    std::optional<double> serverSetting(std::string_view name) const;
    void storeServerSetting(std::string_view name, double value);
    std::vector<SavedCharacter> characters(std::int64_t profile, std::int32_t worldId = 0) const;
    bool createCharacter(std::int64_t profile, std::string_view name, const StarterLook& look, std::int32_t worldId = 0,
                         std::size_t family = 0, std::optional<PlayerVitals> startingVitals = std::nullopt);
    bool verifyPic(std::int64_t profile, std::string_view pic) const;
    bool deleteCharacter(std::int64_t profile, std::int64_t character, std::string_view pic);
    std::optional<SavedLocation> location(std::int64_t character) const;
    void storeLocation(std::int64_t character, std::string_view image, Point position);
    std::optional<Point> load(std::string_view field) const;
    void store(std::string_view field, Point position);
    std::vector<KeyBinding> keyBindings(std::int64_t character) const;
    void storeKeyBindings(std::int64_t character, const std::vector<KeyBinding>& bindings);
    std::vector<KeyBinding> clientKeyBindings(std::string_view scope) const;
    void storeClientKeyBindings(std::string_view scope, const std::vector<KeyBinding>& bindings);
    std::vector<InventoryStack> inventory(std::int64_t character) const;
    bool addItems(std::int64_t character, std::int32_t itemId, std::int32_t quantity);
    bool removeItems(std::int64_t character, std::int32_t itemId, std::int32_t quantity);
    std::int32_t questState(std::int64_t character, std::int32_t quest) const;
    void setQuestState(std::int64_t character, std::int32_t quest, std::int32_t state);
    bool completeQuest(std::int64_t character, std::int32_t quest, std::int32_t rewardItem,
                       std::int32_t rewardQuantity);
    std::optional<CharacterProgress> progress(std::int64_t character) const;
    void storeProgress(std::int64_t character, const CharacterProgress& progress);
    void storeMobDrop(std::string_view species, std::int32_t item, std::int32_t chancePerMillion);
    std::optional<std::int32_t> mobDrop(std::string_view species, std::uint32_t roll) const;
private:
    struct Close { void operator()(sqlite3* connection) const; };
    std::unique_ptr<sqlite3, Close> connection_;
};

}
