#pragma once
#include "physics/Field.hpp"

namespace archive {
struct SkillHitbox { Point lt{}, rb{}; std::string source; };
class SkillCatalog {
public:
    explicit SkillCatalog(const std::filesystem::path& file);
    const std::optional<SkillHitbox>& firstAttack() const { return firstAttack_; }
private:
    std::optional<SkillHitbox> firstAttack_;
};
}
