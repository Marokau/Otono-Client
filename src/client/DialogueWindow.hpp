#pragma once
#include "net/InMemoryTransport.hpp"
#include "wz/WzTextureCache.hpp"
#include <array>
namespace archive {
class DialogueWindow {
public:
    explicit DialogueWindow(const std::filesystem::path& uiArchive);
    void npc(const std::filesystem::path& npcArchive, std::string id, std::string name);
    void open(DialoguePrompt prompt) { prompt_ = std::move(prompt); pressed_.reset(); menuSelection_ = 1; }
    void close() { prompt_.reset(); pressed_.reset(); }
    bool open() const { return prompt_.has_value(); }
    bool ready() const;
    bool pointer(Vector2 mouse, bool pressed, bool released, ITransport& transport);
    void draw(Vector2 mouse) const;
private:
    struct Sprite { wz::WzTextureCache::Handle texture; Vector2 origin; };
    struct Button { std::array<Sprite, 3> state; };
    Sprite load(const wz::WzImage&, std::string_view);
    Button button(const wz::WzImage&, std::string_view);
    Rectangle panel() const;
    Rectangle buttonArea(std::size_t) const;
    void paint(const Sprite&, Rectangle) const;
    wz::WzTextureCache cache_;
    std::array<Sprite, 3> frame_;
    Sprite divider_, namePlate_;
    std::array<Button, 6> buttons_;
    struct PortraitFrame { Sprite sprite; double endMs{}; };
    std::vector<PortraitFrame> portrait_;
    std::string npcName_;
    std::optional<DialoguePrompt> prompt_;
    std::optional<std::size_t> pressed_;
    int menuSelection_{1};
};
}
