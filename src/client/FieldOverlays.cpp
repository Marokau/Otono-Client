#include "FieldOverlays.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace archive {
namespace {
void paint(const wz::WzTextureCache::Handle& texture, Rectangle at) {
    if (texture && at.width > 0 && at.height > 0)
        DrawTexturePro(*texture, {0, 0, static_cast<float>(texture->width), static_cast<float>(texture->height)},
            at, {}, 0, WHITE);
}

double number(const wz::Property& row, std::string_view key, double fallback = 0) {
    if (const auto* child = row.child(key))
        if (const auto* value = std::get_if<std::int64_t>(&child->value)) return static_cast<double>(*value);
    return fallback;
}

Vector2 anchor(const wz::Property& node) {
    if (const auto* child = node.child("origin"))
        if (const auto* point = std::get_if<wz::Vector2D>(&child->value))
            return {static_cast<float>(point->x), static_cast<float>(point->y)};
    return {};
}

const wz::Property* findNamed(const wz::Property& root, std::string_view name) {
    if (root.name == name) return &root;
    for (const auto& child : root.children)
        if (const auto* found = findNamed(child, name)) return found;
    return nullptr;
}

std::string stringValue(const wz::Property& row, std::string_view key) {
    if (const auto* child = row.child(key))
        if (const auto* value = std::get_if<std::string>(&child->value)) return *value;
    return {};
}
}

FieldOverlays::FieldOverlays(const std::filesystem::path& assets, SaveGame* save) : save_(save) {
    const auto path = assets / "UI.wz";
    if (!std::filesystem::exists(path)) return;
    const wz::WzArchive archive(path, 95);
    const auto ui = archive.loadImage("UIWindow2.img");
    const auto load = [&](const std::string& name) {
        const auto* node = ui.find(name);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) throw wz::Error("Missing overlay Canvas: " + name);
        return cache_.load(name, *canvas);
    };
    constexpr std::array<const char*, 9> pieces{"nw", "n", "ne", "w", "c", "e", "sw", "s", "se"};
    for (std::size_t i = 0; i < pieces.size(); ++i)
        frame_[i] = load(std::string("MiniMap/MaxMap/") + pieces[i]);
    constexpr std::array<const char*, 9> simplePieces{"UpLeft", "UpCenter", "UpRight", "MiddleLeft",
        "MiddleCenter", "MiddleRight", "DownLeft", "DownCenter", "DownRight"};
    for (std::size_t i = 0; i < simplePieces.size(); ++i)
        simpleFrame_[i] = load(std::string("MiniMapSimpleMode/Window/Max/") + simplePieces[i]);
    constexpr std::array<const char*, 3> minimizedPieces{"Left", "Center", "Right"};
    for (std::size_t i = 0; i < minimizedPieces.size(); ++i)
        minimizedFrame_[i] = load(std::string("MiniMapSimpleMode/Window/Min/") + minimizedPieces[i]);
    questFrame_[0] = load("QuestAlarm/backgrndmax");
    questFrame_[1] = load("QuestAlarm/backgrndcenter");
    questFrame_[2] = load("QuestAlarm/backgrndbottom");
    const auto marker = [&](std::string_view name) {
        const auto path = "MiniMapSimpleMode/DefaultHelper/" + std::string(name);
        const auto* node = ui.find(path);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) throw wz::Error("Missing minimap marker Canvas: " + path);
        Marker result{cache_.load(path, *canvas)};
        // The DefaultHelper marker canvases in this archive do not carry an
        // explicit WZ origin.  Their map hotspot is the bottom centre (the
        // feet/base of the marker), not the canvas's top-left corner.
        result.origin = {static_cast<float>(canvas->width) / 2.0f,
            static_cast<float>(canvas->height)};
        if (const auto* anchor = node->child("origin"))
            if (const auto* point = std::get_if<wz::Vector2D>(&anchor->value))
                result.origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
        return result;
    };
    player_ = marker("user");
    npc_ = marker("npc");
    portal_ = marker("portal");
    footholdLine_ = load("MiniMapSimpleMode/Line/IncludeOutLine/0");
    ropeLine_ = load("MiniMapSimpleMode/Rope/0");
    const auto button = [&](std::string_view path) {
        Button result;
        constexpr std::array<const char*, 4> states{"normal", "mouseOver", "pressed", "disabled"};
        for (std::size_t i = 0; i < states.size(); ++i) {
            const auto nodePath = std::string(path) + "/" + states[i] + "/0";
            const auto* node = ui.find(nodePath);
            const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
            if (!canvas) throw wz::Error("Missing minimap button Canvas: " + nodePath);
            result.texture[i] = cache_.load(nodePath, *canvas);
            result.origin[i] = anchor(*node);
        }
        return result;
    };
    simpleMode_ = button("MiniMapSimpleMode/Button/SimpleMode");
    normalMode_ = button("MiniMapSimpleMode/Button/NormalMode");
    minimize_ = button("MiniMapSimpleMode/Button/BtMin");
    maximize_ = button("MiniMapSimpleMode/Button/BtMax");
