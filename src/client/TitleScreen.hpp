#pragma once

#include "MapRenderer.hpp"

#include <array>
#include <memory>
#include <optional>

namespace archive {

class TitleScreen {
public:
    TitleScreen(const std::filesystem::path& assets, const wz::WzArchive& maps);
    void draw(double seconds) const;
    bool ready() const;
    std::string_view music() const { return music_; }
    struct Form {
        std::string id, password, feedback;
        bool remember{}, passwordFocus{};
    };
    static constexpr Rectangle idBox{291, 280, 160, 24};
    static constexpr Rectangle passwordBox{291, 306, 160, 23};
    static constexpr Rectangle loginBox{458, 280, 50, 50};
    static constexpr Rectangle rememberBox{291, 331, 72, 20};
    static constexpr Rectangle joinBox{291, 350, 69, 30};
    static constexpr Rectangle exitBox{435, 350, 69, 30};
    static constexpr Rectangle okBox{375, 498, 50, 23};
    static std::optional<std::size_t> hoverTarget(Vector2 pointer, const Form& form);
    static bool cursorHover(Vector2 pointer, const Form& form);
    void drawForm(const Form& form) const;
private:
    struct Sprite {
        wz::WzTextureCache::Handle texture;
        Vector2 origin{};
        Rectangle at(Vector2 anchor) const;
        void draw(Vector2 anchor, Color tint = WHITE) const;
    };
    const std::array<std::string_view, 4> states_{"normal", "mouseOver", "pressed", "disabled"};
    wz::WzTextureCache cache_;
    std::unique_ptr<MapRenderer> map_;
    Sprite frame_, signboard_, idField_, passwordField_, feedbackPanel_;
    std::array<Sprite, 4> login_, join_, ok_, remember_, findId_, findPassword_, website_, exit_;
    std::array<Sprite, 2> check_;
    std::string music_;
};

}
