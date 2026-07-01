#include "app/node_logging.hpp"

#include <iostream>
#include <string>

namespace dsr::app {

void log_separator() {
    std::cout << "=============================\n";
}

void log_event_header(const std::string& name) {
    std::cout << "[" << name << "]\n";
}

double marker_position_for_node(int node_id) {
    switch (node_id) {
        case 1: return 25.0;
        case 2: return 50.0;
        case 3: return 75.0;
        default: return 0.0;
    }
}

std::string marker_flag_for_node(int node_id) {
    switch (node_id) {
        case 1: return "🔵";
        case 2: return "🟢";
        case 3: return "🟣";
        default: return "❓";
    }
}

dsr::messaging::ElectionCandidateInfo local_candidate_info(
    const dsr::race::RaceState& state
) {
    dsr::messaging::ElectionCandidateInfo candidate;
    candidate.node_id = state.local_node_id;

    /*
     * A posição visual do candidato é derivada do marcador fixo do nodo.
     * Caso você já replique isso diretamente em RaceState no futuro,
     * pode trocar aqui sem afetar o restante do protocolo.
     */
    candidate.position_m = marker_position_for_node(state.local_node_id);

    /*
     * Campos oficiais do estado local para desempate e auditoria.
     */
    candidate.startup_sequence = state.local_startup_sequence;
    candidate.startup_timestamp_ms = state.local_startup_time_ms;

    return candidate;
}

void print_candidate_block(
    const dsr::messaging::ElectionCandidateInfo& candidate,
    const std::string& title
) {
    std::cout << "[" << title << "]\n";
    std::cout << "    candidate: {\n";
    std::cout << "        node_id: " << candidate.node_id << ",\n";
    std::cout << "        position_m: " << candidate.position_m << ",\n";
    std::cout << "        startup_sequence: " << candidate.startup_sequence << ",\n";
    std::cout << "        startup_timestamp_ms: " << candidate.startup_timestamp_ms << "\n";
    std::cout << "    }\n";
    log_separator();
}

void print_leader_block(const dsr::race::RaceState& state) {
    std::cout << "[ELEIÇÃO DE LIDER]\n";
    std::cout << "    # Lider eleito : {\n";
    std::cout << "        nodo_id: " << state.leader_node_id << ",\n";
    std::cout << "        position_flag: " << marker_position_for_node(state.leader_node_id) << "m,\n";
    std::cout << "        flag: " << marker_flag_for_node(state.leader_node_id) << "\n";
    std::cout << "    }\n";
    log_separator();
}

void print_replication_block(const dsr::race::RaceState& state) {
    std::cout << "[REPLICAÇÃO]\n";
    std::cout << "    # Líder replicou o estado atual da corrida\n";
    std::cout << "    leader_node_id: " << state.local_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    log_separator();
}

void print_snapshot_block(const dsr::race::RaceState& state) {
    std::cout << "[SNAPSHOT]\n";
    std::cout << "    # Estado atual registrado pelo líder\n";
    std::cout << "    leader_node_id: " << state.local_node_id << "\n";
    std::cout << "    tick: " << state.tick << "\n";
    log_separator();
}

void print_shutdown_block(int local_node_id, int leader_node_id) {
    std::cout << "[SHUTDOWN]\n";
    std::cout << "    local_node: " << local_node_id << "\n";
    std::cout << "    leader_node_id: " << leader_node_id << "\n";
    std::cout << "    action: graceful_stop\n";
    log_separator();
}

} // namespace dsr::app