#ifndef OTONO_PRODUCTION_CLIENT
    if (save_) {
        const auto stored = save_->serverSetting("minimap_mode").value_or(0);
        mode_ = stored == 1 ? MapMode::simple : stored == 2 ? MapMode::minimized : MapMode::normal;
    }
#endif
    const auto stringsPath = assets / "String.wz";
    if (std::filesystem::exists(stringsPath)) {
        const wz::WzArchive strings(stringsPath, 95);
        mapStrings_ = strings.loadImage("Map.img");
    }
}

void FieldOverlays::loadMap(const wz::WzArchive& maps, std::string_view image) {
    image_.reset();
    mapMark_.reset();
    streetName_.clear();
    mapName_.clear();
    mapId_.clear();
    cache_.discardExpired();
    const auto map = maps.loadImage(image);
    const auto* node = map.find("miniMap/canvas");
    const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
    const auto* meta = map.find("miniMap");
    if (!meta || !canvas) return;
    image_ = cache_.load(std::string(image) + "/miniMap/canvas", *canvas);
    centerX_ = number(*meta, "centerX");
    centerY_ = number(*meta, "centerY");
    worldWidth_ = number(*meta, "width", canvas->width * 16.0);
    worldHeight_ = number(*meta, "height", canvas->height * 16.0);
    if (const auto* mark = map.find("info/mapMark"))
        if (const auto* name = std::get_if<std::string>(&mark->value))
            if (maps.root().image("MapHelper.img")) {
                const auto helper = maps.loadImage("MapHelper.img");
                const auto* markNode = helper.find("mark/" + *name);
                const auto* markCanvas = markNode ? std::get_if<wz::Canvas>(&markNode->value) : nullptr;
                if (markCanvas) mapMark_ = cache_.load("MapHelper.img/mark/" + *name, *markCanvas);
            }
    if (mapStrings_) {
        const auto slash = image.find_last_of('/');
        const auto dot = image.rfind(".img");
        if (slash != std::string_view::npos && dot != std::string_view::npos && dot > slash + 1) {
            auto id = std::string(image.substr(slash + 1, dot - slash - 1));
            const auto first = id.find_first_not_of('0');
            const auto compact = first == std::string::npos ? std::string("0") : id.substr(first);
            mapId_ = compact;
            auto* entry = findNamed(mapStrings_->root, compact);
            if (!entry) entry = findNamed(mapStrings_->root, id);
            if (entry) {
                streetName_ = stringValue(*entry, "streetName");
                mapName_ = stringValue(*entry, "mapName");
            }
        }
    }
}

bool FieldOverlays::ready() const {
    const auto valid = [](const auto& texture) { return texture && texture->id > 0 && texture->width > 0; };
    const auto buttonReady = [&](const Button& button) {
        return std::all_of(button.texture.begin(), button.texture.end(), valid);
    };
    return std::all_of(frame_.begin(), frame_.end(), valid) &&
        std::all_of(simpleFrame_.begin(), simpleFrame_.end(), valid) &&
        std::all_of(minimizedFrame_.begin(), minimizedFrame_.end(), valid) &&
        std::all_of(questFrame_.begin(), questFrame_.end(), valid) &&
        valid(player_.texture) && valid(npc_.texture) && valid(portal_.texture) &&
        valid(footholdLine_) && valid(ropeLine_) && buttonReady(simpleMode_) &&
        buttonReady(normalMode_) && buttonReady(minimize_) && buttonReady(maximize_);
}

Rectangle FieldOverlays::mapPanel() const {
    const auto width = mode_ == MapMode::simple ? 270.0f : 224.0f;
    const auto height = mode_ == MapMode::simple ? 150.0f : mode_ == MapMode::minimized ? 20.0f : 152.0f;
    return {4, 4, width, height};
}
Rectangle FieldOverlays::questPanel() const {
    const auto map = mapPanel();
    return {map.x, minimap ? map.y + map.height + 30.0f : 190.0f, 180, 66};
}
bool FieldOverlays::contains(Vector2 cursor) const {
    return (minimap && CheckCollisionPointRec(cursor, mapPanel())) ||
        (quest && CheckCollisionPointRec(cursor, questPanel()));
}

