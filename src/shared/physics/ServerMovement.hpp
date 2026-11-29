#pragma once

#include "Field.hpp"

#include <optional>

namespace archive {

// The server-backed client keeps the locally simulated player separate from
// the last state supplied by the server.  Movement packets are emitted from
// the prediction, while authoritative state is only replaced by an explicit
// server update (field entry/warp, or a future correction packet).
struct PredictedMovement {
    Player from;
    Player to;
};

class ServerMovementState {
public:
    explicit ServerMovementState(Player initial = {});

    // A field entry is an authoritative reset.  It starts a fresh prediction
    // generation and drops any movement accumulated for the previous field.
    void reset(Player authoritative);

    // Updates only the locally simulated state.  This is intentionally not an
    // acknowledgement: the channel does not echo a user's own UserMove.
    void updatePrediction(Player predicted) { predicted_ = predicted; }

    // Applies server-owned vitals without granting the local simulation
    // authority over position or movement state.
    void applyAuthoritativeVitals(PlayerVitals vitals);

    // Keeps the predicted position intact while recording a server correction.
    // Reconciliation policy belongs to the caller because knockback and
    // forced movement have different gameplay presentation requirements.
    void applyAuthoritativePosition(Player authoritative);

    const Player& authoritative() const { return authoritative_; }
    const Player& predicted() const { return predicted_; }

    std::optional<PredictedMovement> pendingMovement() const;
    void markMovementSent();

private:
    Player authoritative_{};
    Player predicted_{};
    Player lastSent_{};
};

}  // namespace archive
