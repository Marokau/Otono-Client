#include "KeyConfig.hpp"

#include <algorithm>
#include <charconv>

namespace archive {
namespace {
constexpr std::array<const char*, 20> labels{
    "Move left", "Move right", "Climb up", "Climb down", "Jump", "Reset position",
    "Use portal", "Save position", "Inventory", "Inspect NPC", "Key settings", "Minimap", "Quest tracker", "Equipment", "Stats", "Skills", "Quest log", "Attack", "Combat skill", "Pick up"
};
constexpr std::array<int, labels.size()> keys{
    KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_LEFT_ALT, KEY_R, KEY_ENTER, KEY_F5, KEY_I, KEY_E, KEY_K, KEY_M, KEY_Q, KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_Z, KEY_X, KEY_C
};

std::string name(int key) {
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) return std::string(1, static_cast<char>(key));
    if (key >= KEY_F1 && key <= KEY_F12) return "F" + std::to_string(key - KEY_F1 + 1);
    switch (key) {
    case KEY_LEFT: return "Left";
    case KEY_RIGHT: return "Right";
    case KEY_UP: return "Up";
    case KEY_DOWN: return "Down";
    case KEY_ENTER: return "Enter";
    case KEY_SPACE: return "Space";
    case KEY_LEFT_ALT: return "Alt";
    default: return key ? std::to_string(key) : "-";
    }
}

Vector2 origin() {
    return {static_cast<float>(std::max(10, (GetScreenWidth() - 622) / 2)),
        static_cast<float>(std::max(90, (GetScreenHeight() - 460) / 2))};
}
constexpr std::array<int, 54> boardKeys{
    KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT, KEY_NINE, KEY_ZERO,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8,
    KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T, KEY_Y, KEY_U, KEY_I, KEY_O, KEY_P,
    KEY_F9, KEY_F10, KEY_F11, KEY_F12, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN,
    KEY_A, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K, KEY_L,
    KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M, KEY_LEFT_ALT, KEY_ENTER
};
Rectangle keySlot(std::size_t i) {
    const auto at = origin();
    return {at.x + 7 + static_cast<float>(i % 18) * 34,
        at.y + 269 + static_cast<float>(i / 18) * 34, 29, 29};
}
Vector2 actionAt(std::size_t i) {
    const auto at = origin();
    return {at.x + 23 + (i >= 9 ? 293.0f : 0.0f), at.y + 55 + static_cast<float>(i >= 9 ? i - 9 : i) * 16};
}
Rectangle buttonAt(std::size_t i) {
    const auto at = origin();
    return {at.x + 30 + static_cast<float>(i) * 77, at.y + 385, i == 2 ? 57.0f : 40.0f, 16};
}

}

std::vector<KeyBinding> KeyConfig::defaults() {
    std::vector<KeyBinding> result;
    for (std::size_t i = 0; i < keys.size(); ++i) result.push_back({keys[i], 0, static_cast<int>(i + 1)});
    return result;
}

KeyConfig::KeyConfig(const std::filesystem::path& assets)
    : bindings_(defaults()) {
    for (auto binding : defaults()) {
        const auto present = std::find_if(bindings_.begin(), bindings_.end(), [&](const KeyBinding& saved) {
            return saved.kind == 0 && saved.value == binding.value;
        });
        if (present != bindings_.end()) continue;
        const auto used = [&](int candidate) {
            return std::any_of(bindings_.begin(), bindings_.end(), [candidate](const KeyBinding& item) {
                return item.key == candidate;
            });
        };
        if (used(binding.key)) {
            for (int candidate = KEY_F6; candidate <= KEY_F12; ++candidate) {
                if (!used(candidate)) { binding.key = candidate; break; }
            }
        }
        if (!used(binding.key)) bindings_.push_back(binding);
    }
    const auto file = assets / "UI.wz";
    if (!std::filesystem::exists(file)) return;
    const wz::WzArchive archive(file, 95);
    const auto ui = archive.loadImage("UIWindow2.img");
    auto load = [&](const std::string& path) {
        const auto* node = ui.find("KeyConfig/" + path);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) throw wz::Error("Missing key configuration texture: " + path);
        Widget widget{cache_.load(path, *canvas)};
        if (const auto* anchor = node->child("origin"))
            if (const auto* point = std::get_if<wz::Vector2D>(&anchor->value))
                widget.origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
        return widget;
    };
    board_ = load("backgrnd");
    constexpr std::array<const char*, 4> states{"normal", "mouseOver", "pressed", "disabled"};
    for (std::size_t i = 0; i < states.size(); ++i) {
        const auto path = "/" + std::string(states[i]) + "/0";
        apply_[i] = load("BtOK" + path);
        cancel_[i] = load("BtCancel" + path);
        reset_[i] = load("BtDefault" + path);
    }
}

