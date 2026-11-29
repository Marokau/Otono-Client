#include "MapRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace archive {
namespace {

int integer(const wz::Property& row, std::string_view name, int fallback = 0) {
    if (const auto* property = row.child(name))
        if (const auto* value = std::get_if<std::int64_t>(&property->value))
            return static_cast<int>(*value);
    return fallback;
}

std::string string(const wz::Property& row, std::string_view name) {
    if (const auto* property = row.child(name))
        if (const auto* value = std::get_if<std::string>(&property->value)) return *value;
    return {};
}

}

MapRenderer::MapRenderer(const wz::WzArchive& archive, std::string_view path)
    : MapRenderer(archive, archive.loadImage(path)) {}

MapRenderer::MapRenderer(const wz::WzArchive& archive, const wz::WzImage& map, bool allowMissingCanvas) {
    std::map<std::string, wz::WzImage> art;
    auto load = [&](Sprite sprite, const std::string& file, const std::string& node) {
        auto image = art.find(file);
        if (image == art.end()) image = art.try_emplace(file, archive.loadImage(file)).first;
        const auto* property = image->second.find(node);
        auto append = [&](const wz::Property& frame, const std::string& framePath) {
            const auto* canvas = std::get_if<wz::Canvas>(&frame.value);
            if (!canvas) return false;
            Vector2 anchor{};
            if (const auto* origin = frame.child("origin"))
                if (const auto* vector = std::get_if<wz::Vector2D>(&origin->value))
                    anchor = {static_cast<float>(vector->x), static_cast<float>(vector->y)};
            if (sprite.frames.empty() && sprite.layer >= 0 && sprite.layer < 8)
                sprite.z = integer(frame, "z", sprite.z);
            const auto previous = sprite.frames.empty() ? 0 : sprite.frames.back().endMs;
            const auto delay = std::max(1, integer(frame, "delay", 100));
            sprite.frames.push_back({textures_.load(file + "/" + framePath, *canvas), anchor,
                previous + static_cast<std::uint64_t>(delay)});
            return true;
        };
        if (property && !append(*property, node)) {
            for (std::size_t index = 0; index < property->children.size(); ++index) {
                const auto framePath = node + "/" + std::to_string(index);
                const auto* frame = image->second.find(framePath);
                if (frame) append(*frame, framePath);
            }
        }
        if (sprite.frames.empty()) {
            if (allowMissingCanvas) return;
            throw wz::Error("Missing map Canvas: " + file + "/" + node);
        }
        sprites_.push_back(std::move(sprite));
    };
    auto place = [](const wz::Property& row) {
        Sprite sprite;
        sprite.position = {static_cast<float>(integer(row, "x")), static_cast<float>(integer(row, "y"))};
        sprite.flip = integer(row, "f") != 0;
        return sprite;
    };

    if (const auto* backgrounds = map.find("back")) {
        for (const auto& row : backgrounds->children) {
            const auto set = string(row, "bS");
            if (set.empty()) continue;
            auto sprite = place(row);
            sprite.layer = integer(row, "front") ? 8 : -1;
            sprite.parallax = {(100.0f + integer(row, "rx")) / 100, (100.0f + integer(row, "ry")) / 100};
            sprite.spacing = {static_cast<float>(integer(row, "cx")), static_cast<float>(integer(row, "cy"))};
            const auto type = integer(row, "type");
            sprite.scrollX = type == 4 || type == 6 ? integer(row, "rx") : 0;
            sprite.repeatX = type == 1 || type == 3 || type == 4 || type >= 6;
            sprite.repeatY = type == 2 || type == 3 || type >= 5;
            sprite.alpha = static_cast<unsigned char>(std::clamp(integer(row, "a", 255), 0, 255));
            const auto index = std::to_string(integer(row, "no"));
            load(std::move(sprite), "Back/" + set + ".img",
                integer(row, "ani") ? "ani/" + index : "back/" + index);
        }
    }
    for (int layer = 0; layer < 8; ++layer) {
        const auto prefix = std::to_string(layer);
        if (const auto* objects = map.find(prefix + "/obj")) {
            for (const auto& row : objects->children) {
                auto sprite = place(row);
                sprite.layer = layer;
                sprite.z = integer(row, "z");
                sprite.rosterSignboard = string(row, "oS") == "login" &&
                    string(row, "l0") == "CharSelect" && string(row, "l1") == "signboard";
                sprite.order = integer(row, "zM");
                load(std::move(sprite), "Obj/" + string(row, "oS") + ".img",
                    string(row, "l0") + "/" + string(row, "l1") + "/" + string(row, "l2"));
            }
        }
        if (const auto* tiles = map.find(prefix + "/tile")) {
            const auto* info = map.find(prefix + "/info");
            if (!info || string(*info, "tS").empty()) continue;
            const auto file = "Tile/" + string(*info, "tS") + ".img";
            for (const auto& row : tiles->children) {
                auto sprite = place(row);
                sprite.layer = layer;
                sprite.order = integer(row, "zM");
                load(std::move(sprite), file, string(row, "u") + "/" + std::to_string(integer(row, "no")));
            }
        }
    }
    std::stable_sort(sprites_.begin(), sprites_.end(), [](const Sprite& left, const Sprite& right) {
        return std::tie(left.layer, left.z, left.order) < std::tie(right.layer, right.z, right.order);
    });
}

