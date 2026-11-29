#pragma once
#include "SaveGame.hpp"
#include "net/InMemoryTransport.hpp"
#include "wz/WzTextureCache.hpp"
#include <span>

namespace archive {
class FieldOverlays {
public:
    explicit FieldOverlays(const std::filesystem::path& assets, SaveGame* save = nullptr);
    void loadMap(const wz::WzArchive& maps, std::string_view image);
    bool ready() const;
    bool mapReady() const { return image_ && image_->id > 0 && image_->width > 0; }
    bool contains(Vector2 cursor) const;
    bool pointer(Vector2 cursor, bool pressed);
    void draw(const Field& field, Point player, std::span<const MobSnapshot> mobs,
              std::span<const std::string> objectives = {},
              const std::vector<FieldActor>* authoritativeNpcs = nullptr) const;
    bool minimap = true, quest = false;
private:
    enum class MapMode { normal, simple, minimized };
    struct Marker {
        wz::WzTextureCache::Handle texture;
        Vector2 origin{};
    };
    struct Button {
        std::array<wz::WzTextureCache::Handle, 4> texture;
        std::array<Vector2, 4> origin{};
    };
    Rectangle mapPanel() const;
    Rectangle questPanel() const;
    wz::WzTextureCache cache_;
    std::array<wz::WzTextureCache::Handle, 9> frame_;
    std::array<wz::WzTextureCache::Handle, 9> simpleFrame_;
    std::array<wz::WzTextureCache::Handle, 3> minimizedFrame_;
    std::array<wz::WzTextureCache::Handle, 3> questFrame_;
    Button simpleMode_, normalMode_, minimize_, maximize_;
    Marker player_, npc_, portal_;
    wz::WzTextureCache::Handle image_, mapMark_, footholdLine_, ropeLine_;
    SaveGame* save_{};
    std::optional<wz::WzImage> mapStrings_;
    MapMode mode_{MapMode::normal};
    std::string streetName_, mapName_, mapId_;
    double centerX_{}, centerY_{}, worldWidth_{}, worldHeight_{};
};
}
