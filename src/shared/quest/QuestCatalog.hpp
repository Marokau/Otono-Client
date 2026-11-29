#pragma once

#include "wz/WzArchive.hpp"

#include <optional>

namespace archive {

struct QuestDefinition {
    std::int32_t id{}, startNpc{}, endNpc{}, minimumLevel{1}, rewardItem{}, rewardQuantity{};
    std::optional<std::pair<std::int32_t, std::int32_t>> prerequisite;
    std::vector<std::pair<std::int32_t, std::int32_t>> completionItems;
    std::vector<std::pair<std::int32_t, std::int32_t>> completionMobs;
    std::vector<std::string> opening, completion;
    bool startScript{}, endScript{}, supported{};
    std::string unsupportedReason;
};

class QuestCatalog {
public:
    explicit QuestCatalog(const std::filesystem::path&, const std::filesystem::path& strings = {});
    std::optional<QuestDefinition> definition(std::int32_t) const;
    std::vector<std::int32_t> questsStartingAt(std::int32_t npc) const;
    std::string name(std::int32_t id) const;
    std::string objective(std::int32_t id, std::uint8_t state) const;

private:
    wz::WzImage check_, say_, act_;
    std::optional<wz::WzImage> names_;
};

}
