#include "SkillCatalog.hpp"

namespace archive {
namespace {
const wz::Property* attack(const wz::Property& node) {
    if (const auto* common = node.child("common"); common && common->child("lt") && common->child("rb")) return common;
    for (const auto& child : node.children) if (const auto* found = attack(child)) return found;
    return nullptr;
}
}
SkillCatalog::SkillCatalog(const std::filesystem::path& file) {
    if (!std::filesystem::exists(file)) return;
    const wz::WzArchive archive(file, 95);
    for (const auto& entry : archive.root().images) {
        const auto image = archive.loadImage(entry.name());
        const auto* common = attack(image.root);
        if (!common) continue;
        const auto* lt = std::get_if<wz::Vector2D>(&common->child("lt")->value);
        const auto* rb = std::get_if<wz::Vector2D>(&common->child("rb")->value);
        if (!lt || !rb || lt->x == rb->x || lt->y == rb->y) continue;
        firstAttack_ = SkillHitbox{{static_cast<double>(lt->x), static_cast<double>(lt->y)},
            {static_cast<double>(rb->x), static_cast<double>(rb->y)}, entry.name()};
        return;
    }
}
}
