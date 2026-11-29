#include "NpcRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace archive {
namespace {

std::string imagePath(std::string id) {
    if (id.empty() || id.size() > 7 || id.find_first_not_of("0123456789") != id.npos)
        throw wz::Error("Invalid NPC archive ID: " + id);
    id.insert(0, 7 - id.size(), '0');
    return id + ".img";
}

}

NpcRenderer::NpcRenderer(const std::filesystem::path& file, const Field& field, const FieldGuide& guide) {
    if (!std::filesystem::exists(file) ||
        std::none_of(field.actors.begin(), field.actors.end(), [](const auto& actor) { return actor.npc; })) return;
    const wz::WzArchive archive(file, 95);
    const auto uiPath = file.parent_path() / "UI.wz";
    if (std::filesystem::exists(uiPath)) {
        const wz::WzArchive ui(uiPath, 95);
        const auto tags = ui.loadImage("NameTag.img");
        const auto loadTag = [&](std::string_view node) {
            const auto* property = tags.find(node);
            const auto* canvas = property ? std::get_if<wz::Canvas>(&property->value) : nullptr;
            return canvas ? cache_.load("NameTag.img/" + std::string(node), *canvas) : wz::WzTextureCache::Handle{};
        };
        namePlate_ = {loadTag("3/w"), loadTag("3/c"), loadTag("3/e")};
    }
    for (const auto& actor : field.actors) {
        if (!actor.npc || actor.hidden || sprites_.contains(actor.id)) continue;
        auto& sprite = sprites_[actor.id];
        sprite.name = guide.details(actor).name;
        auto filename = imagePath(actor.id);
        std::set<std::string> visited;
        while (archive.root().image(filename) && visited.insert(filename).second) {
            const auto image = archive.loadImage(filename);
            if (const auto* stand = image.find("stand")) {
                for (std::size_t i = 0; i < stand->children.size(); ++i) {
                    const auto node = "stand/" + std::to_string(i);
                    const auto* frame = image.find(node);
                    const auto* canvas = frame ? std::get_if<wz::Canvas>(&frame->value) : nullptr;
                    if (!canvas) continue;
                    const auto* anchor = frame->child("origin");
                    const auto* point = anchor ? std::get_if<wz::Vector2D>(&anchor->value) : nullptr;
                    const auto* timing = frame->child("delay");
                    const auto* delay = timing ? std::get_if<std::int64_t>(&timing->value) : nullptr;
                    const auto duration = static_cast<double>(delay ? std::clamp<std::int64_t>(*delay, 1, 100000) : 100);
                    const double prior = sprite.frames.empty() ? 0 : sprite.frames.back().endMs;
                    sprite.frames.push_back({cache_.load(filename + "/" + node, *canvas),
                        point ? *point : wz::Vector2D{}, prior + duration});
                }
                if (!sprite.frames.empty()) break;
            }
            const auto* link = image.find("info/link");
            if (!link) break;
            if (const auto* id = std::get_if<std::string>(&link->value)) filename = imagePath(*id);
            else if (const auto* number = std::get_if<std::int64_t>(&link->value)) filename = imagePath(std::to_string(*number));
            else break;
        }
    }
}

bool NpcRenderer::hasSprite(const FieldActor& actor) const {
    if (actor.hidden) return false;
    const auto entry = sprites_.find(actor.id);
    return entry != sprites_.end() && !entry->second.frames.empty();
}

const NpcRenderer::Frame* NpcRenderer::frame(const FieldActor& actor, double seconds) const {
    const auto entry = sprites_.find(actor.id);
    if (entry == sprites_.end() || entry->second.frames.empty()) return nullptr;
    const auto& frames = entry->second.frames;
    const auto time = std::fmod(seconds * 1000, frames.back().endMs);
    return &*std::upper_bound(frames.begin(), frames.end(), time,
        [](double value, const Frame& candidate) { return value < candidate.endMs; });
}

Rectangle NpcRenderer::bounds(const FieldActor& actor, double seconds) const {
    const auto* visible = frame(actor, seconds);
    if (!visible) return {};
    return {static_cast<float>(actor.position.x) - static_cast<float>(visible->origin.x),
        static_cast<float>(actor.position.y) - static_cast<float>(visible->origin.y),
        static_cast<float>(visible->texture->width), static_cast<float>(visible->texture->height)};
}

bool NpcRenderer::draw(const FieldActor& actor, double seconds) const {
    if (actor.hidden) return false;
    const auto* visible = frame(actor, seconds);
    if (!visible) return false;
    const auto x = static_cast<float>(actor.position.x);
    const auto y = static_cast<float>(actor.position.y);
    DrawTextureV(*visible->texture,
        {x - static_cast<float>(visible->origin.x), y - static_cast<float>(visible->origin.y)}, WHITE);
    const auto& name = sprites_.at(actor.id).name;
    const auto width = static_cast<float>(MeasureText(name.c_str(), 12));
    if (namePlate_.west && namePlate_.center && namePlate_.east) {
        const auto left = x - width / 2 - 4;
        const auto top = y + 4;
        DrawTextureV(*namePlate_.west, {left, top}, WHITE);
        DrawTexturePro(*namePlate_.center,
            {0, 0, static_cast<float>(namePlate_.center->width), static_cast<float>(namePlate_.center->height)},
            {left + namePlate_.west->width, top, width + 8 - namePlate_.west->width - namePlate_.east->width,
                static_cast<float>(namePlate_.center->height)}, {}, 0, WHITE);
        DrawTextureV(*namePlate_.east, {left + width + 8 - namePlate_.east->width, top}, WHITE);
    }
    DrawText(name.c_str(), static_cast<int>(x - width / 2) + 1, static_cast<int>(y + 7), 12, BLACK);
    DrawText(name.c_str(), static_cast<int>(x - width / 2), static_cast<int>(y + 6), 12, YELLOW);
    return true;
}

}
