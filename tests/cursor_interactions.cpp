#include "FieldCursor.hpp"

#include <cstring>
#include <iostream>

namespace {

void verify(const std::filesystem::path& file) {
    const archive::FieldCursor cursor(file);
    const auto image = wz::WzArchive(file, 95).loadImage("Basic.img");
    wz::WzTextureCache cache;
    constexpr int size = 64;
    const auto target = LoadRenderTexture(size * 2, size);
    if (!target.id) throw wz::Error("Could not allocate cursor test surface");

    // Compare the live state machine and the expected archived frame side by side.
    const auto check = [&](double now, archive::FieldCursor::Input input, const char* path) {
        const auto* node = image.find(path);
        if (!node || !node->child("origin")) throw wz::Error(path);
        const auto origin = std::get<wz::Vector2D>(node->child("origin")->value);
        const auto texture = cache.load(path, std::get<wz::Canvas>(node->value));
        if (!texture->id || texture->width <= 0 || texture->height <= 0) throw wz::Error(path);
        const Vector2 pointer{static_cast<float>(15 + static_cast<int>(now * 9) % 12), 21};
        BeginTextureMode(target);
        ClearBackground(BLACK);
        cursor.draw(pointer, input, now);
        DrawTextureV(*texture, {size + pointer.x - static_cast<float>(origin.x),
            pointer.y - static_cast<float>(origin.y)}, WHITE);
        EndTextureMode();
        auto pixels = LoadImageFromTexture(target.texture);
        if (!pixels.data || pixels.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)
            throw wz::Error("Could not read cursor test surface");
        const auto* row = static_cast<const unsigned char*>(pixels.data);
        bool equal = true;
        for (int y = 0; y < size; ++y, row += size * 8) {
            if (std::memcmp(row, row + size * 4, size * 4) != 0) equal = false;
        }
        UnloadImage(pixels);
        if (!equal) throw wz::Error(std::string("Cursor mismatch at ") + std::to_string(now) + "s: " + path);
    };

    check(0.0, {}, "Cursor/0/0");
    check(1.0, {.hover = true}, "Cursor/1/0");
    check(1.49, {.hover = true}, "Cursor/1/0");
    check(1.50, {.hover = true}, "Cursor/1/1");
    check(2.0, {.hover = true}, "Cursor/1/0");
    check(2.1, {.hover = true, .leftDown = true}, "Cursor/12/0");
    check(2.8, {.leftDown = true}, "Cursor/12/0");
    check(2.9, {.hover = true}, "Cursor/1/0");
    check(3.0, {.leftDown = true}, "Cursor/12/0");
    check(3.1, {}, "Cursor/0/0");
    const archive::FieldCursor::Input drag{.leftDown = true, .carryingWorldObject = true};
    check(4.0, drag, "Cursor/5/0");
    check(4.26, drag, "Cursor/5/1");
    check(4.36, drag, "Cursor/5/2");
    check(4.56, drag, "Cursor/5/3");
    check(4.66, drag, "Cursor/5/0");
    check(4.7, {.hover = true, .carryingWorldObject = true}, "Cursor/1/0");
    UnloadRenderTexture(target);
}

}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(128, 64, "Archive cursor test");
    try {
        verify(argv[1]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        CloseWindow();
        return 1;
    }
    CloseWindow();
    return 0;
}
