#pragma once

#include "physics/Field.hpp"

#include <memory>

namespace archive {

// Client-side presentation prediction only. Gameplay outcomes and persistent
// state are supplied by the remote server.
class ClientFieldSimulation {
public:
    ClientFieldSimulation(const Field& field, PlayerVitals vitals)
        : simulation_(std::make_unique<Simulation>(field, vitals)) {}

    void tick(Input input) { simulation_->tick(input); }
    bool restore(Point position) { return simulation_->restore(position); }
    void applyAuthoritativeVitals(PlayerVitals vitals) { simulation_->setVitals(vitals); }
    void reloadField(const Field& field, Point position, PlayerVitals vitals) {
        simulation_ = std::make_unique<Simulation>(field, vitals);
        simulation_->restore(position);
    }
    const Player& player() const { return simulation_->player(); }

private:
    std::unique_ptr<Simulation> simulation_;
};

}
