#include "race/race_state_internal.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace dsr::race {
namespace {

double track_position_for_node(int node_id) {
    if (node_id <= 0) {
        return 0.0;
    }
    return static_cast<double>(node_id * 25);
}

std::string emoji_for_node(int node_id) {
    switch (node_id) {
        case 1: return "🔵";
        case 2: return "🟢";
        case 3: return "🟣";
        case 4: return "🟡";
        case 5: return "🔴";
        default: return "⚪";
    }
}

void refresh_last_rank_positions(std::vector<Skater>& skaters) {
    std::vector<Skater> ranking = skaters;
    std::stable_sort(
        ranking.begin(),
        ranking.end(),
        [](const Skater& a, const Skater& b) {
            if (a.finished != b.finished) {
                return a.finished && !b.finished;
            }
            if (a.finished && b.finished && a.finish_tick != b.finish_tick) {
                return a.finish_tick < b.finish_tick;
            }
            if (a.distance_m != b.distance_m) {
                return a.distance_m > b.distance_m;
            }
            return a.skater_id < b.skater_id;
        });

    for (std::size_t i = 0; i < ranking.size(); ++i) {
        for (auto& skater : skaters) {
            if (skater.skater_id == ranking[i].skater_id) {
                skater.last_rank_position = static_cast<int>(i + 1);
                break;
            }
        }
    }
}

void refresh_last_flag_indexes(RaceState& state) {
    for (auto& skater : state.skaters) {
        int last_crossed_flag_index = -1;
        for (std::size_t i = 0; i < state.node_flags.size(); ++i) {
            if (skater.distance_m >= state.node_flags[i].position_m) {
                last_crossed_flag_index = static_cast<int>(i);
            }
        }
        skater.last_flag_index = last_crossed_flag_index;
    }
}

} // namespace

const char* bool_to_cstr(bool value) {
    return value ? "true" : "false";
}

std::uint64_t now_ms() {
    const auto now = std::chrono::steady_clock::now();
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

    return static_cast<std::uint64_t>(elapsed);
}

std::string format_seconds(double seconds) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << seconds << "s";
    return oss.str();
}

void print_separator() {
    std::cout << "--------------------------------------------------\n";
}

const Skater* find_skater_const(const RaceState& state, int skater_id) {
    const auto it = std::find_if(
        state.skaters.begin(),
        state.skaters.end(),
        [skater_id](const Skater& skater) {
            return skater.skater_id == skater_id;
        });

    return it != state.skaters.end() ? &(*it) : nullptr;
}

Skater* find_skater_mutable(RaceState& state, int skater_id) {
    const auto it = std::find_if(
        state.skaters.begin(),
        state.skaters.end(),
        [skater_id](const Skater& skater) {
            return skater.skater_id == skater_id;
        });

    return it != state.skaters.end() ? &(*it) : nullptr;
}

const NodeFlag* find_flag_by_node_id(const RaceState& state, int node_id) {
    const auto it = std::find_if(
        state.node_flags.begin(),
        state.node_flags.end(),
        [node_id](const NodeFlag& flag) {
            return flag.node_id == node_id;
        });

    return it != state.node_flags.end() ? &(*it) : nullptr;
}

const NodeFlag* find_node_flag_for_index(const RaceState& state, int index) {
    if (index < 0 || index >= static_cast<int>(state.node_flags.size())) {
        return nullptr;
    }

    return &state.node_flags[static_cast<std::size_t>(index)];
}

const NodePresence* find_node_presence(const RaceState& state, int node_id) {
    const auto it = std::find_if(
        state.known_nodes.begin(),
        state.known_nodes.end(),
        [node_id](const NodePresence& node) {
            return node.node_id == node_id;
        });

    return it != state.known_nodes.end() ? &(*it) : nullptr;
}

const NodePresence* current_leader_presence(const RaceState& state) {
    return find_node_presence(state, state.leader_node_id);
}

bool has_known_node(const RaceState& state, int node_id) {
    return find_node_presence(state, node_id) != nullptr;
}

