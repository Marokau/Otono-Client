#include "CharacterRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <map>

namespace archive {
namespace {

std::string file(std::string_view folder, std::int64_t id) {
    auto digits = std::to_string(id);
    if (digits.size() > 8 || id < 0) throw wz::Error("Invalid character part ID");
    digits.insert(0, 8 - digits.size(), '0');
    return (folder.empty() ? std::string{} : std::string(folder) + "/") + digits + ".img";
}

std::optional<wz::Vector2D> vector(const wz::Property* value) {
    if (value)
        if (const auto* result = std::get_if<wz::Vector2D>(&value->value)) return *result;
    return std::nullopt;
}

}

CharacterRenderer::CharacterRenderer(const std::filesystem::path& assets, const StarterLook& look) {
    if (!std::filesystem::exists(assets / "Character.wz") || !std::filesystem::exists(assets / "Etc.wz"))
        return;
    const wz::WzArchive archive(assets / "Character.wz", 95);
    std::map<std::string, std::size_t, std::less<>> depth;
    if (std::filesystem::exists(assets / "Base.wz")) {
        const wz::WzArchive base(assets / "Base.wz", 95);
        const auto order = base.loadImage("zmap.img");
        for (std::size_t i = 0; i < order.root.children.size(); ++i)
            depth.try_emplace(order.root.children[i].name, i);
    }
    const auto bodyId = 2000 + look[3];
    const auto bodyFile = file("", bodyId);
    const auto headFile = file("", bodyId + 10000);
    const auto hairFile = file("Hair", look[1] + look[2]);
    const auto faceFile = file("Face", look[0]);
    const bool onePiece = look[4] / 10000 == 105;
    const auto coatFile = file(onePiece ? "Longcoat" : "Coat", look[4]);
    const auto pantsFile = onePiece ? coatFile : file("Pants", look[5]);
    const auto shoesFile = file("Shoes", look[6]);
    const auto weaponFile = file("Weapon", look[7]);
    std::map<std::string, wz::WzImage> images;
    for (const auto& filename : {bodyFile, headFile, hairFile, faceFile, coatFile, pantsFile, shoesFile, weaponFile})
        images.try_emplace(filename, archive.loadImage(filename));

    constexpr std::array<std::string_view, 5> actions{"stand1", "walk1", "jump", "ladder", "swingO1"};
    for (std::size_t pose = 0; pose < actions.size(); ++pose) {
        const std::string action(actions[pose]);
        const auto* frames = images.at(bodyFile).find(action);
        if (!frames) throw wz::Error("Missing body stance: " + action);
        for (std::size_t index = 0; index < frames->children.size(); ++index) {
            const auto prefix = action + "/" + std::to_string(index);
            const auto* frameProperty = images.at(bodyFile).find(prefix);
            if (!frameProperty) continue;
            Frame frame;
            std::map<std::string, Vector2> joints;
            auto part = [&](const std::string& filename, const std::string& node, bool isBody = false) {
                const auto* property = images.at(filename).find(node);
                const auto* canvas = property ? std::get_if<wz::Canvas>(&property->value) : nullptr;
                if (!canvas) return;
                const auto origin = vector(property->child("origin")).value_or(wz::Vector2D{});
                const auto* anchors = property->child("map");
                Vector2 offset{};
                bool attached = isBody;
                if (anchors) {
                    for (const auto* name : {"hand", "brow", "neck", "navel"}) {
                        const auto point = vector(anchors->child(name));
                        const auto at = joints.find(name);
                        if (!attached && point && at != joints.end()) {
                            offset = {at->second.x - point->x, at->second.y - point->y};
                            attached = true;
                        }
                    }
                    for (const auto& anchor : anchors->children)
                        if (const auto point = vector(&anchor))
                            joints.try_emplace(anchor.name, Vector2{offset.x + point->x, offset.y + point->y});
                }
                if (!attached) return;
                std::optional<std::size_t> rank;
                if (const auto* layer = property->child("z"))
                    if (const auto* name = std::get_if<std::string>(&layer->value))
                        if (const auto found = depth.find(*name); found != depth.end()) rank = found->second;
                frame.parts.push_back({cache_.load(filename + "/" + node, *canvas),
                    {offset.x - origin.x, offset.y - origin.y}, rank});
            };
            part(bodyFile, prefix + "/body", true);
            if (frame.parts.empty()) continue;
            part(shoesFile, prefix + "/shoes");
            if (!onePiece) part(pantsFile, prefix + "/pants");
            part(coatFile, prefix + "/mail");
            part(headFile, prefix + "/head");
            if (pose != 3) part(faceFile, "default/face");
            part(hairFile, prefix + (pose == 3 ? "/backHair" : "/hair"));
            part(bodyFile, prefix + "/arm");
            part(coatFile, prefix + "/mailArm");
            if (pose != 3) part(weaponFile, prefix + "/weapon");
            if (pose != 3) part(hairFile, prefix + "/hairOverHead");
            // The archive orders depth names from front to back. Preserve the existing
            // attachment order for unnamed parts and sort the named layers back to front.
            std::stable_sort(frame.parts.begin(), frame.parts.end(), [](const Part& a, const Part& b) {
                return a.z > b.z;
            });
            const auto* delay = frameProperty->child("delay");
            const auto* duration = delay ? std::get_if<std::int64_t>(&delay->value) : nullptr;
            const auto& sequence = poses_[pose];
            frame.end = (sequence.empty() ? 0 : sequence.back().end) +
                static_cast<std::uint64_t>(duration ? std::clamp<std::int64_t>(*duration, 1, 100000) : 100);
            poses_[pose].push_back(std::move(frame));
        }
    }
}

std::size_t CharacterRenderer::partCount() const {
    return poses_[0].empty() ? 0 : poses_[0].front().parts.size();
}

bool CharacterRenderer::draw(const Player& player, double time, bool flipped, bool attacking) const {
    const auto& sequence = poses_[attacking && !poses_[4].empty() ? 4 :
        player.climbing ? 3 : !player.ground ? 2 : player.vx != 0 ? 1 : 0];
    if (sequence.empty()) return false;
    const auto elapsed = std::fmod(time * 1000, static_cast<double>(sequence.back().end));
    const auto& frame = *std::upper_bound(sequence.begin(), sequence.end(), elapsed,
        [](double timeMs, const Frame& frame) { return timeMs < static_cast<double>(frame.end); });
    for (const auto& part : frame.parts) {
        const auto width = static_cast<float>(part.texture->width);
        const auto height = static_cast<float>(part.texture->height);
        const Vector2 at{static_cast<float>(player.position.x) + (flipped ? -part.offset.x - width : part.offset.x),
            static_cast<float>(player.position.y) + part.offset.y};
        DrawTextureRec(*part.texture, {0, 0, flipped ? -width : width, height}, at, WHITE);
    }
    return true;
}

}
