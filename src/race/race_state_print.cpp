#include "race/race_state_internal.hpp"

#include <cstddef>
#include <iomanip>
#include <iostream>
#include <vector>

namespace dsr::race {

void print_ranking_block(int local_node_id, int tick, const std::vector<Skater>& ranking) {
    std::cout << "[RANKING]\n";
    std::cout << "    local_node_id: " << local_node_id << "\n";
    std::cout << "    tick: " << tick << "\n";

    for (std::size_t i = 0; i < ranking.size(); ++i) {
        const auto& skater = ranking[i];

        std::cout << "    # " << (i + 1) << " : {\n";
        std::cout << "        skater_id: " << skater.skater_id << ",\n";
        std::cout << "        name: " << skater.name << ",\n";
        std::cout << "        distance_m: " << std::fixed << std::setprecision(2)
                  << skater.distance_m << ",\n";
        std::cout << "        base_speed_mps: " << std::fixed << std::setprecision(4)
                  << skater.base_speed_mps << ",\n";
        std::cout << "        current_speed_mps: " << std::fixed << std::setprecision(4)
                  << skater.current_speed_mps << ",\n";
        std::cout << "        finished: " << bool_to_cstr(skater.finished) << ",\n";
        std::cout << "        last_rank_position: " << skater.last_rank_position << ",\n";
        std::cout << "        last_flag_index: " << skater.last_flag_index << ",\n";
        std::cout << "        finish_tick: " << skater.finish_tick << ",\n";
        std::cout << "        finish_time_seconds: " << std::fixed << std::setprecision(2)
                  << skater.finish_time_seconds << "\n";
        std::cout << "    }\n";
    }

    print_separator();
}

void print_flags_block(const RaceState& state) {
    std::cout << "[FLAGS]\n";

    for (const auto& flag : state.node_flags) {
        std::cout << "    node_id: " << flag.node_id
                  << ", position_m: " << std::fixed << std::setprecision(2)
                  << flag.position_m
                  << ", emoji: " << flag.emoji << "\n";
    }

    print_separator();
}

/*
    void print_waiting_block(const RaceState& state) {
    std::cout << "[WAITING]\n";
    std::cout << "    local_node_id: " << state.local_node_id << "\n";
    std::cout << "    leader_node_id: " << state.leader_node_id << "\n";
    std::cout << "    ready_nodes: " << state.ready_nodes.size()
              << "/" << state.expected_nodes << "\n";
    std::cout << "    all_nodes_ready: " << bool_to_cstr(state.all_nodes_ready) << "\n";
    std::cout << "    nodes: [";

    bool first = true;
    for (int node_id : state.ready_nodes) {
        if (!first) {
            std::cout << ", ";
        }
        std::cout << node_id;
        first = false;
    }

    std::cout << "]\n";
    print_separator();
}
*/


void print_finish_order_block(const RaceState& state) {
    std::cout << "[FINISH_ORDER]\n";

    for (std::size_t i = 0; i < state.finish_order.size(); ++i) {
        const int skater_id = state.finish_order[i];
        const auto* skater = find_skater_const(state, skater_id);

        if (skater != nullptr) {
            std::cout << "    # " << (i + 1) << " : {\n";
            std::cout << "        skater: " << skater->name << ",\n";
            std::cout << "        distance: " << std::fixed << std::setprecision(2)
                      << skater->distance_m << "m,\n";
            std::cout << "        speed: " << std::fixed << std::setprecision(4)
                      << skater->current_speed_mps << "m/s,\n";
            std::cout << "        finished: true\n";
            std::cout << "    }\n";
        }
    }

    print_separator();
}

void print_final_scoreboard_block(const RaceState& state) {
    std::cout << "[FINAL_SCOREBOARD]\n";
    std::cout << "    local_node: " << state.local_node_id << "\n";
    std::cout << "    total_finished: " << state.finish_order.size() << "\n";

    for (std::size_t i = 0; i < state.finish_order.size(); ++i) {
        const int skater_id = state.finish_order[i];
        const auto* skater = find_skater_const(state, skater_id);

        if (skater == nullptr) {
            continue;
        }

        const double race_time_s = elapsed_race_time_seconds(state, skater_id);

        std::cout << "    # " << (i + 1) << " : {\n";
        std::cout << "        skater: " << skater->name << ",\n";
        std::cout << "        race_time: " << format_seconds(race_time_s) << ",\n";
        std::cout << "        finished: true\n";
        std::cout << "    }\n";
    }

    print_separator();
}

void print_known_nodes_block(const RaceState& state) {
    std::cout << "[KNOWN_NODES]\n";

    for (const auto& node : state.known_nodes) {
        std::cout << "    node_id: " << node.node_id
                  << ", track_position_m: " << std::fixed << std::setprecision(2)
                  << node.track_position_m
                  << ", startup_sequence: " << node.startup_sequence
                  << ", startup_time_ms: " << node.startup_time_ms
                  << ", active: " << bool_to_cstr(node.active) << "\n";
    }

    print_separator();
}

void print_leader_election_started_block(int local_node_id) {
    std::cout << "[ELEIÇÃO DE LIDER]\n";
    std::cout << "    nodo_id: " << local_node_id << "\n";
    std::cout << "    status: Elegendo o lider por posição na pista ...\n";
    print_separator();
}

void print_leader_elected_block(const RaceState& state) {
    std::cout << "[ELEIÇÃO DE LIDER]\n";
    std::cout << "    # Lider eleito : {\n";
    std::cout << "        nodo_id: " << state.leader_node_id << ",\n";

    const NodePresence* leader = current_leader_presence(state);
    const NodeFlag* flag = find_flag_by_node_id(state, state.leader_node_id);

     if (leader != nullptr) {
        std::cout << "        position_flag: " << std::fixed << std::setprecision(0)
                  << leader->track_position_m << "m,\n";
    } else {
        std::cout << "        position_flag: 0m,\n";
    }

    if (flag != nullptr) {
        std::cout << "        flag: " << flag->emoji << "\n";
    } else {
        std::cout << "        flag: ❓\n";
    }

    std::cout << "    }\n";
    print_separator();
}

void print_replication_started_block(const RaceState& state) {
    std::cout << "[REPLICAÇÃO]\n";
    std::cout << "    leader_node_id: " << state.leader_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    std::cout << "    status: Replicando ...\n";
    print_separator();
}

void print_demo_failure_triggered_block(const RaceState& state) {
    std::cout << "[DEMO_FAILURE_TRIGGERED]\n";
    std::cout << "    node_id: " << state.local_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    std::cout << "    status: leader_offline_simulated\n";
    print_separator();
}

void print_demo_cluster_degraded_block(const RaceState& state) {
    std::cout << "[DEMO_CLUSTER_DEGRADED]\n";
    std::cout << "    leader_node_id: " << state.leader_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    std::cout << "    active_nodes_count: " << state.demo_active_nodes_count << "\n";
    print_separator();
}

void print_demo_node_rejoin_block(const RaceState& state) {
    std::cout << "[DEMO_NODE_REJOIN]\n";
    std::cout << "    node_id: " << state.local_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    std::cout << "    status: sending_hello_after_offline_period\n";
    print_separator();
}

void print_demo_cluster_restored_block(const RaceState& state) {
    std::cout << "[DEMO_CLUSTER_RESTORED]\n";
    std::cout << "    leader_node_id: " << state.leader_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    std::cout << "    active_nodes_count: " << state.demo_active_nodes_count << "\n";
    print_separator();
}

} // namespace dsr::race