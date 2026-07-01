#pragma once

#include <string>
#include <vector>

struct SkaterState {
    std::string name;
    double distance = 0.0;
    double speed = 0.0;
    bool finished = false;
    int finish_position = 0;
};

struct ReplicatedRaceState {
    int leader_node_id = 1;
    int term = 1;
    int tick = 0;
    bool race_started = false;
    bool race_finished = false;
    std::vector<SkaterState> ranking;
};

class ReplicatedStateTracker {
public:
    bool shouldApply(const ReplicatedRaceState& incoming) const {
        if (incoming.term < applied_.term) return false;
        if (incoming.term == applied_.term && incoming.tick < applied_.tick) return false;
        return true;
    }

    bool apply(const ReplicatedRaceState& incoming) {
        if (!shouldApply(incoming)) return false;
        applied_ = incoming;
        has_state_ = true;
        return true;
    }

    const ReplicatedRaceState& current() const {
        return applied_;
    }

    bool hasState() const {
        return has_state_;
    }

private:
    ReplicatedRaceState applied_{};
    bool has_state_ = false;
};