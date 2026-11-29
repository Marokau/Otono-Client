#pragma once

#include "MapRenderer.hpp"
#include <memory>
#include <optional>

namespace archive {

class WorldSelect {
public:
    explicit WorldSelect(const std::filesystem::path& assets, const wz::WzArchive& maps);
    void reset();
    void verifyPointerNavigation();
    void draw(Vector2 pointer = {-1, -1}, bool pressed = false, Vector2 pressedAt = {-1, -1}) const;
    struct ClickResult {
        bool confirm{};
        bool selectedChannel{};
        bool touchedWorld{};
    };
    ClickResult click(Vector2 pointer, Vector2 pressedAt, double seconds);
    bool cursorHover(Vector2 pointer) const;
    bool backClicked(Vector2 pointer, Vector2 pressedAt) const;
    bool advance() const;
    static constexpr std::int32_t localWorldId = 0;
    void prepareChannelCapture();
    Vector2 channelCapturePointer(std::size_t index) const;
    void move(int delta);
    bool ready() const;
    void drawBackdrop(Rectangle area, Vector2 target, float worldHeight, bool scrollHorizontal = false,
                      std::optional<double> animationTime = std::nullopt, const Texture2D* shade = nullptr) const;
    std::optional<std::size_t> channel() const { return channel_; }
private:
    struct Sprite {
        wz::WzTextureCache::Handle texture;
        Vector2 origin{};
        Rectangle bounds(Vector2 anchor) const;
        Rectangle screenBounds(Vector2 anchor, Vector2 pivot) const;
        void draw(Vector2 anchor, Vector2 pivot, Color tint = WHITE) const;
    };
    wz::WzTextureCache cache_;
    std::array<std::array<Sprite, 2>, 16> placeholders_;
    Rectangle placeholderBounds(std::size_t id, std::size_t state = 0) const;
    std::array<Sprite, 4> joinButton_, backButton_, viewAllButton_;
    std::vector<Sprite> channels_;
    std::size_t activeChannels_{};
    std::optional<std::size_t> lastChannelClick_;
    double lastChannelClickTime_{};
    std::optional<double> lastWorldClick_;
    struct MarkerFrame { Sprite sprite; int endMs; };
    std::vector<MarkerFrame> markerFrames_;
    double channelSelectedAt_{};
    double worldOpenedAt_{};
    Sprite detail_, worldLabel_, frame_, step_, emptyWorld_, focusedWorld_;
    std::unique_ptr<MapRenderer> backdrop_;
    bool world_{};
    std::optional<std::size_t> channel_;
};

}
