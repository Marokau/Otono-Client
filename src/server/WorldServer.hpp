#pragma once

#include "MobLoop.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <functional>

namespace archive {

class WorldServer {
public:
    struct CombatServices {
        std::function<std::optional<std::int32_t>(std::string_view)> rollDrop;
        std::function<bool(std::int32_t)> pickup;
    };
    WorldServer(const Field& field, ITransport& transport, const wz::WzArchive* archive = nullptr,
                std::filesystem::path mobFile = {}, PlayerVitals vitals = {}, CombatServices services = {},
                std::filesystem::path skillFile = {})
        : simulation_(std::make_unique<Simulation>(field, vitals)), transport_(transport), archive_(archive), field_(&field), mobFile_(std::move(mobFile)), services_(std::move(services)) {
        if (!mobFile_.empty()) mobs_ = std::make_unique<MobLoop>(mobFile_, field);
        if (!skillFile.empty()) skills_ = std::make_unique<SkillCatalog>(skillFile);
        transport_.publish(simulation_->player());
    }
    void tick() {
        auto input = transport_.receive();
        if (simulation_->player().vitals.hp == 0) {
            input = {};
            recovery_ += Simulation::stepSeconds;
            if (recovery_ >= 2.0) {
                simulation_->recover();
                recovery_ = 0;
            }
        }
        if (!input.usePortal || !transition()) simulation_->tick(input);
        if (input.horizontal) facingRight_ = input.horizontal > 0;
        if (mobs_ && (input.attack || input.skill)) {
            const bool usable = !input.skill || simulation_->spendMp(3);
            if (usable) {
                const auto* hitbox = input.skill && skills_ && skills_->firstAttack() ? &*skills_->firstAttack() : nullptr;
                const auto hit = mobs_->attack(simulation_->player().position, facingRight_, input.skill, hitbox);
                if (hit.defeated) {
                    simulation_->gainExperience(5);
                    if (services_.rollDrop) if (const auto item = services_.rollDrop(hit.species))
                        drops_.push_back({nextDrop_++, *item, hit.position});
                }
            }
        }
        if (mobs_ && simulation_->player().vitals.hp > 0) {
            simulation_->damage(mobs_->tick(simulation_->player().position, transport_));
            if (simulation_->player().vitals.hp == 0) recovery_ = 0;
        } else if (mobs_) mobs_->tick(simulation_->player().position, transport_);
        if (input.pickup) {
            const auto player = simulation_->player().position;
            const auto drop = std::ranges::find_if(drops_, [&](const auto& candidate) {
                return std::hypot(candidate.position.x - player.x, candidate.position.y - player.y) <= 40;
            });
            if (drop != drops_.end() && (!services_.pickup || services_.pickup(drop->itemId))) drops_.erase(drop);
        }
        for (auto& drop : drops_) drop.age += Simulation::stepSeconds;
        transport_.publishDrops(drops_);
        transport_.publish(simulation_->player());
    }
    bool restore(Point position) {
        const auto accepted = simulation_->restore(position);
        transport_.publish(simulation_->player());
        return accepted;
    }
    void applyAuthoritativeVitals(PlayerVitals vitals) {
        simulation_->setVitals(vitals);
        transport_.publish(simulation_->player());
    }
    void reloadField(const Field& field, Point position, PlayerVitals vitals) {
        field_ = &field;
        simulation_ = std::make_unique<Simulation>(field, vitals);
        mobs_ = mobFile_.empty() ? nullptr : std::make_unique<MobLoop>(mobFile_, field);
        drops_.clear();
        transport_.publishDrops({});
        simulation_->restore(position);
        transport_.publishZone({{}, simulation_->player().position});
        transport_.publish(simulation_->player());
    }
    const Field& field() const { return *field_; }
    const MobCatalog* mobCatalog() const { return mobs_ ? &mobs_->catalog() : nullptr; }
private:
    bool transition() {
        if (!archive_) return false;
        const auto position = simulation_->player().position;
        const Portal* entry = nullptr;
        double distance = 32;
        for (const auto& portal : field_->portals) {
            if (portal.type == 0 || portal.targetName.empty() || portal.targetMap >= 999999999) continue;
            const auto candidate = std::hypot(portal.position.x - position.x, portal.position.y - position.y);
            if (candidate < distance) {
                entry = &portal;
                distance = candidate;
            }
        }
        if (!entry) return false;

        auto digits = std::to_string(entry->targetMap);
        digits.insert(0, 9 - digits.size(), '0');
        const auto image = "Map/Map" + digits.substr(0, 1) + "/" + digits + ".img";
        if (!archive_->root().image(image)) return false;
        auto target = std::make_unique<Field>(Field::read(*archive_, image));
        const auto portal = std::find_if(target->portals.begin(), target->portals.end(),
            [&](const Portal& candidate) { return candidate.name == entry->targetName; });
        if (portal == target->portals.end()) return false;
        auto spawned = std::make_unique<Simulation>(*target, simulation_->player().vitals);
        if (!spawned->restore(portal->position)) return false;

        auto updatedMobs = mobFile_.empty() ? nullptr : std::make_unique<MobLoop>(mobFile_, *target);
        mobs_ = std::move(updatedMobs);
        drops_.clear();
        transport_.publishDrops({});
        simulation_ = std::move(spawned);
        field_ = target.get();
        zone_ = std::move(target);
        transport_.publishZone({image, simulation_->player().position});
        return true;
    }

    std::unique_ptr<Simulation> simulation_;
    ITransport& transport_;
    const wz::WzArchive* archive_;
    const Field* field_;
    std::unique_ptr<Field> zone_;
    std::filesystem::path mobFile_;
    std::unique_ptr<MobLoop> mobs_;
    std::unique_ptr<SkillCatalog> skills_;
    CombatServices services_;
    std::vector<DropSnapshot> drops_;
    std::uint64_t nextDrop_{1};
    bool facingRight_{true};
    double recovery_{};
};

}
