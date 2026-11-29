#include "StatusHud.hpp"

#include <algorithm>

namespace archive {
namespace {

Rectangle source(const Texture2D& texture) {
    return {0, 0, static_cast<float>(texture.width), static_cast<float>(texture.height)};
}

void paint(const wz::WzTextureCache::Handle& texture, Rectangle at, Color tint) {
    if (texture) DrawTexturePro(*texture, source(*texture), at, {}, 0, tint);
}

}

StatusHud::StatusHud(const std::filesystem::path& file) {
    if (!std::filesystem::exists(file)) return;
    const wz::WzArchive archive(file, 95);
    const auto status = archive.loadImage("StatusBar2.img");
    const auto basic = archive.loadImage("Basic.img");
    const auto load = [&](const std::string& path) {
        const auto* property = status.find(path);
        const auto* canvas = property ? std::get_if<wz::Canvas>(&property->value) : nullptr;
        if (!canvas) throw wz::Error("Missing status Canvas: " + path);
        return cache_.load(path, *canvas);
    };
    background_ = load("mainBar/backgrnd");
    levelBackground_ = load("mainBar/lvBacktrnd");
    levelCover_ = load("mainBar/lvCover");
    gaugeBackground_ = load("mainBar/gaugeBackgrd");
    gaugeCover_ = load("mainBar/gaugeCover");
    const auto* panel = basic.find("Notice/backgrnd");
    if (const auto* canvas = panel ? std::get_if<wz::Canvas>(&panel->value) : nullptr)
        panel_ = cache_.load("Basic.img/Notice/backgrnd", *canvas);
    quickslot_ = load("mainBar/quickSlot/quickSlot");
    constexpr std::array buttonNames{"BtCharacter", "BtStat", "BtQuest", "BtInven", "BtEquip", "BtSkill",
        "BtKeysetting", "BtCashShop", "BtMTS", "BtMenu", "BtSystem", "BtChannel"};
    for (std::size_t i = 0; i < buttons_.size(); ++i)
        buttons_[i] = load("mainBar/" + std::string(buttonNames[i]) + "/normal/0");
    constexpr std::array gaugeNames{"hp", "mp", "exp"};
    for (std::size_t meter = 0; meter < gauges_.size(); ++meter)
        for (std::size_t part = 0; part < gauges_[meter].size(); ++part)
            gauges_[meter][part] = load("mainBar/gauge/" + std::string(gaugeNames[meter]) + "/" + std::to_string(part));
    for (std::size_t i = 0; i < digits_.size(); ++i)
        digits_[i] = load("mainBar/lvNumber/" + std::to_string(i));
    for (std::size_t i = 0; i < 10; ++i)
        gaugeDigits_[i] = load("mainBar/gauge/number/" + std::to_string(i));
    gaugeDigits_[10] = load("mainBar/gauge/number/\\");
    gaugeDigits_[11] = load("mainBar/gauge/number/%");
    const auto* gaugeNumbers = status.find("mainBar/gauge/number");
    const auto* decimal = gaugeNumbers ? gaugeNumbers->child(".") : nullptr;
    const auto* decimalCanvas = decimal ? std::get_if<wz::Canvas>(&decimal->value) : nullptr;
    if (!decimalCanvas) throw wz::Error("Missing status Canvas: mainBar/gauge/number/.");
    gaugeDigits_[12] = cache_.load("mainBar/gauge/number/decimal", *decimalCanvas);
}

void StatusHud::drawPanel(Rectangle bounds) const {
    paint(panel_, bounds, {72, 89, 113, 255});
}

bool StatusHud::ready() const {
    const auto valid = [](const auto& texture) { return texture && texture->id > 0 && texture->width > 0; };
    return valid(background_) && valid(levelBackground_) && valid(levelCover_) && valid(gaugeBackground_) &&
        valid(gaugeCover_) && valid(quickslot_) &&
        std::all_of(buttons_.begin(), buttons_.end(), valid) &&
        std::all_of(gauges_.begin(), gauges_.end(), [&](const auto& meter) {
            return std::all_of(meter.begin(), meter.end(), valid);
        }) && std::all_of(digits_.begin(), digits_.end(), valid) &&
        std::all_of(gaugeDigits_.begin(), gaugeDigits_.end(), valid);
}

bool StatusHud::contains(Vector2 position) const {
    const auto y = static_cast<float>(GetScreenHeight()) - 85;
    return CheckCollisionPointRec(position, {0, y, std::min(1024.0f,
        static_cast<float>(GetScreenWidth())), 85});
}

std::optional<HudAction> StatusHud::pointer(Vector2 position, bool pressed) const {
    if (!pressed) return std::nullopt;
    const auto y = static_cast<float>(GetScreenHeight()) - 85;
    constexpr std::array<Vector2, 7> locations{{
        {570, 35}, {607, 35}, {644, 35}, {681, 35}, {718, 35}, {755, 35}, {805, 35},
    }};
    constexpr std::array actions{HudAction::character, HudAction::stats, HudAction::quest,
        HudAction::inventory, HudAction::equipment, HudAction::skills, HudAction::keySetting};
    for (std::size_t i = 0; i < locations.size(); ++i) {
        const auto& button = buttons_[i];
        if (button && CheckCollisionPointRec(position, {locations[i].x, y + locations[i].y,
            static_cast<float>(button->width), static_cast<float>(button->height)}))
            return actions[i];
    }
    return std::nullopt;
}

void StatusHud::draw(const PlayerVitals& stats, std::string_view name, std::string_view job) const {
    const auto width = static_cast<float>(GetScreenWidth());
    const auto y = static_cast<float>(GetScreenHeight()) - 85;
    const auto visibleWidth = std::min(width, 1024.0f);
    constexpr Color paper{225, 235, 246, 255};

    // StatusBar2 is a native 1024x85 assembly.  The v95 client keeps it at
    // native size at wider resolutions instead of stretching it across the
    // entire field; narrow windows simply clip the right-hand controls.
    BeginScissorMode(0, static_cast<int>(y), static_cast<int>(visibleWidth), 85);
    paint(background_, {0, y, 1024, 85}, WHITE);
    paint(levelBackground_, {3, y + 53, 222, 32}, WHITE);
    paint(gaugeBackground_, {224, y + 54, 336, 31}, WHITE);
    paint(quickslot_, {879, y - 8, 145, 93}, WHITE);

    constexpr std::array<Vector2, 12> buttonPositions{{
        {570, 35}, {607, 35}, {644, 35}, {681, 35}, {718, 35}, {755, 35},
        {805, 35}, {570, 50}, {626, 50}, {682, 50}, {738, 50}, {805, 50},
    }};
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        const auto& button = buttons_[i];
        paint(button, {buttonPositions[i].x, y + buttonPositions[i].y,
            static_cast<float>(button->width), static_cast<float>(button->height)}, WHITE);
    }

