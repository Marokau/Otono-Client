#include "wz/WzTextureCache.hpp"

#include <cstring>
#include <iostream>

namespace {

class HiddenWindow {
public:
    HiddenWindow() {
        SetConfigFlags(FLAG_WINDOW_HIDDEN);
        InitWindow(64, 64, "WZ texture verification");
        if (!IsWindowReady()) throw wz::Error("Could not create a Raylib window");
    }
    ~HiddenWindow() { CloseWindow(); }
};

class Readback {
public:
    explicit Readback(Texture2D texture) : image(LoadImageFromTexture(texture)) {
        if (!image.data) throw wz::Error("Could not read the uploaded texture");
    }
    ~Readback() { UnloadImage(image); }
    const Image image;
};

}

int main(int argc, char** argv) try {
    if (argc != 2) throw wz::Error("Expected the path to assets/Map.wz");
    const wz::WzArchive archive(argv[1], 95);
    const auto image = archive.loadImage("Tile/grassySoil.img");
    const auto* sprite = image.find("bsc/0");
    const auto* canvas = sprite ? std::get_if<wz::Canvas>(&sprite->value) : nullptr;
    if (!canvas) throw wz::Error("Expected on-disk test Canvas");
    const auto pixels = canvas->rgba();

    const HiddenWindow window;
    wz::WzTextureCache cache;
    const std::string key = "Map.wz/Tile/grassySoil.img/bsc/0";
    auto texture = cache.load(key, *canvas);
    auto reused = cache.load(key, *canvas);
    if (texture != reused || texture->width != canvas->width || texture->height != canvas->height ||
        texture->format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)
        throw wz::Error("Cached texture did not match the Canvas");

    const std::weak_ptr<const Texture2D> reference = texture;
    texture.reset();
    if (reference.expired()) throw wz::Error("Texture did not survive while a handle still owned it");
    {
        const Readback readback(*reused);
        if (readback.image.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 ||
            readback.image.width != canvas->width || readback.image.height != canvas->height ||
            std::memcmp(readback.image.data, pixels.data(), pixels.size()) != 0)
            throw wz::Error("Raylib texture readback did not match the decoded RGBA pixels");
    }
    reused.reset();
    if (!reference.expired()) throw wz::Error("The cache retained a released texture");
    cache.discardExpired();
    if (!cache.load(key, *canvas)->id) throw wz::Error("Released texture could not be reloaded");
    std::cout << "Verified WZ texture upload, readback, reuse, and release\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
