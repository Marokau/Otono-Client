#pragma once

#include "physics/Field.hpp"

#include <optional>

namespace archive {

struct NpcDetails {
    std::string name;
    std::string role;
};

class FieldGuide {
public:
    explicit FieldGuide(const Field& field) : field_(field) {}
    void loadNames(const std::filesystem::path& stringArchive);
    const FieldActor* nearby(Point position) const;
    NpcDetails details(const FieldActor& npc) const;
private:
    const Field& field_;
    std::optional<wz::WzImage> names_;
};

}
