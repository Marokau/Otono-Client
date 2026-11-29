#pragma once

#include "WzReader.hpp"

#include <string_view>
#include <variant>

namespace wz {

struct WzDirectory;

class WzImageEntry {
public:
    const std::string& name() const { return name_; }

private:
    friend class WzArchive;
    std::string name_;
    std::uint32_t offset_ = 0;
    std::uint32_t size_ = 0;
};

struct WzDirectory {
    std::string name;
    std::vector<WzDirectory> directories;
    std::vector<WzImageEntry> images;
    const WzImageEntry* image(std::string_view path) const;
};

struct Vector2D { std::int32_t x, y; };
struct Uol { std::string path; };
struct Sound {
    std::int32_t durationMs;
    std::vector<std::uint8_t> header;
    std::vector<std::uint8_t> data;
};

struct Canvas {
    std::int32_t width, height;
    std::uint32_t format;
    std::vector<std::uint8_t> compressed;
    std::vector<std::uint8_t> rgba() const;
};

struct Property {
    using Value = std::variant<std::monostate, std::int64_t, float, double, std::string,
        Vector2D, Canvas, Sound, Uol, std::vector<Vector2D>>;
    std::string name;
    Value value;
    std::vector<Property> children;
    const Property* child(std::string_view name) const;
};

class WzImage {
public:
    Property root;
    // Resolve slash-separated paths and IMG-local UOLs. Missing paths and cycles return nullptr.
    const Property* find(std::string_view path) const;
};

class WzArchive {
public:
    explicit WzArchive(std::filesystem::path file, unsigned version,
                       Encryption encryption = Encryption::gms);
    const Header& header() const { return header_; }
    const WzDirectory& root() const { return root_; }
    WzImage loadImage(std::string_view path) const;

private:
    WzDirectory readDirectory(WzReader& reader, std::string name, unsigned depth);
    std::filesystem::path file_;
    Encryption encryption_;
    Header header_;
    std::uint32_t hash_;
    WzDirectory root_;
    std::size_t entriesRemaining_ = 1'000'000;
};

}
