#pragma once

#include "WzArchive.hpp"

#include <map>
#include <memory>
#include <raylib.h>

namespace wz {

// Use on the render thread with a Raylib context that outlives all returned texture handles.
class WzTextureCache {
public:
    using Handle = std::shared_ptr<const Texture2D>;

    // The key identifies a Canvas within the caller's archive set.
    Handle load(const std::string& key, const Canvas& canvas) {
        if (const auto entry = textures_.find(key); entry != textures_.end()) {
            if (auto texture = entry->second.lock()) return texture;
        }

        if (!IsWindowReady()) throw Error("WZ texture upload requires a Raylib window");
        auto rgba = canvas.rgba();
        const Image image{rgba.data(), canvas.width, canvas.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        auto texture = std::unique_ptr<Texture2D, TextureDeleter>(new Texture2D(LoadTextureFromImage(image)));
        if (!texture->id) throw Error("Raylib could not upload WZ texture");
        Handle handle(std::move(texture));
        textures_.insert_or_assign(key, handle);
        return handle;
    }

    void discardExpired() {
        std::erase_if(textures_, [](const auto& entry) { return entry.second.expired(); });
    }

private:
    struct TextureDeleter {
        void operator()(Texture2D* texture) const {
            if (texture->id) UnloadTexture(*texture);
            delete texture;
        }
    };

    std::map<std::string, std::weak_ptr<const Texture2D>> textures_;
};

}
