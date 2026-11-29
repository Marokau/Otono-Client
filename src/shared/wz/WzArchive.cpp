#include "WzArchive.hpp"

#include <algorithm>
#include <limits>
#include <span>
#include <unordered_map>
#include <zlib.h>

namespace wz {
namespace {

using Byte = std::uint8_t;
using Int = std::int32_t;

std::string_view popComponent(std::string_view& path) {
    const auto slash = path.find('/');
    const auto component = path.substr(0, slash);
    path.remove_prefix(slash == path.npos ? path.size() : slash + 1);
    return component;
}

std::size_t count(WzReader& reader) {
    const auto value = reader.compressed<Int>();
    if (value < 0 || value > 1'000'000 || static_cast<std::uint64_t>(value) > reader.remaining())
        throw Error("Invalid WZ entry count");
    return static_cast<std::size_t>(value);
}

bool zlibHeader(std::span<const Byte> data) {
    return data.size() >= 2 && (data[0] & 15) == 8 && (data[0] >> 4) <= 7 && !(data[1] & 32)
        && (256 * data[0] + data[1]) % 31 == 0;
}

std::vector<Byte> canvasStream(WzReader& reader, std::size_t size) {
    auto data = reader.bytes(size);
    if (zlibHeader(data)) return data;

    std::vector<Byte> decrypted;
    std::span<const Byte> blocks(data);
    while (!blocks.empty()) {
        if (blocks.size() < 4) throw Error("Truncated WZ canvas block header");
        const auto length = std::uint32_t{blocks[0]} | (std::uint32_t{blocks[1]} << 8)
            | (std::uint32_t{blocks[2]} << 16) | (std::uint32_t{blocks[3]} << 24);
        blocks = blocks.subspan(4);
        if (!length || length > blocks.size()) throw Error("Invalid WZ canvas block length");
        for (std::size_t i = 0; i < length; ++i)
            decrypted.push_back(blocks[i] ^ reader.keyByte(i));
        blocks = blocks.subspan(length);
    }
    if (!zlibHeader(decrypted)) throw Error("Missing WZ canvas zlib header");
    return decrypted;
}

class ImageParser {
public:
    ImageParser(WzReader& reader, std::uint64_t start) : reader_(reader), start_(start) {}

    void extended(Property& property, std::uint64_t end, unsigned depth) {
        if (depth > 128) throw Error("WZ property tree is too deep");
        const auto type = reader_.stringBlock(start_);
        if (type == "Property") {
            reader_.skip(2);
            list(property, end, depth);
        } else if (type == "Shape2D#Vector2D") {
            property.value = Vector2D{reader_.compressed<Int>(), reader_.compressed<Int>()};
        } else if (type == "Shape2D#Convex2D") {
            std::vector<Vector2D> points;
            const auto size = count(reader_);
            for (std::size_t i = 0; i < size; ++i) {
                Property point;
                extended(point, end, depth + 1);
                const auto* vector = std::get_if<Vector2D>(&point.value);
                if (!vector) throw Error("Invalid WZ convex point");
                points.push_back(*vector);
            }
            property.value = std::move(points);
        } else if (type == "UOL") {
            reader_.skip(1);
            property.value = Uol{reader_.stringBlock(start_)};
        } else if (type == "Canvas") {
            reader_.skip(1);
            const auto hasProperties = reader_.little<Byte>();
            if (hasProperties == 1) {
                reader_.skip(2);
                list(property, end, depth);
            } else if (hasProperties != 0) {
                throw Error("Invalid WZ canvas property flag");
            }
            Canvas canvas{};
            canvas.width = reader_.compressed<Int>();
            canvas.height = reader_.compressed<Int>();
            const auto format = reader_.compressed<Int>();
            canvas.format = static_cast<std::uint32_t>(format) + reader_.little<Byte>();
            reader_.skip(4);
            const auto length = reader_.little<Int>();
            if (canvas.width <= 0 || canvas.height <= 0 || format < 0 || length < 1 ||
                reader_.position() > end || static_cast<std::uint64_t>(length) > end - reader_.position())
                throw Error("Invalid WZ canvas dimensions or length");
            reader_.skip(1);
            canvas.compressed = canvasStream(reader_, static_cast<std::size_t>(length - 1));
            property.value = std::move(canvas);
        } else if (type == "Sound_DX8") {
            const auto version = reader_.little<Byte>();
            if (version == 1 && reader_.little<Byte>() == 1) {
                reader_.skip(2);
                list(property, end, depth);
            }
            const auto size = reader_.compressed<Int>();
            const auto duration = reader_.compressed<Int>();
            if (size < 0 || duration < 0 || reader_.position() > end ||
                static_cast<std::uint64_t>(size) > end - reader_.position())
                throw Error("Invalid WZ sound length");
            auto header = reader_.bytes(static_cast<std::size_t>(end - reader_.position() - size));
            property.value = Sound{duration, std::move(header), reader_.bytes(static_cast<std::size_t>(size))};
        } else {
            throw Error("Unsupported WZ extended property: " + type);
        }
        if (reader_.position() > end) throw Error("WZ property exceeds its bounds");
    }

private:
    void list(Property& parent, std::uint64_t end, unsigned depth) {
        const auto size = count(reader_);
        for (std::size_t i = 0; i < size; ++i) {
            if (reader_.position() >= end) throw Error("Truncated WZ property list");
            Property child;
            child.name = reader_.stringBlock(start_);
            switch (reader_.little<Byte>()) {
            case 0: break;
            case 2: case 11: child.value = std::int64_t{reader_.little<std::int16_t>()}; break;
            case 3: case 19: child.value = std::int64_t{reader_.compressed<Int>()}; break;
            case 4: child.value = reader_.compressed<float>(); break;
            case 5: child.value = reader_.little<double>(); break;
            case 8: child.value = reader_.stringBlock(start_); break;
            case 9: {
                const auto length = reader_.little<std::uint32_t>();
                const auto childEnd = reader_.position() + length;
                if (childEnd > end) throw Error("Invalid WZ extended property length");
                extended(child, childEnd, depth + 1);
                if (reader_.position() != childEnd)
                    throw Error("WZ extended property has trailing data: " + child.name);
                break;
            }
            case 20: child.value = reader_.compressed<std::int64_t>(); break;
            default: throw Error("Unsupported WZ property tag: " + child.name);
            }
            parent.children.push_back(std::move(child));
        }
    }

