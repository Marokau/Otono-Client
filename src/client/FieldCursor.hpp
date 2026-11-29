#pragma once

#include "wz/WzTextureCache.hpp"

#include <array>

namespace archive {

class FieldCursor {
public:
    explicit FieldCursor(const std::filesystem::path& archive);
    struct Input {
        bool hover{};
        bool leftDown{};
        bool carryingWorldObject{};
    };
    void draw(Vector2 position, Input input, double now) const;
    void drawPointer(bool hover = false, bool carryingWorldObject = false) const;

private:
    struct Frame {
        wz::WzTextureCache::Handle texture;
        Vector2 origin;
        double end;
    };
    wz::WzTextureCache cache_;
    enum class State { idle, hover, push, carry };
    Frame idle_, push_;
    std::array<Frame, 2> hover_;
    std::array<Frame, 4> carry_;
    mutable State state_{State::idle};
    mutable double stateStarted_{};
};

}
