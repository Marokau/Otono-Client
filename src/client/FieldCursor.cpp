#include "FieldCursor.hpp"

#include <algorithm>
#include <cmath>

namespace archive {

FieldCursor::FieldCursor(const std::filesystem::path& file) {
    const auto image = wz::WzArchive(file, 95).loadImage("Basic.img");
    const auto load = [&](const std::string& path, double previous, bool timed) {
        const auto* node = image.find(path);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) throw wz::Error("Missing cursor Canvas: Basic.img/" + path);
        const auto* origin = node->child("origin");
        const auto* point = origin ? std::get_if<wz::Vector2D>(&origin->value) : nullptr;
        if (!point) throw wz::Error("Missing cursor origin: Basic.img/" + path);
        const auto* delay = node->child("delay");
        const auto* milliseconds = delay ? std::get_if<std::int64_t>(&delay->value) : nullptr;
        if (timed && (!milliseconds || *milliseconds <= 0))
            throw wz::Error("Missing cursor animation delay: Basic.img/" + path);
        return Frame{cache_.load(path, *canvas), {static_cast<float>(point->x), static_cast<float>(point->y)},
            previous + (timed ? static_cast<double>(*milliseconds) / 1000.0 : 0)};
    };
    idle_ = load("Cursor/0/0", 0, false);
    push_ = load("Cursor/12/0", 0, false);
    hover_[0] = load("Cursor/1/0", 0, true);
    hover_[1] = load("Cursor/1/1", hover_[0].end, true);
    double end = 0;
    for (std::size_t i = 0; i < carry_.size(); ++i) {
        carry_[i] = load("Cursor/5/" + std::to_string(i), end, true);
        end = carry_[i].end;
    }
}

void FieldCursor::drawPointer(bool hover, bool carryingWorldObject) const {
    if (IsCursorOnScreen()) {
        draw(GetMousePosition(), {hover, IsMouseButtonDown(MOUSE_BUTTON_LEFT), carryingWorldObject}, GetTime());
    }
}

void FieldCursor::draw(Vector2 position, Input input, double now) const {
    State next = input.hover ? State::hover : State::idle;
    if (input.leftDown) next = input.carryingWorldObject ? State::carry : State::push;
    if (next != state_) {
        state_ = next;
        stateStarted_ = now;
    }

    const auto animated = [&](const auto& frames) -> const Frame& {
        const auto phase = std::fmod(now - stateStarted_, frames.back().end);
        return *std::ranges::upper_bound(frames, phase, {}, &Frame::end);
    };
    const Frame* active = &idle_;
    switch (state_) {
    case State::idle: break;
    case State::hover: active = &animated(hover_); break;
    case State::push: active = &push_; break;
    case State::carry: active = &animated(carry_); break;
    }
    const auto& frame = *active;
    DrawTextureV(*frame.texture, {std::round(position.x) - frame.origin.x,
        std::round(position.y) - frame.origin.y}, WHITE);
}

}