void upsert_node_presence(
    RaceState& state,
    int node_id,
    double track_position_m,
    std::uint64_t startup_sequence,
    std::uint64_t startup_time_ms,
    bool active) {
    auto it = std::find_if(
        state.known_nodes.begin(),
        state.known_nodes.end(),
        [node_id](const NodePresence& node) {
            return node.node_id == node_id;
        });

    if (it != state.known_nodes.end()) {
        it->track_position_m = track_position_m;
        it->startup_sequence = startup_sequence;
        it->startup_time_ms = startup_time_ms;
        it->active = active;
        return;
    }

    NodePresence presence;
    presence.node_id = node_id;
    presence.track_position_m = track_position_m;
    presence.startup_sequence = startup_sequence;
    presence.startup_time_ms = startup_time_ms;
    presence.active = active;
    state.known_nodes.push_back(std::move(presence));
}

bool candidate_should_replace_leader(
    const NodePresence& current_leader,
    const NodePresence& challenger) {
    if (!challenger.active && current_leader.active) {
        return false;
    }

    if (challenger.active && !current_leader.active) {
        return true;
    }

    if (challenger.track_position_m > current_leader.track_position_m) {
        return true;
    }

    if (challenger.track_position_m < current_leader.track_position_m) {
        return false;
    }

    if (challenger.startup_sequence > current_leader.startup_sequence) {
        return true;
    }

    if (challenger.startup_sequence < current_leader.startup_sequence) {
        return false;
    }

    if (challenger.startup_time_ms > current_leader.startup_time_ms) {
        return true;
    }

    if (challenger.startup_time_ms < current_leader.startup_time_ms) {
        return false;
    }

    return challenger.node_id > current_leader.node_id;
}

bool recompute_leader_from_known_nodes(RaceState& state) {
    const NodePresence* best = nullptr;

    for (const auto& node : state.known_nodes) {
        if (!node.active) {
            continue;
        }

        if (best == nullptr || candidate_should_replace_leader(*best, node)) {
            best = &node;
        }
    }

    const int previous_leader = state.leader_node_id;

    if (best == nullptr) {
        state.leader_node_id = 0;
        state.is_leader = false;
        return previous_leader != 0;
    }

    state.leader_node_id = best->node_id;
    state.is_leader = (state.leader_node_id == state.local_node_id);
    return previous_leader != state.leader_node_id;
}

bool evaluate_leader_on_node_join(
    RaceState& state,
    int joining_node_id,
    double joining_track_position_m,
    std::uint64_t joining_startup_sequence,
    std::uint64_t joining_startup_time_ms) {
    upsert_node_presence(
        state,
        joining_node_id,
        joining_track_position_m,
        joining_startup_sequence,
        joining_startup_time_ms,
        true);

    return recompute_leader_from_known_nodes(state);
}

std::vector<Skater> get_ranking_snapshot(const RaceState& state) {
    std::vector<Skater> ranking = state.skaters;

    std::stable_sort(
        ranking.begin(),
        ranking.end(),
        [](const Skater& a, const Skater& b) {
            if (a.finished != b.finished) {
                return a.finished && !b.finished;
            }
            if (a.finished && b.finished && a.finish_tick != b.finish_tick) {
                return a.finish_tick < b.finish_tick;
            }
            if (a.distance_m != b.distance_m) {
                return a.distance_m > b.distance_m;
            }
            return a.skater_id < b.skater_id;
        });

    return ranking;
}

bool all_skaters_finished(const RaceState& state) {
    return std::all_of(
        state.skaters.begin(),
        state.skaters.end(),
        [](const Skater& skater) {
            return skater.finished;
        });
}

double elapsed_race_time_seconds(const RaceState& state, int skater_id) {
    const auto it = state.finish_times_ms.find(skater_id);
    if (it != state.finish_times_ms.end()) {
        return static_cast<double>(it->second) / 1000.0;
    }

    const Skater* skater = find_skater_const(state, skater_id);
    if (skater != nullptr) {
        return skater->finish_time_seconds;
    }

    return 0.0;
}

nlohmann::json node_presence_to_json(const NodePresence& presence) {
    return nlohmann::json{
        {"node_id", presence.node_id},
        {"track_position_m", presence.track_position_m},
        {"startup_sequence", presence.startup_sequence},
        {"startup_time_ms", presence.startup_time_ms},
        {"active", presence.active}
    };
}

