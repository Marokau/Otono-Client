#include "ServerMovement.hpp"

namespace archive {
namespace {

bool different(const Player& left, const Player& right) {
    return left.position.x != right.position.x || left.position.y != right.position.y ||
        left.vx != right.vx || left.vy != right.vy || left.ground != right.ground ||
        left.climbing != right.climbing;
}

}  // namespace

ServerMovementState::ServerMovementState(Player initial)
    : authoritative_(initial), predicted_(initial), lastSent_(initial) {}

void ServerMovementState::reset(Player authoritative) {
    authoritative_ = authoritative;
    predicted_ = authoritative;
    lastSent_ = authoritative;
}

void ServerMovementState::applyAuthoritativeVitals(PlayerVitals vitals) {
    authoritative_.vitals = vitals;
    predicted_.vitals = vitals;
    lastSent_.vitals = vitals;
}

void ServerMovementState::applyAuthoritativePosition(Player authoritative) {
    authoritative_.position = authoritative.position;
    authoritative_.vx = authoritative.vx;
    authoritative_.vy = authoritative.vy;
    authoritative_.ground = authoritative.ground;
    authoritative_.climbing = authoritative.climbing;
}

std::optional<PredictedMovement> ServerMovementState::pendingMovement() const {
    if (!different(lastSent_, predicted_)) return std::nullopt;
    return PredictedMovement{lastSent_, predicted_};
}

void ServerMovementState::markMovementSent() {
    lastSent_ = predicted_;
}

}  // namespace archive
