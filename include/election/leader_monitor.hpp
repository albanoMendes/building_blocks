#pragma once

#include <chrono>

struct LeaderMonitorConfig {
    int timeout_ms = 3500;          // tempo sem mensagens do líder para suspeita
    int startup_grace_ms = 5000;    // tolerância após início da corrida
};

class LeaderMonitor {
public:
    using Clock = std::chrono::steady_clock;

    explicit LeaderMonitor(LeaderMonitorConfig cfg = {})
        : cfg_(cfg),
          last_leader_msg_(Clock::now()),
          race_start_time_(Clock::now()) {}

    void markLeaderMessage() {
        last_leader_msg_ = Clock::now();
    }

    void markRaceStarted() {
        race_started_ = true;
        race_start_time_ = Clock::now();
        last_leader_msg_ = Clock::now();
    }

    void markLeaderChanged() {
        last_leader_msg_ = Clock::now();
    }

    bool canTriggerElection(bool is_leader, bool election_in_progress, bool race_finished) const {
        if (is_leader) return false;
        if (election_in_progress) return false;
        if (race_finished) return false;
        if (!race_started_) return false;

        auto now = Clock::now();
        auto grace =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - race_start_time_).count();
        if (grace < cfg_.startup_grace_ms) return false;

        auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last_leader_msg_).count();
        return elapsed >= cfg_.timeout_ms;
    }

    long elapsedSinceLeaderMs() const {
        auto now = Clock::now();
        return std::chrono::duration_cast<std::chrono::milliseconds>(now - last_leader_msg_).count();
    }

private:
    LeaderMonitorConfig cfg_;
    Clock::time_point last_leader_msg_;
    Clock::time_point race_start_time_;
    bool race_started_ = false;
};