bool FieldOverlays::pointer(Vector2 cursor, bool pressed) {
    if (!minimap || !pressed) return minimap && CheckCollisionPointRec(cursor, mapPanel());
    const auto area = mapPanel();
    const auto choose = [&](const Button& button, float x, float y) {
        const auto& texture = button.texture[0];
        return texture && CheckCollisionPointRec(cursor,
            {x, y, static_cast<float>(texture->width), static_cast<float>(texture->height)});
    };
    auto changed = false;
    if (mode_ == MapMode::minimized) {
        if (choose(maximize_, area.x + area.width - 18, area.y + 4)) {
            mode_ = MapMode::normal;
            changed = true;
        }
    } else {
        if (choose(minimize_, area.x + area.width - 18, area.y + 4)) {
            mode_ = MapMode::minimized;
            changed = true;
        } else if (mode_ == MapMode::normal &&
                   choose(simpleMode_, area.x + area.width - 70, area.y + area.height - 16)) {
            mode_ = MapMode::simple;
            changed = true;
        } else if (mode_ == MapMode::simple &&
                   choose(normalMode_, area.x + area.width - 70, area.y + area.height - 16)) {
            mode_ = MapMode::normal;
            changed = true;
        }
    }
#ifndef OTONO_PRODUCTION_CLIENT
    if (changed && save_)
        save_->storeServerSetting("minimap_mode", mode_ == MapMode::simple ? 1 : mode_ == MapMode::minimized ? 2 : 0);
#endif
    return CheckCollisionPointRec(cursor, area);
}