std::size_t MapRenderer::animatedCount() const {
    return static_cast<std::size_t>(std::count_if(sprites_.begin(), sprites_.end(),
        [](const Sprite& sprite) { return sprite.frames.size() > 1; }));
}

void MapRenderer::draw(Camera2D camera, double seconds, bool foreground, bool scrollHorizontal,
                       bool hideRosterSignboard) const {
    const auto start = GetScreenToWorld2D({}, camera);
    const auto end = GetScreenToWorld2D({static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())}, camera);
    for (const auto& sprite : sprites_) {
        if ((sprite.layer == 8) != foreground || (hideRosterSignboard && sprite.rosterSignboard)) continue;
        const auto milliseconds = std::fmod(seconds * 1000, static_cast<double>(sprite.frames.back().endMs));
        const auto& frame = *std::upper_bound(sprite.frames.begin(), sprite.frames.end(), milliseconds,
            [](double time, const Frame& candidate) { return time < static_cast<double>(candidate.endMs); });
        const float width = static_cast<float>(frame.texture->width);
        const float height = static_cast<float>(frame.texture->height);
        // Roster type-4 scroll values are five pixels per second per archive unit.
        constexpr auto rosterScrollUnit = 5.0;
        const auto scroll = scrollHorizontal ? std::fmod(seconds * sprite.scrollX * rosterScrollUnit,
            sprite.spacing.x > 0 ? sprite.spacing.x : width) : 0.0;
        const float x = static_cast<float>(scroll) + sprite.position.x + camera.target.x * sprite.parallax.x -
            (sprite.flip ? width - frame.origin.x : frame.origin.x);
        const float y = sprite.position.y + camera.target.y * sprite.parallax.y - frame.origin.y;
        const float dx = sprite.spacing.x > 0 ? sprite.spacing.x : width;
        const float dy = sprite.spacing.y > 0 ? sprite.spacing.y : height;
        const float firstX = sprite.repeatX ? x + std::ceil((start.x - width - x) / dx) * dx : x;
        const float firstY = sprite.repeatY ? y + std::ceil((start.y - height - y) / dy) * dy : y;
        if (firstX + width < start.x || firstY + height < start.y) continue;
        for (float px = firstX; px < end.x; px += dx) {
            for (float py = firstY; py < end.y; py += dy) {
                DrawTextureRec(*frame.texture, {0, 0, sprite.flip ? -width : width, height},
                    {px, py}, {255, 255, 255, sprite.alpha});
                if (!sprite.repeatY) break;
            }
            if (!sprite.repeatX) break;
        }
    }
}

}
