#pragma once
#include <algorithm>
#include <cmath>
#include <raylib.h>

namespace archive {
struct EntryViewport {
    float scale;
    Vector2 offset;


    static EntryViewport current() {
        const auto width = static_cast<float>(GetScreenWidth());
        const auto height = static_cast<float>(GetScreenHeight());
        const auto scale = std::min(width / 800, height / 600);
        return {scale, {(width - 800 * scale) / 2, (height - 600 * scale) / 2}};
    }
    Rectangle screen(Rectangle logical) const {
        return {offset.x + logical.x * scale, offset.y + logical.y * scale,
            logical.width * scale, logical.height * scale};
    }
    Vector2 point(Vector2 logical) const {
        return {offset.x + logical.x * scale, offset.y + logical.y * scale};
    }
    Rectangle asset(Rectangle nativeBounds, Vector2 logicalAnchor, Vector2 nativeAnchor = {}) const {
        const auto anchor = point(logicalAnchor);
        const auto x = anchor.x + (nativeBounds.x - nativeAnchor.x) * scale;
        const auto y = anchor.y + (nativeBounds.y - nativeAnchor.y) * scale;
        const auto left = std::round(x), top = std::round(y);
        return {left, top, std::round(x + nativeBounds.width * scale) - left,
            std::round(y + nativeBounds.height * scale) - top};
    }
    void drawAsset(Texture2D texture, Rectangle bounds, Color tint = WHITE) const {
        DrawTexturePro(texture, {0, 0, static_cast<float>(texture.width), static_cast<float>(texture.height)},
            bounds, {}, 0, tint);
    }
    Vector2 logical(Vector2 pointer) const {
        return scale > 0 ? Vector2{(pointer.x - offset.x) / scale, (pointer.y - offset.y) / scale} : Vector2{};
    }
    void text(const char* label, int x, int y, int size, Color color) const {
        DrawText(label, static_cast<int>(offset.x + x * scale), static_cast<int>(offset.y + y * scale),
            std::max(1, static_cast<int>(size * scale)), color);
    }
    void texture(Texture2D texture, Rectangle logical, Color tint = WHITE) const {
        DrawTexturePro(texture, {0, 0, static_cast<float>(texture.width), static_cast<float>(texture.height)},
            screen(logical), {}, 0, tint);
    }
};
}