#ifndef OTONO_PRODUCTION_CLIENT
KeyConfig::KeyConfig(const std::filesystem::path& assets, SaveGame& save, std::int64_t character)
    : KeyConfig(assets) {
    save_ = &save;
    character_ = character;
    bindings_ = save.keyBindings(character);
    for (auto binding : defaults()) {
        const auto present = std::find_if(bindings_.begin(), bindings_.end(), [&](const KeyBinding& saved) {
            return saved.kind == 0 && saved.value == binding.value;
        });
        if (present == bindings_.end()) bindings_.push_back(binding);
    }
}

KeyConfig::KeyConfig(const std::filesystem::path& assets, SaveGame& save, std::string scope)
    : KeyConfig(assets, save, std::int64_t{}) {
    character_ = 0;
    scope_ = std::move(scope);
    bindings_ = save.clientKeyBindings(scope_);
    for (auto binding : defaults()) {
        const auto present = std::find_if(bindings_.begin(), bindings_.end(), [&](const KeyBinding& saved) {
            return saved.kind == 0 && saved.value == binding.value;
        });
        const auto used = [&](int candidate) {
            return std::any_of(bindings_.begin(), bindings_.end(), [candidate](const KeyBinding& item) {
                return item.key == candidate;
            });
        };
        if (present != bindings_.end()) continue;
        if (used(binding.key)) {
            for (int candidate = KEY_F6; candidate <= KEY_F12; ++candidate) {
                if (!used(candidate)) { binding.key = candidate; break; }
            }
        }
        if (!used(binding.key)) bindings_.push_back(binding);
    }
}
#endif

bool KeyConfig::ready() const {
    const auto valid = [](const Widget& widget) {
        return widget.texture && widget.texture->id > 0 && widget.texture->width > 0;
    };
    return valid(board_) && std::all_of(apply_.begin(), apply_.end(), valid) &&
        std::all_of(cancel_.begin(), cancel_.end(), valid) && std::all_of(reset_.begin(), reset_.end(), valid);
}

int KeyConfig::keyFor(Action action) const {
    const auto found = std::find_if(bindings_.begin(), bindings_.end(), [action](const KeyBinding& binding) {
        return binding.kind == 0 && binding.value == static_cast<int>(action);
    });
    return found == bindings_.end() ? KEY_NULL : found->key;
}

bool KeyConfig::down(Action action) const { return !open_ && IsKeyDown(keyFor(action)); }
bool KeyConfig::pressed(Action action) const { return !open_ && IsKeyPressed(keyFor(action)); }
std::string KeyConfig::keyName(Action action) const { return name(keyFor(action)); }

void KeyConfig::activate() {
    if (!ready()) return;
    draft_ = bindings_;
    open_ = true;
    kind_ = 0;
    waiting_ = false;
    id_.clear();
    feedback_.clear();
    SetExitKey(KEY_NULL);
}

void KeyConfig::close(bool commit) {
    if (commit) {
#ifndef OTONO_PRODUCTION_CLIENT
        if (save_) {
            if (scope_.empty()) save_->storeKeyBindings(character_, draft_);
            else save_->storeClientKeyBindings(scope_, draft_);
        }
#endif
        bindings_ = draft_;
    }
    open_ = false;
    // Closing this overlay must not restore Raylib's default Escape-to-exit
    // behavior; Escape belongs to the active UI layer.
    SetExitKey(KEY_NULL);
}

void KeyConfig::assign(int key) {
    if (key == KEY_ESCAPE || key == KEY_NULL || key > 1024) return;
    int value = static_cast<int>(selected_ + 1);
    if (kind_) {
        const auto parsed = std::from_chars(id_.data(), id_.data() + id_.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != id_.data() + id_.size() || value <= 0) {
            feedback_ = "Enter a positive skill or item ID first";
            waiting_ = false;
            return;
        }
    }
    const auto source = std::find_if(draft_.begin(), draft_.end(), [&](const KeyBinding& binding) {
        return binding.kind == kind_ && binding.value == value;
    });
    const auto target = std::find_if(draft_.begin(), draft_.end(), [key](const KeyBinding& binding) {
        return binding.key == key;
    });
    if (source != draft_.end()) {
        if (target != draft_.end()) std::swap(source->key, target->key);
        else source->key = key;
    } else if (target != draft_.end() && target->kind == 0) {
        feedback_ = "That key has a game action. Move the action first.";
        waiting_ = false;
        return;
    } else if (target != draft_.end()) {
        *target = {key, kind_, value};
    } else {
        draft_.push_back({key, kind_, value});
    }
    feedback_ = "Assigned " + name(key);
    waiting_ = false;
}

