#include "TitleScreen.hpp"
#include "EntryViewport.hpp"

#include <algorithm>

namespace archive {
namespace {

constexpr Rectangle artwork{0, 0, 800, 600};

}

TitleScreen::TitleScreen(const std::filesystem::path& assets, const wz::WzArchive& maps) {
    const auto file = assets / "UI.wz";
    const wz::WzArchive ui(file, 95);
    const auto login = ui.loadImage("Login.img");
    const auto load = [&](const std::string& path) {
        const auto* node = login.find(path);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) throw wz::Error("Missing title Canvas: " + path);
        Sprite sprite{cache_.load(path, *canvas)};
        if (const auto* origin = node->child("origin"))
            if (const auto* point = std::get_if<wz::Vector2D>(&origin->value))
                sprite.origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
        return sprite;
    };
    feedbackPanel_ = load("Notice/backgrnd/0");
    signboard_ = load("Title/signboard");
    idField_ = load("Title/ID");
    passwordField_ = load("Title/PW");
    for (std::size_t i = 0; i < states_.size(); ++i) {
        remember_[i] = load("Title/BtLoginIDSave/" + std::string(states_[i]) + "/0");
        findId_[i] = load("Title/BtLoginIDLost/" + std::string(states_[i]) + "/0");
        findPassword_[i] = load("Title/BtPasswdLost/" + std::string(states_[i]) + "/0");
        login_[i] = load("Title/BtLogin/" + std::string(states_[i]) + "/0");
        website_[i] = load("Title/BtHomePage/" + std::string(states_[i]) + "/0");
        exit_[i] = load("Title/BtQuit/" + std::string(states_[i]) + "/0");
        join_[i] = load("Title/BtNew/" + std::string(states_[i]) + "/0");
        ok_[i] = load("Notice/BtYes/" + std::string(states_[i]) + "/0");
    }
    for (std::size_t i = 0; i < check_.size(); ++i)
        check_[i] = load("Title/check/" + std::to_string(i));
    frame_ = load("Common/frame");
    const auto scene = ui.loadImage("MapLogin.img");
    if (const auto* bgm = scene.find("info/bgm"))
        if (const auto* name = std::get_if<std::string>(&bgm->value)) music_ = *name;
    map_ = std::make_unique<MapRenderer>(maps, scene);
}

Rectangle TitleScreen::Sprite::at(Vector2 anchor) const {
    return texture ? Rectangle{anchor.x - origin.x, anchor.y - origin.y,
        static_cast<float>(texture->width), static_cast<float>(texture->height)} : Rectangle{};
}

void TitleScreen::Sprite::draw(Vector2 anchor, Color tint) const {
    if (texture) {
        const auto layout = EntryViewport::current();
        layout.drawAsset(*texture, layout.asset(at({}), anchor), tint);
    }
}

bool TitleScreen::ready() const {
    const auto valid = [](const Sprite& widget) {
        return widget.texture && widget.texture->id && widget.texture->width > 0 && widget.texture->height > 0;
    };
    return map_ && map_->size() && valid(signboard_) && valid(idField_) && valid(passwordField_) &&
        valid(feedbackPanel_) && valid(frame_) && std::ranges::all_of(login_, valid) &&
        std::ranges::all_of(join_, valid) && std::ranges::all_of(ok_, valid) && std::ranges::all_of(check_, valid) && std::ranges::all_of(remember_, valid) &&
        std::ranges::all_of(findId_, valid) && std::ranges::all_of(findPassword_, valid) &&
        std::ranges::all_of(website_, valid) && std::ranges::all_of(exit_, valid);
}

void TitleScreen::draw(double seconds) const {
    ClearBackground({16, 25, 36, 255});
    const auto layout = EntryViewport::current();
    const auto art = layout.screen(artwork);
    if (map_ && art.width >= 1 && art.height >= 1) {
        BeginScissorMode(static_cast<int>(art.x), static_cast<int>(art.y),
            static_cast<int>(art.width), static_cast<int>(art.height));
        const Camera2D camera{{art.x + art.width / 2, art.y + art.height / 2},
            {28, -8}, 0,
            layout.scale};
        BeginMode2D(camera);
        map_->draw(camera, seconds);
        map_->draw(camera, seconds, true);
        EndMode2D();
        EndScissorMode();
    }

    frame_.draw(frame_.origin);
    layout.text("v0.1.0", 682, 10, 10, DARKBROWN);
    signboard_.draw({277 + signboard_.origin.x, 266 + signboard_.origin.y});
}

