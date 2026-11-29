#include "physics/ServerMovement.hpp"

#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() try {
    archive::Player initial;
    initial.position = {10, 20};
    initial.ground = 3;
    archive::ServerMovementState state(initial);

    auto predicted = initial;
    predicted.position = {40, 20};
    predicted.vx = 120;
    state.updatePrediction(predicted);
    require(state.authoritative().position.x == 10,
        "prediction changed authoritative position");
    const auto pending = state.pendingMovement();
    require(pending && pending->from.position.x == 10 && pending->to.position.x == 40,
        "predicted movement was not queued separately");
    state.markMovementSent();
    require(!state.pendingMovement(), "sent movement remained pending");

    archive::Player corrected = initial;
    corrected.position = {12, 20};
    state.applyAuthoritativePosition(corrected);
    require(state.authoritative().position.x == 12 && state.predicted().position.x == 40,
        "authoritative correction overwrote local prediction");

    archive::PlayerVitals vitals = initial.vitals;
    vitals.hp = 7;
    state.applyAuthoritativeVitals(vitals);
    require(state.authoritative().vitals.hp == 7 && state.predicted().vitals.hp == 7,
        "server vitals were not propagated to the prediction view");

    state.reset(corrected);
    require(state.authoritative().position.x == 12 && state.predicted().position.x == 12 &&
        !state.pendingMovement(), "field reset did not discard stale prediction");
    std::cout << "server movement prediction and authority remain separate\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