    WzReader& reader_;
    std::uint64_t start_;
};

}

std::vector<Byte> Canvas::rgba() const {
    if (width <= 0 || height <= 0) throw Error("Invalid WZ canvas dimensions");
    const auto pixels = std::uint64_t{static_cast<std::uint32_t>(width)} * static_cast<std::uint32_t>(height);
    if (pixels > 64 * 1024 * 1024) throw Error("WZ canvas exceeds the pixel limit");
    if (format != 1 && format != 2 && format != 513)
        throw Error("Unsupported WZ canvas pixel format: " + std::to_string(format));

    const auto rawSize = static_cast<std::size_t>(pixels) * (format == 2 ? 4 : 2);
    std::vector<Byte> raw(rawSize + 1);
    if (!zlibHeader(compressed) || compressed.size() - 2 > std::numeric_limits<uInt>::max())
        throw Error("Invalid WZ canvas zlib stream");
    // Classic WZ canvases may stop after Z_SYNC_FLUSH with no Adler-32
    // trailer. Accept that block ending only after decoding exactly one canvas.
    z_stream stream{};
    stream.next_in = const_cast<Byte*>(compressed.data() + 2);
    stream.avail_in = static_cast<uInt>(compressed.size() - 2);
    stream.next_out = raw.data();
    stream.avail_out = static_cast<uInt>(raw.size());
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) throw Error("Cannot initialize WZ canvas inflater");
    const auto result = inflate(&stream, Z_FINISH);
    constexpr std::array<Byte, 4> flushMarker{0, 0, 0xff, 0xff};
    const bool syncFlushed = result == Z_BUF_ERROR && !stream.avail_in &&
        compressed.size() >= 2 + flushMarker.size() &&
        std::equal(flushMarker.rbegin(), flushMarker.rend(), compressed.rbegin());
    const auto decoded = stream.total_out;
    inflateEnd(&stream);
    if ((result != Z_STREAM_END && !syncFlushed) || decoded != rawSize)
        throw Error("WZ canvas DEFLATE stream failed or returned the wrong size");
    std::vector<Byte> output(static_cast<std::size_t>(pixels) * 4);
    for (std::size_t i = 0; i < output.size(); i += 4) {
        if (format == 2) {
            output[i] = raw[i + 2];
            output[i + 1] = raw[i + 1];
            output[i + 2] = raw[i];
            output[i + 3] = raw[i + 3];
            continue;
        }
        const unsigned packed = raw[i / 2] | (unsigned{raw[i / 2 + 1]} << 8);
        if (format == 1) {
            output[i] = static_cast<Byte>(((packed >> 8) & 15) * 17);
            output[i + 1] = static_cast<Byte>(((packed >> 4) & 15) * 17);
            output[i + 2] = static_cast<Byte>((packed & 15) * 17);
            output[i + 3] = static_cast<Byte>((packed >> 12) * 17);
        } else {
            output[i] = static_cast<Byte>((packed >> 11) * 255 / 31);
            output[i + 1] = static_cast<Byte>(((packed >> 5) & 63) * 255 / 63);
            output[i + 2] = static_cast<Byte>((packed & 31) * 255 / 31);
            output[i + 3] = 255;
        }
    }
    return output;
}

const WzImageEntry* WzDirectory::image(std::string_view path) const {
    const auto* directory = this;
    while (!path.empty()) {
        const auto component = popComponent(path);
        if (path.empty()) {
            for (const auto& entry : directory->images)
                if (entry.name() == component) return &entry;
            return nullptr;
        }
        const auto& subdirs = directory->directories;
        const auto match = std::find_if(subdirs.begin(), subdirs.end(),
            [component](const auto& entry) { return entry.name == component; });
        if (match == subdirs.end()) return nullptr;
        directory = &*match;
    }
    return nullptr;
}

