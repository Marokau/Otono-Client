#pragma once
#include "SaveGame.hpp"
#include "wz/WzTextureCache.hpp"

namespace archive {

enum class Action { left = 1, right, up, down, jump, reset, portal, save, inventory, inspect, bindings, minimap, questHelper, equipment, stats, skills, questLog, attack, combatSkill, pickup };

class KeyConfig {
public:
    explicit KeyConfig(const std::filesystem::path& assets);
    KeyConfig(const std::filesystem::path& assets, SaveGame& save, std::int64_t character);
    KeyConfig(const std::filesystem::path& assets, SaveGame& save, std::string scope);
    bool ready() const;
    bool down(Action action) const;
    bool pressed(Action action) const;
    std::string keyName(Action action) const;
    void activate();
    void update();
    void draw() const;
    bool open() const { return open_; }
private:
    struct Widget {
        wz::WzTextureCache::Handle texture;
        Vector2 origin{};
    };
    using Button = std::array<Widget, 4>;
    static std::vector<KeyBinding> defaults();
    int keyFor(Action action) const;
    void assign(int key);
    void close(bool commit);
    SaveGame* save_{};
    std::int64_t character_;
    std::string scope_;
    std::vector<KeyBinding> bindings_, draft_;
    wz::WzTextureCache cache_;
    Widget board_;
    Button apply_, cancel_, reset_;
    bool open_{}, waiting_{};
    std::size_t selected_{};
    int kind_{};
    std::string id_, feedback_;
};

}
