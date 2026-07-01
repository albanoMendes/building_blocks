#include "race/race_state_internal.hpp"

#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace dsr::race {

/*
 * Captura um snapshot simples do estado corrente.
 *
 * Esse snapshot é útil para demonstração, recuperação
 * e observabilidade do sistema.
 */
void capture_snapshot(RaceState& state) {
    state.last_snapshot.leader_node_id = state.leader_node_id;
    state.last_snapshot.term = state.term;
    state.last_snapshot.tick = state.tick;
    state.last_snapshot.race_started = state.race_started;
    state.last_snapshot.race_finished = state.race_finished;
    state.last_snapshot.all_nodes_ready = state.all_nodes_ready;
    state.last_snapshot.total_finished = state.finish_order.size();
    state.last_snapshot.finish_order = state.finish_order;

    nlohmann::json skaters_json = nlohmann::json::array();
    for (const auto& skater : state.skaters) {
        skaters_json.push_back(skater_to_json(skater));
    }

    state.last_snapshot.skaters = std::move(skaters_json);
    state.has_snapshot = true;
}

/*
 * Serializa SnapshotData.
 */
nlohmann::json snapshot_to_json(const SnapshotData& snapshot) {
    return {
        {"leader_node_id", snapshot.leader_node_id},
        {"term", snapshot.term},
        {"tick", snapshot.tick},
        {"race_started", snapshot.race_started},
        {"race_finished", snapshot.race_finished},
        {"all_nodes_ready", snapshot.all_nodes_ready},
        {"total_finished", snapshot.total_finished},
        {"finish_order", snapshot.finish_order},
        {"skaters", snapshot.skaters}
    };
}

/*
 * Desserializa SnapshotData.
 */
SnapshotData snapshot_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        throw std::runtime_error("Invalid snapshot: JSON root must be an object");
    }

    SnapshotData snapshot;
    snapshot.leader_node_id = value.value("leader_node_id", 0);
    snapshot.term = value.value("term", 1);
    snapshot.tick = value.value("tick", 0);
    snapshot.race_started = value.value("race_started", false);
    snapshot.race_finished = value.value("race_finished", false);
    snapshot.all_nodes_ready = value.value("all_nodes_ready", false);
    snapshot.total_finished = value.value("total_finished", static_cast<std::size_t>(0));

    for (const auto& item : value.value("finish_order", nlohmann::json::array())) {
        snapshot.finish_order.push_back(item.get<int>());
    }

    snapshot.skaters = value.value("skaters", nlohmann::json::array());
    return snapshot;
}

/*
 * Log de início da captura de snapshot.
 */
void print_snapshot_started_block(const RaceState& state) {
    std::cout << "[SNAPSHOT]\n";
    std::cout << "    leader_node_id: " << state.leader_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    std::cout << "    status: Capturando o estado do sistema ...\n";
    print_separator();
}

/*
 * Imprime o último snapshot capturado.
 */
void print_last_snapshot_block(const RaceState& state) {
    std::cout << "[LAST SNAPSHOT]\n";

    if (!state.has_snapshot) {
        std::cout << "    status: empty\n";
        print_separator();
        return;
    }

    std::cout << "    leader_node_id: " << state.last_snapshot.leader_node_id << "\n";
    std::cout << "    term: " << state.last_snapshot.term << "\n";
    std::cout << "    tick: " << state.last_snapshot.tick << "\n";
    std::cout << "    race_started: " << bool_to_cstr(state.last_snapshot.race_started) << "\n";
    std::cout << "    race_finished: " << bool_to_cstr(state.last_snapshot.race_finished) << "\n";
    std::cout << "    all_nodes_ready: " << bool_to_cstr(state.last_snapshot.all_nodes_ready) << "\n";
    std::cout << "    total_finished: " << state.last_snapshot.total_finished << "\n";
    std::cout << "    skaters_count: " << state.last_snapshot.skaters.size() << "\n";
    std::cout << "    finish_order: [";

    for (std::size_t i = 0; i < state.last_snapshot.finish_order.size(); ++i) {
        if (i > 0) {
            std::cout << ", ";
        }
        std::cout << state.last_snapshot.finish_order[i];
    }
    std::cout << "]\n";

    print_separator();
}

} // namespace dsr::race