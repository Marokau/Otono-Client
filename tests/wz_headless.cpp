#include "wz/WzArchive.hpp"

#include <filesystem>
#include <iostream>
#include <zlib.h>

namespace {

std::size_t footholdCount(const wz::WzImage& map) {
    const auto* foothold = map.find("foothold");
    if (!foothold) throw wz::Error("Missing map foothold hierarchy");

    std::size_t segments = 0;
    for (const auto& layer : foothold->children)
        for (const auto& group : layer.children)
            for (const auto& segment : group.children) {
                for (const auto* coordinate : {"x1", "y1", "x2", "y2"}) {
                    const auto* value = segment.child(coordinate);
                    if (!value || !std::holds_alternative<std::int64_t>(value->value))
                        throw wz::Error("Invalid foothold coordinates");
                }
                ++segments;
            }
    return segments;
}

void checkPixelFormat(std::uint32_t format, const std::vector<std::uint8_t>& packed,
                      const std::vector<std::uint8_t>& expected) {
    // These are channel conversion test vectors, independent of archive art.
    const auto size = static_cast<uLong>(packed.size());
    uLongf compressedSize = compressBound(size);
    wz::Canvas canvas{1, 1, format, std::vector<std::uint8_t>(compressedSize)};
    if (compress(canvas.compressed.data(), &compressedSize, packed.data(), size) != Z_OK)
        throw wz::Error("Could not compress the channel conversion test vector");
    canvas.compressed.resize(compressedSize);
    if (canvas.rgba() != expected)
        throw wz::Error("Unexpected RGBA channel conversion for Canvas format " + std::to_string(format));
}

void checkLinks() {
    wz::WzImage image{{"link-test.img", {}, {
        {"bsc", {}, {{"0", std::int64_t{42}, {}}}},
        {"nested", {}, {
            {"branch", {}, {
                {"relative", wz::Uol{"../../bsc/0"}, {}},
                {"absolute", wz::Uol{"/bsc"}, {}},
                {"cycle", wz::Uol{"../cycle"}, {}},
                {"outside", wz::Uol{"../../../bsc"}, {}},
            }},
            {"chained", wz::Uol{"branch/relative"}, {}},
            {"cycle", wz::Uol{"branch/cycle"}, {}},
            {"missing", wz::Uol{"../missing"}, {}},
        }},
        {"nested-alias", wz::Uol{"nested"}, {}},
    }}};
    for (int i = 0; i < 200; ++i) {
        const auto next = i == 199 ? "nested-alias/chained" : "link" + std::to_string(i + 1);
        image.root.children.push_back({"link" + std::to_string(i), wz::Uol{next}, {}});
    }

    const auto* target = image.root.child("bsc")->child("0");
    for (const auto path : {"nested/branch/relative", "nested-alias/chained",
            "nested/branch/absolute/0", "nested-alias/../nested-alias/chained", "link0"}) {
        if (image.find(path) != target)
            throw wz::Error("WZ UOL resolution failed: " + std::string(path));
    }
    for (const auto path : {"nested/cycle", "nested/missing", "nested/branch/outside"}) {
        if (image.find(path)) throw wz::Error("Resolved an invalid WZ UOL: " + std::string(path));
    }
}

}

int main(int argc, char** argv) try {
    if (argc != 2) throw wz::Error("Expected the path to assets/Map.wz");
    const std::filesystem::path file(argv[1]);
    const wz::WzArchive archive(file, 95);

    bool rejectedWrongVersion = false;
    try {
        const wz::WzArchive wrongVersion(file, 94);
    } catch (const wz::Error& error) {
        rejectedWrongVersion = std::string_view(error.what()).find("version hash") != std::string_view::npos;
    }
    if (!rejectedWrongVersion) throw wz::Error("Incorrect archive version was not rejected");

    const auto tile = archive.loadImage("Tile/grassySoil.img");
    const auto* property = tile.find("bsc/0");
    const auto* sprite = property ? std::get_if<wz::Canvas>(&property->value) : nullptr;
    if (!sprite || sprite->width != 90 || sprite->height != 60)
        throw wz::Error("Unexpected dimensions for Tile/grassySoil.img/bsc/0");
    const auto pixels = sprite->rgba();
    if (pixels.size() != 90 * 60 * 4) throw wz::Error("Unexpected RGBA byte count");
    bool hasVisiblePixel = false;
    for (std::size_t i = 3; i < pixels.size(); i += 4)
        hasVisiblePixel |= pixels[i] != 0;
    if (!hasVisiblePixel) throw wz::Error("Decoded sprite is fully transparent");

    const auto map = archive.loadImage("Map/Map0/000010000.img");
    const auto segments = footholdCount(map);
    if (segments != 83) throw wz::Error("Unexpected foothold count: " + std::to_string(segments));
    const auto effects = archive.loadImage("Effect.img");
    const auto* effectGroup = effects.find("event/5th/start");
    const auto* alias = effectGroup ? effectGroup->child("10") : nullptr;
    const auto* link = alias ? std::get_if<wz::Uol>(&alias->value) : nullptr;
    const auto* target = effects.find("event/5th/start/5");
    if (!link || link->path != "5" || !target || effects.find("event/5th/start/10") != target)
        throw wz::Error("Could not decode and resolve the real effect UOL");
    checkPixelFormat(1, {0xa3, 0xc5}, {85, 170, 51, 204});
    checkPixelFormat(2, {24, 64, 112, 200}, {112, 64, 24, 200});
    checkPixelFormat(513, {0x07, 0xfc}, {255, 129, 57, 255});
    checkLinks();

    std::cout << "Tile/grassySoil.img/bsc/0: " << sprite->width << "x" << sprite->height
              << " RGBA; Map/Map0/000010000.img: " << segments << " footholds\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
