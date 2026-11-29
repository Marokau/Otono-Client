#include "WorldSelect.hpp"
#include "EntryViewport.hpp"

#include <algorithm>
#include <cmath>

namespace archive {
namespace {

constexpr std::size_t worldsPerRow = 6;
constexpr std::size_t worldRows = 6;

Vector2 worldSlot(std::size_t index) {
    return {123 + static_cast<float>(index % worldsPerRow) * 96,
        45 + static_cast<float>(index / worldsPerRow) * 26};
}
constexpr Vector2 backAt{-4, 543};
constexpr Vector2 viewAllAt{-4, 267};
constexpr std::size_t localChannelCount = 5;
constexpr double doubleClickSeconds = 0.4;
constexpr Vector2 panelAt{218, 195};
constexpr Vector2 joinAt{panelAt.x + 233, panelAt.y + 39};

Vector2 channelAt(std::size_t index) {
    return {panelAt.x + 22 + static_cast<float>(index % 5) * 68, panelAt.y + 86 + static_cast<float>(index / 5) * 29};
}

}

WorldSelect::WorldSelect(const std::filesystem::path& assets, const wz::WzArchive& maps) {
    const auto file = assets / "UI.wz";
    const wz::WzArchive archive(file, 95);
    const auto login = archive.loadImage("Login.img");
    const auto load = [&](const std::string& path, const std::string& group = "WorldSelect/") {
        const auto* property = login.find(group + path);
        const auto* canvas = property ? std::get_if<wz::Canvas>(&property->value) : nullptr;
        if (!canvas) throw wz::Error("Missing world selector Canvas: Login.img/" + group + path);
        Sprite sprite{cache_.load(group + path, *canvas)};
        if (const auto* anchor = property->child("origin"))
            if (const auto* value = std::get_if<wz::Vector2D>(&anchor->value))
                sprite.origin = {static_cast<float>(value->x), static_cast<float>(value->y)};
        return sprite;
    };
    constexpr std::array<std::string_view, 4> states{"normal", "mouseOver", "pressed", "disabled"};
    for (std::size_t i = 0; i < states.size(); ++i) {
        backButton_[i] = load("BtStart/" + std::string(states[i]) + "/0", "Common/");
        viewAllButton_[i] = load("BtVAC/" + std::string(states[i]) + "/0", "ViewAllChar/");
        joinButton_[i] = load("BtGoworld/" + std::string(states[i]) + "/0");
    }
    for (std::size_t id = 0; id < placeholders_.size(); ++id) {
        const auto root = "BtWorld/" + std::to_string(id) + "/";
        placeholders_[id] = {load(root + "normal/0"), load(root + "mouseOver/0")};
    }
    const auto* channels = login.find("WorldSelect/channel");
    if (!channels || channels->children.empty()) throw wz::Error("Missing Login.img/WorldSelect/channel");
    std::vector<int> channelIds;
    for (const auto& child : channels->children) {
        if (!child.name.empty() && child.name.find_first_not_of("0123456789") == std::string::npos)
            channelIds.push_back(std::stoi(child.name));
    }
    std::ranges::sort(channelIds);
    activeChannels_ = std::min(localChannelCount, channelIds.size());
    for (std::size_t i = 0; i < channelIds.size(); ++i)
        channels_.push_back(load("channel/" + std::to_string(channelIds[i]) +
            (i < activeChannels_ ? "/normal" : "/disabled")));

    const auto* marker = login.find("WorldSelect/channel/chSelect");
    if (!marker || marker->children.empty()) throw wz::Error("Missing Login.img/WorldSelect/channel/chSelect");
    int endMs = 0;
    for (std::size_t i = 0; i < marker->children.size(); ++i) {
        const auto path = "channel/chSelect/" + std::to_string(i);
        const auto* delay = login.find("WorldSelect/" + path + "/delay");
        const auto* ms = delay ? std::get_if<std::int64_t>(&delay->value) : nullptr;
        if (!ms || *ms < 1) throw wz::Error("Missing or invalid frame delay: " + path);
        endMs += static_cast<int>(*ms);
        markerFrames_.push_back({load(path), endMs});
    }
    focusedWorld_ = load("BtWorld/0/keyFocused/0");
    emptyWorld_ = load("BtWorld/e/disabled/0");
    step_ = load("step/1", "Common/");
    frame_ = load("frame", "Common/");
    worldLabel_ = load("world/0");
    detail_ = load("chBackgrn");
    auto stages = archive.loadImage("MapLogin.img");
    const auto tag = [](const wz::Property& row, const char* key) -> std::string_view {
        const auto* child = row.child(key);
        const auto* value = child ? std::get_if<std::string>(&child->value) : nullptr;
        return value ? std::string_view(*value) : std::string_view{};
    };
    // The world stage stores multiple seasonal sets at coinciding coordinates.
    // Keep its signboards and draw the numbered backgrounds back to front.
    for (auto& layer : stages.root.children) {
        if (layer.name == "back") {
            std::ranges::stable_sort(layer.children, {}, [](const wz::Property& row) {
                return std::stoi(row.name);
            });
        }
        for (auto& objects : layer.children) {
            if (objects.name != "obj") continue;
            std::string selectedSet;
            for (const auto& row : objects.children)
                if (tag(row, "l0") == "WorldSelect" && tag(row, "l1") != "signboard") {
                    selectedSet = tag(row, "l1");
                    break;
                }
            std::erase_if(objects.children, [&](const wz::Property& row) {
                const auto group = tag(row, "l0");
                const auto set = tag(row, "l1");
                if (set == "signboard") return false;
                return group == "WorldSelect" && !selectedSet.empty() && set != selectedSet;
            });
        }
    }
    backdrop_ = std::make_unique<MapRenderer>(maps, stages, true);
}

Rectangle WorldSelect::Sprite::bounds(Vector2 anchor) const {
    return texture ? Rectangle{anchor.x - origin.x, anchor.y - origin.y,
        static_cast<float>(texture->width), static_cast<float>(texture->height)} : Rectangle{};
}

Rectangle WorldSelect::Sprite::screenBounds(Vector2 anchor, Vector2 pivot) const {
    return EntryViewport::current().asset(bounds(anchor), pivot, pivot);
}

void WorldSelect::Sprite::draw(Vector2 anchor, Vector2 pivot, Color tint) const {
    if (texture) {
        const auto at = screenBounds(anchor, pivot);
        EntryViewport::current().drawAsset(*texture, at, tint);
    }
}

void WorldSelect::reset() {
    world_ = false;
    channel_.reset();
    lastChannelClick_.reset();
    lastWorldClick_.reset();
    channelSelectedAt_ = 0;
    worldOpenedAt_ = 0;
}

bool WorldSelect::ready() const {
    const auto valid = [](const Sprite& sprite) { return sprite.texture && sprite.texture->id && sprite.texture->width > 0; };
    return backdrop_ && backdrop_->size() && valid(step_) && valid(focusedWorld_) && valid(emptyWorld_) && valid(frame_) && valid(detail_) && valid(worldLabel_) && !channels_.empty() &&
        std::ranges::all_of(markerFrames_, [&](const MarkerFrame& frame) { return valid(frame.sprite); }) &&
        std::all_of(channels_.begin(), channels_.end(), valid) &&
        std::ranges::all_of(placeholders_, [&](const auto& states) { return std::ranges::all_of(states, valid); }) &&
        std::ranges::all_of(joinButton_, valid) && std::ranges::all_of(backButton_, valid) &&
        std::ranges::all_of(viewAllButton_, valid);
}

bool WorldSelect::advance() const {
    return world_ && channel_.has_value() && ready();
}

void WorldSelect::prepareChannelCapture() {
    reset();
    world_ = true;
    worldOpenedAt_ = GetTime();
    move(0);
}

Vector2 WorldSelect::channelCapturePointer(std::size_t index) const {
    const auto bounds = channels_.at(index).screenBounds(channelAt(index), panelAt);
    return {bounds.x + bounds.width / 2, bounds.y + bounds.height / 2};
}

Rectangle WorldSelect::placeholderBounds(std::size_t id, std::size_t state) const {
    const auto at = worldSlot(id);
    return placeholders_[id][state].screenBounds(at, at);
}

bool WorldSelect::cursorHover(Vector2 pointer) const {
    const auto over = [&](Rectangle bounds) { return CheckCollisionPointRec(pointer, bounds); };
    if (over(backButton_[0].screenBounds(backAt, backAt)) ||
        over(viewAllButton_[0].screenBounds(viewAllAt, viewAllAt))) return true;
    // List tiles use the pointing hand. The opened world's logo and buttons use the mouse hint.
    return world_ && (over(placeholderBounds(localWorldId)) ||
        (channel_ && over(joinButton_[0].screenBounds(joinAt, panelAt))));
}

bool WorldSelect::backClicked(Vector2 pointer, Vector2 pressedAt) const {
    const auto bounds = backButton_[0].screenBounds(backAt, backAt);
    return CheckCollisionPointRec(pointer, bounds) && CheckCollisionPointRec(pressedAt, bounds);
}

WorldSelect::ClickResult WorldSelect::click(Vector2 pointer, Vector2 pressedAt, double seconds) {
    if (!ready()) return {};
    const auto activated = [&](Rectangle bounds) {
        return CheckCollisionPointRec(pointer, bounds) && CheckCollisionPointRec(pressedAt, bounds);
    };
    if (!world_ && activated(placeholderBounds(localWorldId))) {
        if (lastWorldClick_ && seconds - *lastWorldClick_ <= doubleClickSeconds) {
            world_ = true;
            worldOpenedAt_ = seconds;
            lastWorldClick_.reset();
        } else {
            lastWorldClick_ = seconds;
        }
        return {.touchedWorld = true};
    }
    lastWorldClick_.reset();
    if (world_) {
        if (channel_ && activated(joinButton_[0].screenBounds(joinAt, panelAt))) return {.confirm = true};
        for (std::size_t i = 0; i < activeChannels_; ++i) {
            if (!activated(channels_[i].screenBounds(channelAt(i), panelAt))) continue;
            channel_ = i;
            channelSelectedAt_ = seconds;
            const bool twice = lastChannelClick_ == i && seconds - lastChannelClickTime_ <= doubleClickSeconds;
            lastChannelClick_ = i;
            lastChannelClickTime_ = seconds;
            return {.confirm = twice, .selectedChannel = true};
        }
    }
    lastChannelClick_.reset();
    return {};
}

void WorldSelect::verifyPointerNavigation() {
    const auto point = [](Rectangle box) {
        return Vector2{box.x + box.width / 2, box.y + box.height / 2};
    };
    reset();
    for (std::size_t id = 1; id < placeholders_.size(); ++id) {
        const auto placeholder = point(placeholderBounds(id));
        if (click(placeholder, placeholder, 0).confirm || click(placeholder, placeholder, 0.2).confirm || advance())
            throw wz::Error("World placeholder accepted selection");
    }
    const auto world = point(placeholderBounds(localWorldId));
    if (click(world, world, 1).confirm || advance()) throw wz::Error("Single click opened channels");
    if (click(world, world, 1.2).confirm || !world_ || advance()) throw wz::Error("World double click did not reveal channels");
    const auto join = point(joinButton_[0].screenBounds(joinAt, panelAt));
    if (click(join, join, 1.4).confirm) throw wz::Error("Join accepted no selected channel");
    if (channels_.size() < 2) throw wz::Error("Expected a second archived channel");
    const auto second = point(channels_[1].screenBounds(channelAt(1), panelAt));
    BeginDrawing();
    draw(second);
    EndDrawing();
    if (channel()) throw wz::Error("Hover selected a channel");
    if (click(second, second, 2).confirm || channel() != 1) throw wz::Error("Channel pointer did not select");
    if (!click(second, second, 2.2).confirm) throw wz::Error("Channel double click did not confirm");
    const auto viewAll = point(viewAllButton_[0].screenBounds(viewAllAt, viewAllAt));
    if (click(viewAll, viewAll, 2.3).confirm || channel() != 1) throw wz::Error("View All Characters activated");
    if (activeChannels_ < channels_.size()) {
        const auto inactive = point(channels_[activeChannels_].screenBounds(channelAt(activeChannels_), panelAt));
        if (click(inactive, inactive, 2.4).confirm || channel() != 1) throw wz::Error("Inactive channel was selectable");
    }
    if (!click(join, join, 3).confirm) throw wz::Error("Channel pointer did not confirm");
    const auto back = point(backButton_[0].screenBounds(backAt, backAt));
    if (!backClicked(back, back) || backClicked(back, world)) throw wz::Error("Back hit test failed");
    reset();
}

void WorldSelect::move(int delta) {
    if (!world_ || !activeChannels_) return;
    const auto next = std::clamp(static_cast<int>(channel_.value_or(0)) + delta, 0, static_cast<int>(activeChannels_ - 1));
    const auto nextChannel = static_cast<std::size_t>(next);
    if (channel_ != nextChannel) channelSelectedAt_ = GetTime();
    channel_ = nextChannel;
    lastChannelClick_.reset();
}

void WorldSelect::drawBackdrop(Rectangle area, Vector2 target, float worldHeight, bool scrollHorizontal,
                               std::optional<double> animationTime, const Texture2D* shade) const {
    const auto artwork = EntryViewport::current().screen(area);
    if (!backdrop_ || artwork.width < 1 || artwork.height < 1) return;
    BeginScissorMode(static_cast<int>(artwork.x), static_cast<int>(artwork.y),
        static_cast<int>(artwork.width), static_cast<int>(artwork.height));
    const Camera2D camera{{artwork.x + artwork.width / 2, artwork.y + artwork.height / 2},
        target, 0, artwork.height / worldHeight};
    BeginMode2D(camera);
    const auto seconds = animationTime.value_or(GetTime());
    backdrop_->draw(camera, seconds, false, scrollHorizontal, shade != nullptr);
    backdrop_->draw(camera, seconds, true, scrollHorizontal, shade != nullptr);
    EndMode2D();
    if (shade) EntryViewport::current().drawAsset(*shade, artwork);
    EndScissorMode();
    frame_.draw(frame_.origin, {});
}

void WorldSelect::draw(Vector2 pointer, bool pressed, Vector2 pressedAt) const {
    ClearBackground({16, 25, 36, 255});
    const auto layout = EntryViewport::current();
    drawBackdrop({0, 0, 800, 600}, {28, -608}, 600);
    const auto state = [&](const Sprite& normal, Vector2 at, Vector2 pivot, bool enabled) {
        if (!enabled) return 3u;
        const auto hit = normal.screenBounds(at, pivot);
        if (!CheckCollisionPointRec(pointer, hit)) return 0u;
        return pressed && CheckCollisionPointRec(pressedAt, hit) ? 2u : 1u;
    };

    const auto now = GetTime();
    step_.draw({42 + step_.origin.x, -4 + step_.origin.y}, {});
    for (std::size_t id = 0; id < placeholders_.size(); ++id) {
        const bool hover = CheckCollisionPointRec(pointer, placeholderBounds(id));
        const std::size_t frame = hover ? 1 : 0;
        if (id == localWorldId && world_) {
            // The logo is baked into the tile. Pulse the supplied normal and hover Canvases.
            const auto phase = std::fmod(std::max(0.0, now - worldOpenedAt_), 1.0);
            const auto glow = static_cast<float>((1 - std::cos(phase * 2 * PI)) / 2);
            layout.drawAsset(*placeholders_[id][0].texture, placeholderBounds(id), ColorBrightness(WHITE, -0.18f));
            layout.drawAsset(*placeholders_[id][1].texture, placeholderBounds(id, 1), Fade(WHITE, glow));
        } else {
            layout.drawAsset(*placeholders_[id][frame].texture, placeholderBounds(id, frame));
        }
        if (id == localWorldId && (hover || world_ || lastWorldClick_)) {
            const auto at = worldSlot(id);
            focusedWorld_.draw(at, at);
        }
    }
    for (std::size_t slot = placeholders_.size(); slot < worldsPerRow * worldRows; ++slot) {
        const auto at = worldSlot(slot);
        emptyWorld_.draw(at, at);
    }
    backButton_[state(backButton_[0], backAt, backAt, true)].draw(backAt, backAt);
    viewAllButton_[state(viewAllButton_[0], viewAllAt, viewAllAt, true)].draw(viewAllAt, viewAllAt);
    if (world_) {
        const auto visible = layout.screen({panelAt.x, 226, 371, 222});
        BeginScissorMode(static_cast<int>(visible.x), static_cast<int>(visible.y),
            static_cast<int>(visible.width), static_cast<int>(visible.height));
        detail_.draw(panelAt, panelAt);
        EndScissorMode();
        const Vector2 labelAt{panelAt.x + 8 + worldLabel_.origin.x, 226 + worldLabel_.origin.y};
        worldLabel_.draw(labelAt, panelAt);
        const auto elapsed = std::fmod(std::max(0.0, now - channelSelectedAt_) * 1000,
            markerFrames_.back().endMs);
        const auto selectedFrame = std::ranges::upper_bound(markerFrames_, elapsed, {}, &MarkerFrame::endMs);
        for (std::size_t i = 0; i < channels_.size(); ++i) {
            const auto at = channelAt(i);
            if (channel_ == i) selectedFrame->sprite.draw(at, panelAt);
            else if (CheckCollisionPointRec(pointer, channels_[i].screenBounds(at, panelAt)))
                markerFrames_.front().sprite.draw(at, panelAt, Fade(WHITE, 0.6f));
            // The archived tile includes the empty track. No channel population is available locally.
            channels_[i].draw(at, panelAt, i < activeChannels_ ? WHITE : Fade(WHITE, 0.45f));
        }
    }
    if (world_) joinButton_[state(joinButton_[0], joinAt, panelAt, channel_.has_value())].draw(joinAt, panelAt);
}

}