std::optional<std::size_t> TitleScreen::hoverTarget(Vector2 pointer, const Form& form) {
    const auto point = EntryViewport::current().logical(pointer);
    constexpr std::array controls{loginBox, rememberBox, joinBox, exitBox,
        Rectangle{363, 350, 69, 30}, Rectangle{376, 331, 52, 19}, Rectangle{449, 331, 52, 19}, okBox};
    const auto over = [point](Rectangle box) { return CheckCollisionPointRec(point, box); };
    const auto first = form.feedback.empty() ? controls.begin() : controls.end() - 1;
    const auto last = form.feedback.empty() ? controls.end() - 1 : controls.end();
    const auto target = std::find_if(first, last, over);
    if (target == last) return std::nullopt;
    return static_cast<std::size_t>(target - controls.begin());
}

bool TitleScreen::cursorHover(Vector2 pointer, const Form& form) {
    return hoverTarget(pointer, form).has_value();
}

void TitleScreen::drawForm(const Form& form) const {
    const auto layout = EntryViewport::current();
    const auto button = [&](const auto& frames, Rectangle box, bool enabled) {
        const bool hover = CheckCollisionPointRec(GetMousePosition(), layout.screen(box));
        const auto& base = frames[0];
        const auto& sprite = frames[!enabled ? 3 : hover ? (IsMouseButtonDown(MOUSE_BUTTON_LEFT) ? 2 : 1) : 0];
        sprite.draw({box.x + base.origin.x, box.y + base.origin.y});
    };
    button(login_, loginBox, true);
    const bool menuEnabled = form.feedback.empty();
    button(join_, joinBox, menuEnabled);
    button(website_, {363, 350, 69, 30}, menuEnabled);
    button(exit_, exitBox, menuEnabled);
    const auto& check = check_[form.remember];
    check.draw({rememberBox.x + check.origin.x, rememberBox.y + 3 + check.origin.y});
    button(remember_, {304, 331, 52, 19}, true);
    button(findId_, {376, 331, 52, 19}, true);
    button(findPassword_, {449, 331, 52, 19}, true);
    const auto font = GetFontDefault();
    const auto fontSize = static_cast<float>(font.baseSize);
    constexpr float spacing = 1;
    constexpr Color formInk{55, 35, 24, 255};
    const auto drawText = [&](const char* text, Vector2 anchor) {
        const auto position = layout.point(anchor);
        DrawTextEx(font, text, {std::round(position.x), std::round(position.y)}, fontSize, spacing, formInk);
    };
    const auto field = [&](Rectangle box, const std::string& value, bool focused) {
        if (!value.empty()) {
            const auto bounds = layout.screen(box);
            BeginScissorMode(static_cast<int>(bounds.x), static_cast<int>(bounds.y),
                static_cast<int>(bounds.width), static_cast<int>(bounds.height));
            drawText(value.c_str(), {box.x + 4, box.y + (box.height - fontSize / layout.scale) / 2});
            EndScissorMode();
        }
        if (focused && value.empty()) {
            const auto caret = layout.point({box.x + 2, box.y + 5});
            DrawLineV(caret, {caret.x, caret.y + 13 * layout.scale}, DARKBROWN);
        }
    };
    if (form.id.empty())
        idField_.draw({idBox.x + idField_.origin.x, idBox.y + idField_.origin.y});
    if (form.password.empty())
        passwordField_.draw({passwordBox.x + passwordField_.origin.x, passwordBox.y + passwordField_.origin.y});
    field(idBox, form.id, !form.passwordFocus);
    field(passwordBox, std::string(form.password.size(), '*'), form.passwordFocus);
    if (form.feedback.empty()) return;

    feedbackPanel_.draw({275 + feedbackPanel_.origin.x, 401 + feedbackPanel_.origin.y});
    button(ok_, okBox, true);
    std::string_view remaining = form.feedback;
    int y = 429;
    while (!remaining.empty()) {
        auto end = remaining.size();
        while (end > 0 && MeasureTextEx(font, std::string(remaining.substr(0, end)).c_str(), fontSize, spacing).x > 208 * layout.scale) {
            const auto space = remaining.rfind(' ', end - 1);
            end = space == remaining.npos ? end - 1 : space;
        }
        end = std::max(std::size_t{1}, end);
        drawText(std::string(remaining.substr(0, end)).c_str(), {295, static_cast<float>(y)});
        remaining.remove_prefix(end);
        while (remaining.starts_with(' ')) remaining.remove_prefix(1);
        y += 18;
    }
}

}