void FieldOverlays::draw(const Field& field, Point player, std::span<const MobSnapshot> mobs,
                         std::span<const std::string> objectives,
                         const std::vector<FieldActor>* authoritativeNpcs) const {
    (void)mobs; // The supplied minimap marker set has no mob icon.
    if (!ready()) return;
    if (minimap) {
        const auto area = mapPanel();
        const auto drawButton = [&](const Button& button, float x, float y) {
            const auto hover = CheckCollisionPointRec(GetMousePosition(),
                {x, y, static_cast<float>(button.texture[0]->width), static_cast<float>(button.texture[0]->height)});
            const auto index = hover ? 1u : 0u;
            paint(button.texture[index], {x, y, static_cast<float>(button.texture[index]->width),
                static_cast<float>(button.texture[index]->height)});
        };
        const auto title = streetName_.empty() ? mapName_ : streetName_ + (mapName_.empty() ? "" : ":" + mapName_);
        const auto titledId = title + (mapId_.empty() ? "" : " (" + mapId_ + ")");
        if (mode_ == MapMode::minimized) {
            const std::array<float, 4> x{area.x, area.x + 64, area.x + area.width - 64, area.x + area.width};
            for (std::size_t col = 0; col < 3; ++col)
                paint(minimizedFrame_[col], {x[col], area.y, x[col + 1] - x[col], area.height});
            DrawText(titledId.c_str(), static_cast<int>(area.x + 7), static_cast<int>(area.y + 5), 10, RAYWHITE);
            drawButton(maximize_, area.x + area.width - 18, area.y + 4);
        } else {
            const auto& chrome = mode_ == MapMode::simple ? simpleFrame_ : frame_;
            const std::array<float, 4> y{area.y, area.y + 27, area.y + area.height - 27, area.y + area.height};
            for (std::size_t row = 0; row < 3; ++row) {
                const auto side = row == 1 ? 9.0f : 64.0f;
                const std::array<float, 4> x{area.x, area.x + side, area.x + area.width - side, area.x + area.width};
                for (std::size_t col = 0; col < 3; ++col)
                    paint(chrome[row * 3 + col], {x[col], y[row], x[col + 1] - x[col], y[row + 1] - y[row]});
            }
            paint(simpleFrame_[4], {area.x + 9, area.y + 27, area.width - 18, area.height - 54});
            if (mode_ == MapMode::simple)
                DrawText(titledId.c_str(), static_cast<int>(area.x + 7), static_cast<int>(area.y + 5), 10, RAYWHITE);
            else {
                if (mapMark_) paint(mapMark_, {area.x + 10, area.y + 31,
                    static_cast<float>(mapMark_->width), static_cast<float>(mapMark_->height)});
                DrawText(streetName_.c_str(), static_cast<int>(area.x + 47), static_cast<int>(area.y + 32), 10, RAYWHITE);
                DrawText((mapName_ + (mapId_.empty() ? "" : " (" + mapId_ + ")")).c_str(),
                    static_cast<int>(area.x + 47), static_cast<int>(area.y + 47), 10, RAYWHITE);
            }
            drawButton(minimize_, area.x + area.width - 18, area.y + 4);
            drawButton(mode_ == MapMode::normal ? simpleMode_ : normalMode_,
                area.x + area.width - 70, area.y + area.height - 16);
        }

        if (mode_ == MapMode::normal && image_ && worldWidth_ > 0 && worldHeight_ > 0) {
            const auto scale = std::min(202.0f / image_->width, 64.0f / image_->height);
            const auto width = static_cast<float>(image_->width) * scale;
            const auto height = static_cast<float>(image_->height) * scale;
            const Rectangle map{area.x + (area.width - width) / 2, area.y + 59 + (64 - height) / 2, width, height};
            paint(image_, map);
            const auto marker = [&](Point point, const Marker& icon) {
                const auto u = (point.x + centerX_) / worldWidth_;
                const auto v = (point.y + centerY_) / worldHeight_;
                if (u < 0 || u > 1 || v < 0 || v > 1) return;
                const Vector2 at{static_cast<float>(map.x + u * map.width),
                    static_cast<float>(map.y + v * map.height)};
                DrawTextureV(*icon.texture, {at.x - icon.origin.x, at.y - icon.origin.y}, WHITE);
            };
            for (const auto& portal : field.portals)
                if (portal.targetMap >= 0 && portal.targetMap != 999999999)
                    marker(portal.position, portal_);
            const auto& actors = authoritativeNpcs ? *authoritativeNpcs : field.actors;
            for (const auto& actor : actors) if (actor.npc && !actor.hidden) marker(actor.position, npc_);
            marker(player, player_);
        } else if (mode_ == MapMode::normal) {
            DrawText("No archived minimap", static_cast<int>(area.x + 30), static_cast<int>(area.y + 56), 14, RAYWHITE);
        } else if (mode_ == MapMode::simple) {
            const Rectangle map{area.x + 14, area.y + 29, area.width - 28, area.height - 54};
            const auto convert = [&](Point point) {
                const auto u = std::clamp((point.x + centerX_) / std::max(1.0, worldWidth_), 0.0, 1.0);
                const auto v = std::clamp((point.y + centerY_) / std::max(1.0, worldHeight_), 0.0, 1.0);
                return Vector2{map.x + static_cast<float>(u) * map.width,
                    map.y + static_cast<float>(v) * map.height};
            };
            for (const auto& segment : field.footholds) {
                if (segment.left.x >= segment.right.x) continue;
                const auto from = convert(segment.left);
                const auto to = convert(segment.right);
                const auto length = std::hypot(to.x - from.x, to.y - from.y);
                const auto angle = std::atan2(to.y - from.y, to.x - from.x) * 180.0f / PI;
                DrawTexturePro(*footholdLine_, {0, 0, static_cast<float>(footholdLine_->width),
                    static_cast<float>(footholdLine_->height)},
                    {from.x, from.y, length, static_cast<float>(footholdLine_->height)},
                    {0, static_cast<float>(footholdLine_->height) / 2}, angle, WHITE);
            }
            for (const auto& ladder : field.ladders) {
                const auto top = convert({ladder.x, ladder.top});
                const auto bottom = convert({ladder.x, ladder.bottom});
                DrawTexturePro(*ropeLine_, {0, 0, static_cast<float>(ropeLine_->width),
                    static_cast<float>(ropeLine_->height)},
                    {top.x, top.y, static_cast<float>(ropeLine_->width), bottom.y - top.y},
                    {static_cast<float>(ropeLine_->width) / 2, 0}, 0, WHITE);
            }
            const auto marker = [&](Point point, const Marker& icon) {
                const auto at = convert(point);
                DrawTextureV(*icon.texture, {at.x - icon.origin.x, at.y - icon.origin.y}, WHITE);
            };
            for (const auto& portal : field.portals)
                if (portal.targetMap >= 0 && portal.targetMap != 999999999)
                    marker(portal.position, portal_);
            const auto& actors = authoritativeNpcs ? *authoritativeNpcs : field.actors;
            for (const auto& actor : actors) if (actor.npc && !actor.hidden) marker(actor.position, npc_);
            marker(player, player_);
        }
    }
    if (quest) {
        const auto area = questPanel();
        paint(questFrame_[0], {area.x, area.y, area.width, 25});
        paint(questFrame_[1], {area.x, area.y + 25, area.width, area.height - 30});
        paint(questFrame_[2], {area.x, area.y + area.height - 5, area.width, 5});
        const auto tracked = std::min<std::size_t>(5, (objectives.size() + 1) / 2);
        const auto heading = "Quest Helper (" + std::to_string(tracked) + "/5)";
        DrawText(heading.c_str(), static_cast<int>(area.x + 7), static_cast<int>(area.y + 6), 10, RAYWHITE);
        BeginScissorMode(static_cast<int>(area.x + 5), static_cast<int>(area.y + 25),
            static_cast<int>(area.width - 10), static_cast<int>(area.height - 30));
        if (objectives.empty()) DrawText("No tracked quests", static_cast<int>(area.x + 8),
            static_cast<int>(area.y + 30), 10, RAYWHITE);
        for (std::size_t i = 0; i < objectives.size() && i < 2; ++i)
            DrawText(objectives[i].c_str(), static_cast<int>(area.x + 8),
                static_cast<int>(area.y + 29 + static_cast<float>(i) * 16), 10, RAYWHITE);
        EndScissorMode();
    }
}
}