void KeyConfig::update() {
    if (IsKeyPressed(KEY_ESCAPE)) { close(false); return; }
    const auto cursor = GetMousePosition();
    const auto cell = [&]() -> int {
        for (std::size_t i = 0; i < boardKeys.size(); ++i)
            if (CheckCollisionPointRec(cursor, keySlot(i))) return boardKeys[i];
        return KEY_NULL;
    };
    if (waiting_) {
        const auto key = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) ? cell() : GetKeyPressed();
        if (key) assign(key);
        return;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        const auto key = cell();
        const auto removed = std::erase_if(draft_, [key](const KeyBinding& binding) {
            return binding.key == key && binding.kind != 0;
        });
        if (removed) feedback_ = "Shortcut removed";
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        for (std::size_t i = 0; i < labels.size(); ++i) {
            const auto at = actionAt(i);
            if (CheckCollisionPointRec(cursor, {at.x, at.y, 267, 21})) {
                while (GetKeyPressed()) {}
                selected_ = i;
                kind_ = 0;
                waiting_ = true;
                return;
            }
        }
        if (CheckCollisionPointRec(cursor, buttonAt(0))) { close(true); return; }
        if (CheckCollisionPointRec(cursor, buttonAt(1))) { close(false); return; }
        if (CheckCollisionPointRec(cursor, buttonAt(2))) { draft_ = defaults(); feedback_ = "Defaults restored"; }
        const auto at = origin();
        if (CheckCollisionPointRec(cursor, {at.x + 23, at.y + 205, 245, 24})) {
            kind_ = kind_ != 1 ? 1 : 2;
            id_.clear();
        }
        if (kind_ && CheckCollisionPointRec(cursor, {at.x + 365, at.y + 205, 190, 24})) {
            while (GetKeyPressed()) {}
            waiting_ = true;
        }
    }
    if (kind_) {
        for (int typed = GetCharPressed(); typed; typed = GetCharPressed())
            if (typed >= '0' && typed <= '9' && id_.size() < 10) id_ += static_cast<char>(typed);
        if (IsKeyPressed(KEY_BACKSPACE) && !id_.empty()) id_.pop_back();
    }
}

void KeyConfig::draw() const {
    const auto at = origin();
    const auto paint = [](const Widget& widget, Vector2 anchor) {
        if (widget.texture) DrawTextureV(*widget.texture, {anchor.x - widget.origin.x, anchor.y - widget.origin.y}, WHITE);
    };
    paint(board_, at);
    DrawText("Click an action, then press a key or click a slot", static_cast<int>(at.x + 23), static_cast<int>(at.y + 33), 14, RAYWHITE);
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const auto point = actionAt(i);
        const auto row = std::find_if(draft_.begin(), draft_.end(), [i](const KeyBinding& binding) {
            return binding.kind == 0 && binding.value == static_cast<int>(i + 1);
        });
        const auto key = row == draft_.end() ? "-" : name(row->key);
        DrawText(TextFormat("%s  [%s]", labels[i], key.c_str()), static_cast<int>(point.x),
            static_cast<int>(point.y), 14, waiting_ && !kind_ && i == selected_ ? GOLD : RAYWHITE);
    }
    DrawText(kind_ == 1 ? "Skill ID (click for items)" : kind_ == 2 ? "Item ID (click for skills)" : "Bind skill or item",
        static_cast<int>(at.x + 23), static_cast<int>(at.y + 208), 14, SKYBLUE);
    if (kind_) {
        DrawText(id_.empty() ? "Type ID" : id_.c_str(), static_cast<int>(at.x + 265), static_cast<int>(at.y + 208), 14, RAYWHITE);
        DrawText("Choose key", static_cast<int>(at.x + 365), static_cast<int>(at.y + 208), 14, SKYBLUE);
    }
    DrawText(waiting_ ? "Press the new key" : feedback_.c_str(), static_cast<int>(at.x + 23),
        static_cast<int>(at.y + 235), 14, GOLD);
    std::string summary;
    for (const auto& binding : draft_) {
        if (!binding.kind) continue;
        const auto item = name(binding.key) + (binding.kind == 1 ? ": skill " : ": item ") + std::to_string(binding.value);
        if (summary.size() + item.size() > 55) continue;
        if (!summary.empty()) summary += "   ";
        summary += item;
    }
    DrawText(summary.c_str(), static_cast<int>(at.x + 23), static_cast<int>(at.y + 247), 13, RAYWHITE);
    for (std::size_t i = 0; i < boardKeys.size(); ++i) {
        const auto slot = keySlot(i);
        const auto key = boardKeys[i];
        const auto found = std::find_if(draft_.begin(), draft_.end(), [key](const KeyBinding& binding) {
            return binding.key == key;
        });
        const auto label = key == KEY_SPACE ? "Spc" : key == KEY_ENTER ? "Ent" : name(key);
        const auto color = found == draft_.end() ? Color{26, 36, 48, 255} :
            found->kind == 0 ? WHITE : GOLD;
        const auto x = static_cast<int>(slot.x + slot.width / 2) - MeasureText(label.c_str(), 11) / 2;
        DrawText(label.c_str(), x, static_cast<int>(slot.y + 9), 11, color);
    }
    const std::array<const Button*, 3> buttons{&apply_, &cancel_, &reset_};
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const auto button = buttonAt(i);
        const bool hover = CheckCollisionPointRec(GetMousePosition(), button);
        const auto state = waiting_ ? 3u : hover ? IsMouseButtonDown(MOUSE_BUTTON_LEFT) ? 2u : 1u : 0u;
        const auto& widget = (*buttons[i])[state];
        paint(widget, {button.x + widget.origin.x, button.y + widget.origin.y});
    }
}

}