    struct Meter { int value; int maximum; float x; };
    const std::array meters{
        Meter{stats.hp, stats.maxHp, 255}, Meter{stats.mp, stats.maxMp, 423},
        Meter{stats.experience, stats.nextLevel, 255},
    };
    constexpr std::array<float, 3> meterY{59, 59, 75};
    constexpr std::array<float, 3> meterWidth{132, 132, 300};
    for (std::size_t i = 0; i < meters.size(); ++i) {
        const auto fraction = meters[i].maximum > 0 ? std::clamp(static_cast<float>(meters[i].value) /
            static_cast<float>(meters[i].maximum), 0.0f, 1.0f) : 0.0f;
        const auto fillWidth = meterWidth[i] * fraction;
        if (fillWidth <= 0) continue;
        const auto& middle = gauges_[i][1];
        paint(middle, {meters[i].x, y + meterY[i], fillWidth, static_cast<float>(middle->height)}, WHITE);
        const auto& left = gauges_[i][0];
        const auto& right = gauges_[i][2];
        paint(left, {meters[i].x, y + meterY[i], static_cast<float>(left->width), static_cast<float>(left->height)}, WHITE);
        paint(right, {meters[i].x + fillWidth - right->width, y + meterY[i],
            static_cast<float>(right->width), static_cast<float>(right->height)}, WHITE);
    }
    // These transparent archive layers carry the native labels, borders, and
    // value windows and must sit above the animated gauge fills.
    paint(levelCover_, {4, y + 54, 218, 14}, WHITE);
    paint(gaugeCover_, {255, y + 59, 305, 21}, WHITE);
    DrawText(std::string(name).c_str(), 74, static_cast<int>(y + 72), 11, paper);
    DrawText(std::string(job).c_str(), 74, static_cast<int>(y + 56), 11, YELLOW);
    auto x = 43.0f;
    for (const char digit : std::to_string(std::max(0, stats.level))) {
        const auto& texture = digits_[static_cast<std::size_t>(digit - '0')];
        paint(texture, {x, y + 62, static_cast<float>(texture->width), static_cast<float>(texture->height)}, WHITE);
        x += static_cast<float>(texture->width);
    }
    const auto drawGaugeText = [&](std::string text, float right, float top) {
        float textWidth = 0;
        for (const char value : text) {
            const auto index = value >= '0' && value <= '9' ? static_cast<std::size_t>(value - '0') :
                value == '/' ? 10U : value == '%' ? 11U : 12U;
            textWidth += static_cast<float>(gaugeDigits_[index]->width);
        }
        auto at = right - textWidth;
        for (const char value : text) {
            const auto index = value >= '0' && value <= '9' ? static_cast<std::size_t>(value - '0') :
                value == '/' ? 10U : value == '%' ? 11U : 12U;
            const auto& glyph = gaugeDigits_[index];
            paint(glyph, {at, y + top, static_cast<float>(glyph->width), static_cast<float>(glyph->height)}, WHITE);
            at += static_cast<float>(glyph->width);
        }
    };
    drawGaugeText(std::to_string(stats.hp) + "/" + std::to_string(stats.maxHp), 390, 61);
    drawGaugeText(std::to_string(stats.mp) + "/" + std::to_string(stats.maxMp), 558, 61);
    const auto expPercent = stats.nextLevel > 0 ?
        100.0 * static_cast<double>(stats.experience) / static_cast<double>(stats.nextLevel) : 0.0;
    drawGaugeText(TextFormat("%.2f%%", expPercent), 558, 76);
    EndScissorMode();
}

}