const Property* Property::child(std::string_view childName) const {
    for (const auto& entry : children)
        if (entry.name == childName) return &entry;
    return nullptr;
}

const Property* WzImage::find(std::string_view path) const {
    struct PathFrame {
        std::string_view remaining;
        const Property* link;
    };
    using PropertyPath = std::vector<const Property*>;
    PropertyPath nodes{&root};
    std::vector<PathFrame> frames{{path, nullptr}};
    // A link has one physical parent. Cache its resolved path within this lookup.
    // An empty cache entry denotes a link whose target is still being resolved.
    std::unordered_map<const Property*, PropertyPath> targets;
    while (!frames.empty()) {
        auto& frame = frames.back();
        if (frame.remaining.empty()) {
            if (frame.link) targets.at(frame.link) = nodes;
            frames.pop_back();
            continue;
        }
        const auto component = popComponent(frame.remaining);
        if (component.empty() || component == ".") continue;
        if (component == "..") {
            if (nodes.size() == 1) return nullptr;
            nodes.pop_back();
            continue;
        }

        const auto* child = nodes.back()->child(component);
        if (!child) return nullptr;
        const auto* link = std::get_if<Uol>(&child->value);
        if (!link) {
            nodes.push_back(child);
            continue;
        }
        if (link->path.empty()) return nullptr;
        const auto [target, inserted] = targets.try_emplace(child);
        if (!inserted) {
            if (target->second.empty()) return nullptr;
            nodes = target->second;
            continue;
        }
        if (link->path.front() == '/') nodes.resize(1);
        frames.push_back({link->path, child});
    }
    return nodes.back();
}

WzArchive::WzArchive(std::filesystem::path file, unsigned version, Encryption encryption)
    : file_(std::filesystem::absolute(file)), encryption_(encryption), hash_(WzReader::versionHash(version)) {
    WzReader reader(file_, encryption_);
    header_ = reader.header();
    if (header_.versionCheck != WzReader::versionCheck(hash_))
        throw Error("WZ version hash does not match the PKG1 header");
    root_ = readDirectory(reader, file_.filename().string(), 0);
}

WzDirectory WzArchive::readDirectory(WzReader& reader, std::string name, unsigned depth) {
    if (depth > 128) throw Error("WZ directory tree is too deep");
    const auto size = count(reader);
    if (size > entriesRemaining_) throw Error("WZ directory entry limit exceeded");
    entriesRemaining_ -= size;

    WzDirectory result{std::move(name), {}, {}};
    std::vector<WzImageEntry> directories;
    const auto rootStart = std::uint64_t{header_.dataStart} + 2;
    for (std::size_t i = 0; i < size; ++i) {
        auto type = reader.little<Byte>();
        if (type == 1) {
            reader.skip(10);
            continue;
        }
        WzImageEntry entry;
        if (type == 2) {
            const auto nameOffset = std::uint64_t{header_.dataStart} + reader.little<std::uint32_t>();
            if (nameOffset < rootStart) throw Error("Invalid WZ directory name offset");
            const auto saved = reader.position();
            reader.seek(nameOffset);
            type = reader.little<Byte>();
            entry.name_ = reader.string();
            reader.seek(saved);
        } else if (type == 3 || type == 4) {
            entry.name_ = reader.string();
        }
        if (type != 3 && type != 4) throw Error("Unsupported WZ directory entry type");
        const auto length = reader.compressed<Int>();
        reader.compressed<Int>(); // Entry checksum.
        entry.offset_ = reader.offset(header_.dataStart, hash_);
        if (entry.offset_ < rootStart || entry.offset_ >= reader.end() || length < 0 ||
            (type == 4 && (!length || static_cast<std::uint32_t>(length) > reader.end() - entry.offset_)))
            throw Error("Invalid WZ directory entry bounds");
        entry.size_ = static_cast<std::uint32_t>(length);
        if (type == 3) directories.push_back(std::move(entry));
        else result.images.push_back(std::move(entry));
    }
    const auto listingEnd = reader.position();
    for (auto& directory : directories) {
        if (directory.offset_ < listingEnd) throw Error("Invalid WZ subdirectory offset");
        reader.seek(directory.offset_);
        result.directories.push_back(readDirectory(reader, std::move(directory.name_), depth + 1));
    }
    return result;
}

WzImage WzArchive::loadImage(std::string_view path) const {
    const auto* entry = root_.image(path);
    if (!entry) throw Error("Missing WZ image: " + std::string(path));
    WzReader reader(file_, encryption_);
    const auto end = std::uint64_t{entry->offset_} + entry->size_;
    reader.restrictTo(entry->offset_, end);
    WzImage image;
    image.root.name = entry->name_;
    ImageParser(reader, entry->offset_).extended(image.root, end, 0);
    return image;
}

}
