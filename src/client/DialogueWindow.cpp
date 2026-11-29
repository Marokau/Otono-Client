#include "DialogueWindow.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
namespace archive {
namespace {
bool isBinaryChoice(DialogueKind kind) {
    return kind == DialogueKind::yesNo || kind == DialogueKind::questAccept;
}
std::string plain(std::string_view source) {
    std::string result;
    for (std::size_t i = 0; i < source.size();) {
        if (source[i] != '#') { result.push_back(source[i++]); continue; }
        if (i + 1 < source.size() && std::string_view("bkr").find(source[i + 1]) != std::string_view::npos) { i += 2; continue; }
        const auto end = source.find('#', i + 1);
        if (end == source.npos) { ++i; continue; }
        const auto kind = i + 1 < source.size() ? source[i + 1] : '\0';
        result += kind == 'p' ? "NPC" : kind == 'i' ? "item" : "";
        i = end + 1;
    }
    return result;
}
void wrapped(std::string_view source, int x, int y, int width) {
    const auto text = plain(source); std::string line, word; int row = 0;
    constexpr int fontSize = 12;
    constexpr int lineHeight = 16;
    const auto flush = [&] { if (!line.empty()) { DrawText(line.c_str(), x, y + row++ * lineHeight, fontSize, Color{45,45,45,255}); line.clear(); } };
    for (std::size_t i = 0; i <= text.size(); ++i) {
        if (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) { word.push_back(text[i]); continue; }
        if (!word.empty()) { const auto candidate = line.empty() ? word : line + " " + word;
            if (MeasureText(candidate.c_str(), fontSize) > width) flush();
            if (!line.empty()) line += ' '; line += word; word.clear(); }
    }
    flush();
}
}
DialogueWindow::DialogueWindow(const std::filesystem::path& file) {
    const wz::WzArchive archive(file, 95);
    const auto image = archive.loadImage("UIWindow.img");
    frame_ = {load(image, "UtilDlgEx/t"), load(image, "UtilDlgEx/c"), load(image, "UtilDlgEx/s")};
    divider_ = load(image, "UtilDlgEx/line");
    namePlate_ = load(image, "UtilDlgEx/bar");
    buttons_[0] = button(image, "UtilDlgEx/BtNext");
    buttons_[1] = button(image, "UtilDlgEx/BtYes");
    buttons_[2] = button(image, "UtilDlgEx/BtNo");
    buttons_[3] = button(image, "UtilDlgEx/BtQYes");
    buttons_[4] = button(image, "UtilDlgEx/BtQNo");
    buttons_[5] = button(image, "UtilDlgEx/BtClose");
}
void DialogueWindow::npc(const std::filesystem::path& file, std::string id, std::string name) {
    portrait_.clear(); npcName_ = std::move(name);
    if (id.empty() || !std::filesystem::exists(file)) return;
    id.insert(0, 7 - std::min<std::size_t>(7, id.size()), '0');
    std::string imageName = id + ".img";
    const wz::WzArchive archive(file, 95); std::set<std::string> visited;
    while (archive.root().image(imageName) && visited.insert(imageName).second) {
        const auto image = archive.loadImage(imageName);
        if (const auto* stand = image.find("stand")) {
            for (std::size_t i = 0; i < stand->children.size(); ++i) {
                const auto path = "stand/" + std::to_string(i); const auto* node = image.find(path);
                const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr; if (!canvas) continue;
                Vector2 origin{}; if (const auto* value = node->child("origin"))
                    if (const auto* point = std::get_if<wz::Vector2D>(&value->value)) origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
                const auto* delayNode = node->child("delay"); const auto* delay = delayNode ? std::get_if<std::int64_t>(&delayNode->value) : nullptr;
                portrait_.push_back({{cache_.load("portrait/" + imageName + "/" + path, *canvas), origin},
                    (portrait_.empty() ? 0 : portrait_.back().endMs) + static_cast<double>(delay ? *delay : 100)});
            }
            if (!portrait_.empty()) break;
        }
        const auto* link = image.find("info/link"); const auto* linked = link ? std::get_if<std::int64_t>(&link->value) : nullptr;
        if (!linked) break; imageName = std::to_string(*linked); imageName.insert(0, 7 - imageName.size(), '0'); imageName += ".img";
    }
}
DialogueWindow::Sprite DialogueWindow::load(const wz::WzImage& image, std::string_view path) {
    const auto* node = image.find(path); const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
    if (!canvas) throw wz::Error("Missing dialogue canvas: UIWindow.img/" + std::string(path));
    Vector2 origin{};
    if (const auto* value = node->child("origin")) if (const auto* point = std::get_if<wz::Vector2D>(&value->value))
        origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
    return {cache_.load(std::string(path), *canvas), origin};
}
DialogueWindow::Button DialogueWindow::button(const wz::WzImage& image, std::string_view path) {
    Button result; constexpr std::array states{"normal/0", "mouseOver/0", "pressed/0"};
    for (std::size_t i = 0; i < states.size(); ++i) result.state[i] = load(image, std::string(path) + "/" + states[i]);
    return result;
}
bool DialogueWindow::ready() const {
    const auto valid = [](const Sprite& value) { return value.texture && value.texture->id && value.texture->width > 0; };
    return std::ranges::all_of(frame_, valid) && valid(divider_) && valid(namePlate_) &&
        std::ranges::all_of(buttons_, [&](const Button& value) { return std::ranges::all_of(value.state, valid); });
}
Rectangle DialogueWindow::panel() const {
    return {(GetScreenWidth() - 529.0f) / 2, (GetScreenHeight() - 240.0f) / 2, 529, 240};
}
Rectangle DialogueWindow::buttonArea(std::size_t index) const {
    const auto area = panel(); const auto count = prompt_ && isBinaryChoice(prompt_->kind) ? 2U : 1U;
    if (prompt_ && prompt_->kind == DialogueKind::questAccept)
        return {area.x + area.width - 24 - count * 61.0f + index * 61.0f, area.y + area.height - 34, 57, 17};
    return {area.x + area.width - 24 - count * 56.0f + index * 56.0f, area.y + area.height - 35, 46, 20};
}
void DialogueWindow::paint(const Sprite& sprite, Rectangle destination) const {
    const Rectangle source{0, 0, static_cast<float>(sprite.texture->width), static_cast<float>(sprite.texture->height)};
    destination.x -= sprite.origin.x; destination.y -= sprite.origin.y;
    DrawTexturePro(*sprite.texture, source, destination, {}, 0, WHITE);
}
bool DialogueWindow::pointer(Vector2 mouse, bool pressed, bool released, ITransport& transport) {
    if (!prompt_) return false; const auto count = isBinaryChoice(prompt_->kind) ? 2U : 1U;
    if (prompt_->kind == DialogueKind::menu && released) {
        const auto area = panel();
        if (CheckCollisionPointRec(mouse, {area.x + 10, area.y + area.height - 36, 85, 18})) {
            transport.sendDialogueReply({prompt_->session, prompt_->sequence, 0, true}); close(); return true;
        }
    }
    if (prompt_->kind == DialogueKind::menu && released) {
        const auto area = panel();
        for (std::size_t i = 0; i < prompt_->options.size(); ++i)
            if (CheckCollisionPointRec(mouse, {area.x + 28, area.y + 92 + static_cast<float>(i) * 18, area.width - 56, 17}))
                menuSelection_ = static_cast<int>(i + 1);
    }
    if (pressed) for (std::size_t i = 0; i < count; ++i) if (CheckCollisionPointRec(mouse, buttonArea(i))) pressed_ = i;
    if (released && pressed_) { const auto selected = *pressed_; pressed_.reset();
        if (CheckCollisionPointRec(mouse, buttonArea(selected))) { const int value = isBinaryChoice(prompt_->kind) ? (selected == 0 ? 1 : 0) : menuSelection_;
            transport.sendDialogueReply({prompt_->session, prompt_->sequence, value, false}); close(); return true; } }
    if (IsKeyPressed(KEY_ESCAPE)) { transport.sendDialogueReply({prompt_->session, prompt_->sequence, 0, true}); close(); return true; }
    return CheckCollisionPointRec(mouse, panel());
}
void DialogueWindow::draw(Vector2 mouse) const {
    if (!prompt_) return; const auto area = panel();
    paint(frame_[0], {area.x, area.y, area.width, 28}); paint(frame_[1], {area.x, area.y + 28, area.width, area.height - 86});
    paint(frame_[2], {area.x, area.y + area.height - 58, area.width, 58});
    const bool npcMenu = prompt_->kind == DialogueKind::menu && !portrait_.empty();
    if (npcMenu) {
        const Rectangle dividerSource{0, 0, area.height - 86, 2};
        const Rectangle dividerDestination{area.x + 140, area.y + 28, area.height - 86, 2};
        DrawTexturePro(*divider_.texture, dividerSource, dividerDestination, {}, 90, WHITE);
        const auto duration = portrait_.back().endMs; const auto time = std::fmod(GetTime() * 1000.0, duration);
        const auto found = std::ranges::find_if(portrait_, [time](const auto& frame) { return time < frame.endMs; });
        const auto& sprite = (found == portrait_.end() ? portrait_.back() : *found).sprite;
        DrawTextureV(*sprite.texture, {area.x + 69 - sprite.origin.x, area.y + 126 - sprite.origin.y}, WHITE);
        DrawTextureV(*namePlate_.texture, {area.x + 9, area.y + 144}, WHITE);
        const auto nameWidth = MeasureText(npcName_.c_str(), 11);
        DrawText(npcName_.c_str(), static_cast<int>(area.x + 69 - nameWidth / 2), static_cast<int>(area.y + 148), 11, WHITE);
    }
    const auto textX = static_cast<int>(area.x + (npcMenu ? 158 : 28));
    const auto textWidth = static_cast<int>(area.width - (npcMenu ? 180 : 56));
    wrapped(prompt_->text, textX, static_cast<int>(area.y + 34), textWidth);
    if (npcMenu && !prompt_->options.empty())
        DrawText("AVAILABLE QUESTS", textX + 16, static_cast<int>(area.y + 76), 12, Color{220, 55, 45, 255});
    if (prompt_->kind == DialogueKind::menu) { int y = static_cast<int>(area.y + 92); for (std::size_t i = 0; i < prompt_->options.size(); ++i, y += 18)
        DrawText(((menuSelection_ == static_cast<int>(i + 1) ? "> " : "  ") + std::to_string(i + 1) + ". " + prompt_->options[i]).c_str(),
            static_cast<int>(area.x + (npcMenu ? 166 : 36)), y, 12, menuSelection_ == static_cast<int>(i + 1) ? Color{55, 75, 180, 255} : Color{70, 70, 130, 255}); }
    if (npcMenu) {
        const Rectangle close{area.x + 10, area.y + area.height - 36, 85, 18};
        paint(buttons_[5].state[CheckCollisionPointRec(mouse, close) ? 1 : 0], close);
    }
    const auto count = isBinaryChoice(prompt_->kind) ? 2U : 1U;
    for (std::size_t i = 0; i < count; ++i) { const auto hit = buttonArea(i); const auto state = pressed_ == i ? 2U : CheckCollisionPointRec(mouse, hit) ? 1U : 0U;
        const auto buttonIndex = prompt_->kind == DialogueKind::questAccept ? i + 3 : prompt_->kind == DialogueKind::yesNo ? i + 1 : 0;
        paint(buttons_[buttonIndex].state[state], hit); }
}
}