NodePresence node_presence_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        throw std::runtime_error("Invalid node presence: JSON root must be an object");
    }

    NodePresence presence;
    presence.node_id = value.value("node_id", 0);
    presence.track_position_m = value.value("track_position_m", 0.0);
    presence.startup_sequence = value.value("startup_sequence", static_cast<std::uint64_t>(0));
    presence.startup_time_ms = value.value("startup_time_ms", static_cast<std::uint64_t>(0));
    presence.active = value.value("active", true);
    return presence;
}

void print_skater_flag_progress_block(const RaceState& state) {
    std::cout << "[SKATER_FLAG_PROGRESS]\n";
    std::cout << "    local_node_id: " << state.local_node_id << "\n";

    for (const auto& skater : state.skaters) {
        const NodeFlag* next_flag = find_node_flag_for_index(state, skater.last_flag_index + 1);

        std::cout << "    skater: " << skater.name
                  << ", distance_m: " << std::fixed << std::setprecision(2)
                  << skater.distance_m
                  << ", last_flag_index: " << skater.last_flag_index;

        if (next_flag != nullptr) {
            std::cout << ", next_flag_node_id: " << next_flag->node_id
                      << ", next_flag_position_m: " << std::fixed << std::setprecision(2)
                      << next_flag->position_m
                      << ", next_flag_emoji: " << next_flag->emoji;
        } else {
            std::cout << ", next_flag_node_id: none"
                      << ", next_flag_position_m: none"
                      << ", next_flag_emoji: none";
        }

        std::cout << "\n";
    }

    print_separator();
}

RaceState create_initial_race_state(
    int local_node_id,
    bool is_leader,
    int expected_nodes,
    double race_length_m,
    const std::vector<dsr::node::PeerAddress>& peers) {
    RaceState state;
    state.local_node_id = local_node_id;
    state.is_leader = is_leader;
    state.leader_node_id = is_leader ? local_node_id : 0;
    state.term = 1;
    state.election_id = 0;
    state.election_initiator_node_id = local_node_id;
    state.election_cause = "bootstrap";
    state.election_in_progress = false;
    state.received_ok = false;

    state.allow_rejoin_as_leader = false;
    state.suppress_rejoin_triggered_election = true;
    state.local_track_position_m = track_position_for_node(local_node_id);
    state.local_startup_sequence = static_cast<std::uint64_t>(local_node_id);
    state.local_startup_time_ms = now_ms();
    state.race_started = false;
    state.race_finished = false;
    state.snapshot_in_progress = false;
    state.leader_alive = true;
    state.replication_ok = true;
    state.election_in_progress = false;
    state.received_ok = false;
    state.expected_nodes = expected_nodes;
    state.all_nodes_ready = false;
    state.tick = 0;
    state.race_length_m = race_length_m;
    state.last_leader_message_ms = 0;
    state.leader_monitoring_enabled = false;
    state.race_start_time_ms = 0;
    state.peers = peers;

    upsert_node_presence(
        state,
        local_node_id,
        state.local_track_position_m,
        state.local_startup_sequence,
        state.local_startup_time_ms,
        true);

    for (int node_id = 1; node_id <= expected_nodes; ++node_id) {
        NodeFlag flag;
        flag.node_id = node_id;
        flag.position_m = track_position_for_node(node_id);
        flag.emoji = emoji_for_node(node_id);
        state.node_flags.push_back(std::move(flag));
    }

    state.skaters.push_back(create_skater(1, "Skater_1"));
    state.skaters.push_back(create_skater(2, "Skater_2"));
    state.skaters.push_back(create_skater(3, "Skater_3"));

    refresh_last_flag_indexes(state);
    refresh_last_rank_positions(state.skaters);

    state.last_snapshot = SnapshotData{};
    state.has_snapshot = false;

    state.demo_failure_enabled = true;
    state.demo_failure_armed = false;
    state.demo_failure_active = false;
    state.demo_failure_done = false;
    state.demo_rejoin_sent = false;
    state.demo_failure_start_tick = -1;
    state.demo_failure_duration_ticks = 3;
    state.demo_failure_start_tick = -1;
    state.demo_failure_target_node_id = state.leader_node_id;

    return state;
}

} // namespace dsr::race