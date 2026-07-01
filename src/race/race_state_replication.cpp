#include "race/race_state_internal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace dsr::race {

/*
 * Atualiza um tick da corrida.
 *
 * Só o líder avança a simulação oficial. Os seguidores recebem
 * esse estado por replicação.
 */
void update_race_tick(RaceState& state, double delta_seconds) {
    if (!state.is_leader) {
        return;
    }

    if (!state.all_nodes_ready) {
        return;
    }

    if (!state.race_started || state.race_finished) {
        return;
    }

    if (state.race_start_time_ms == 0) {
        state.race_start_time_ms = now_ms();
    }

    state.leader_monitoring_enabled = true;

    const auto old_ranking = get_ranking_snapshot(state);
    std::vector<int> old_positions;
    old_positions.reserve(old_ranking.size());

    for (const auto& s : old_ranking) {
        old_positions.push_back(s.skater_id);
    }

    ++state.tick;

    for (auto& skater : state.skaters) {
        if (skater.finished) {
            continue;
        }

        const double old_distance = skater.distance_m;
        const int old_flag_index = skater.last_flag_index;

        update_skater_speed(skater);
        advance_skater(skater, delta_seconds, state.race_length_m);

        int new_flag_index = old_flag_index;
        for (int i = old_flag_index + 1; i < static_cast<int>(state.node_flags.size()); ++i) {
            if (old_distance < state.node_flags[i].position_m &&
                skater.distance_m >= state.node_flags[i].position_m) {
                new_flag_index = i;
            }
        }

        /*
         * Se cruzou uma ou mais flags neste tick, registramos todas.
         */
        if (new_flag_index > old_flag_index) {
            for (int idx = old_flag_index + 1; idx <= new_flag_index; ++idx) {
                const NodeFlag* crossed_flag = find_node_flag_for_index(state, idx);
                if (crossed_flag == nullptr) {
                    continue;
                }

                std::cout << "[NODE_FLAG_CROSSED]\n";
                std::cout << "    local_node: " << state.local_node_id << "\n";
                std::cout << "    tick: " << state.tick << "\n";
                std::cout << "    skater: " << skater.name << "\n";
                std::cout << "    crossed_node_id: " << crossed_flag->node_id << "\n";
                std::cout << "    crossed_position: " << std::fixed << std::setprecision(2)
                          << crossed_flag->position_m << "m\n";
                std::cout << "    flag: " << crossed_flag->emoji << "\n";
                std::cout << "    old_distance: " << std::fixed << std::setprecision(2)
                          << old_distance << "m\n";
                std::cout << "    new_distance: " << std::fixed << std::setprecision(2)
                          << skater.distance_m << "m\n";
                print_separator();
            }

            skater.last_flag_index = new_flag_index;
        }

        /*
         * Ao terminar, o patinador entra em finish_order apenas uma vez.
         */
        if (skater.finished && state.finished_skater_ids.count(skater.skater_id) == 0) {
            state.finished_skater_ids.insert(skater.skater_id);
            state.finish_order.push_back(skater.skater_id);
            skater.finish_tick = static_cast<std::uint64_t>(state.tick);

            if (state.race_start_time_ms > 0) {
                state.finish_times_ms[skater.skater_id] = now_ms() - state.race_start_time_ms;
            } else {
                state.finish_times_ms[skater.skater_id] = 0;
            }

            std::cout << "[SKATER_FINISHED]\n";
            std::cout << "    tick: " << state.tick << "\n";
            std::cout << "    skater: " << skater.name << "\n";
            std::cout << "    finish_position: " << state.finish_order.size() << "\n";
            std::cout << "    finish_flag: 🏁\n";
            std::cout << "    race_time: "
                      << format_seconds(elapsed_race_time_seconds(state, skater.skater_id))
                      << "\n";
            print_separator();
        }
    }

    /*
     * Depois de atualizar todos, detectamos mudanças de posição.
     */
    const auto new_ranking = get_ranking_snapshot(state);
    std::vector<int> new_positions;
    new_positions.reserve(new_ranking.size());

    for (const auto& s : new_ranking) {
        new_positions.push_back(s.skater_id);
    }

    for (std::size_t i = 0; i < new_positions.size(); ++i) {
        const int skater_id = new_positions[i];

        auto old_it = std::find(old_positions.begin(), old_positions.end(), skater_id);
        if (old_it == old_positions.end()) {
            continue;
        }

        const int old_pos = static_cast<int>(std::distance(old_positions.begin(), old_it)) + 1;
        const int new_pos = static_cast<int>(i) + 1;

        if (new_pos < old_pos) {
            auto skater_it = std::find_if(
                new_ranking.begin(),
                new_ranking.end(),
                [&](const Skater& s) { return s.skater_id == skater_id; }
            );

            if (skater_it != new_ranking.end() && !skater_it->finished) {
                std::cout << "[OVERTAKE]\n";
                std::cout << "    local_node: " << state.local_node_id << "\n";
                std::cout << "    tick: " << state.tick << "\n";
                std::cout << "    skater: " << skater_it->name << "\n";
                std::cout << "    old_pos: " << old_pos << "\n";
                std::cout << "    new_pos: " << new_pos << "\n";
                print_separator();
            }
        }
    }

    /*
     * Persiste a posição mais recente do ranking em cada patinador.
     */
    for (std::size_t i = 0; i < new_ranking.size(); ++i) {
        Skater* s = find_skater_mutable(state, new_ranking[i].skater_id);
        if (s != nullptr) {
            s->last_rank_position = static_cast<int>(i) + 1;
        }
    }

    print_skater_flag_progress_block(state);

    state.race_finished = all_skaters_finished(state);

    if (state.race_finished) {
        capture_snapshot(state);
    }
}

/*
 * Monta o payload replicado do líder para os seguidores.
 *
 * Aqui incluímos também known_nodes e startup_sequence para
 * manter coerência da visão da eleição em todos os nodos.
 */
nlohmann::json build_replication_payload(const RaceState& state) {
    nlohmann::json skaters_json = nlohmann::json::array();
    for (const auto& skater : state.skaters) {
        skaters_json.push_back(skater_to_json(skater));
    }

    nlohmann::json finish_order_json = nlohmann::json::array();
    for (int skater_id : state.finish_order) {
        finish_order_json.push_back(skater_id);
    }

    nlohmann::json ready_nodes_json = nlohmann::json::array();
    for (int node_id : state.ready_nodes) {
        ready_nodes_json.push_back(node_id);
    }

    nlohmann::json finish_times_json = nlohmann::json::array();
    for (const auto& [skater_id, finish_time_ms] : state.finish_times_ms) {
        finish_times_json.push_back({
            {"skater_id", skater_id},
            {"finish_time_ms", finish_time_ms}
        });
    }

    nlohmann::json node_flags_json = nlohmann::json::array();
    for (const auto& flag : state.node_flags) {
        node_flags_json.push_back({
            {"node_id", flag.node_id},
            {"position_m", flag.position_m},
            {"emoji", flag.emoji}
        });
    }

    nlohmann::json known_nodes_json = nlohmann::json::array();
    for (const auto& node : state.known_nodes) {
        known_nodes_json.push_back(node_presence_to_json(node));
    }

    return {
        {"leader_node_id", state.leader_node_id},
        {"tick", state.tick},
        {"race_started", state.race_started},
        {"race_finished", state.race_finished},
        {"snapshot_in_progress", state.snapshot_in_progress},
        {"all_nodes_ready", state.all_nodes_ready},
        {"expected_nodes", state.expected_nodes},
        {"term", state.term},
        {"election_id", state.election_id},
        {"election_initiator_node_id", state.election_initiator_node_id},
        {"election_cause", state.election_cause},
        {"race_length_m", state.race_length_m},
        {"leader_monitoring_enabled", state.leader_monitoring_enabled},
        {"race_start_time_ms", state.race_start_time_ms},
        {"local_track_position_m", state.local_track_position_m},
        {"local_startup_sequence", state.local_startup_sequence},
        {"local_startup_time_ms", state.local_startup_time_ms},
        {"skaters", skaters_json},
        {"finish_order", finish_order_json},
        {"ready_nodes", ready_nodes_json},
        {"finish_times_ms", finish_times_json},
        {"node_flags", node_flags_json},
        {"known_nodes", known_nodes_json}
    };
}

/*
 * Aplica no follower o payload replicado pelo líder.
 *
 * Observação importante:
 * - os campos do nodo local não devem ser sobrescritos pela réplica;
 * - o follower preserva sua identidade local e apenas absorve o
 *   estado lógico compartilhado da corrida.
 */
void apply_replication_payload(RaceState& state, const nlohmann::json& payload) {
    if (!payload.is_object()) {
        throw std::runtime_error("Invalid replication payload: JSON root must be an object");
    }

    const int replicated_leader_node_id =
        payload.at("leader_node_id").get<int>();

    state.tick = payload.at("tick").get<int>();
    state.race_started = payload.at("race_started").get<bool>();
    state.race_finished = payload.at("race_finished").get<bool>();
    state.snapshot_in_progress = payload.value("snapshot_in_progress", false);
    state.all_nodes_ready = payload.value("all_nodes_ready", false);
    state.expected_nodes = payload.value("expected_nodes", state.expected_nodes);
    state.term = payload.value("term", state.term);
    state.election_id = payload.value("election_id", state.election_id);
    state.election_initiator_node_id =
        payload.value(
            "election_initiator_node_id",
            state.election_initiator_node_id
        );
    state.election_cause =
        payload.value(
            "election_cause",
            state.election_cause
        );
    state.race_length_m = payload.value("race_length_m", state.race_length_m);
    state.leader_monitoring_enabled =
        payload.value("leader_monitoring_enabled", state.race_started);
    state.race_start_time_ms =
        payload.value("race_start_time_ms", static_cast<std::uint64_t>(0));

    state.skaters.clear();
    for (const auto& item : payload.at("skaters")) {
        state.skaters.push_back(skater_from_json(item));
    }

    state.finish_order.clear();
    state.finished_skater_ids.clear();
    for (const auto& item : payload.value("finish_order", nlohmann::json::array())) {
        const int skater_id = item.get<int>();
        state.finish_order.push_back(skater_id);
        state.finished_skater_ids.insert(skater_id);
    }

    state.ready_nodes.clear();
    for (const auto& item : payload.value("ready_nodes", nlohmann::json::array())) {
        state.ready_nodes.insert(item.get<int>());
    }

    state.finish_times_ms.clear();
    for (const auto& item : payload.value("finish_times_ms", nlohmann::json::array())) {
        const int skater_id = item.at("skater_id").get<int>();
        const std::uint64_t finish_time_ms =
            item.at("finish_time_ms").get<std::uint64_t>();
        state.finish_times_ms[skater_id] = finish_time_ms;
    }

    state.node_flags.clear();
    for (const auto& item : payload.value("node_flags", nlohmann::json::array())) {
        NodeFlag flag;
        flag.node_id = item.at("node_id").get<int>();
        flag.position_m = item.at("position_m").get<double>();
        flag.emoji = item.at("emoji").get<std::string>();
        state.node_flags.push_back(std::move(flag));
    }

    state.known_nodes.clear();
    for (const auto& item : payload.value("known_nodes", nlohmann::json::array())) {
        state.known_nodes.push_back(node_presence_from_json(item));
    }

    if (!has_known_node(state, state.local_node_id)) {
        upsert_node_presence(
            state,
            state.local_node_id,
            state.local_track_position_m,
            state.local_startup_sequence,
            state.local_startup_time_ms,
            true
        );
    }

    state.leader_node_id = replicated_leader_node_id;
    state.is_leader = (state.leader_node_id == state.local_node_id);

    if (state.snapshot_in_progress) {
        capture_snapshot(state);
    }

    state.last_leader_message_ms = now_ms();
    state.leader_alive = true;
}

/*
 * Retorna apenas peers com node_id maior que o local.
 *
 * Isso é útil em estratégias inspiradas no Bully, caso
 * você ainda mantenha algum caminho híbrido de eleição.
 */
std::vector<dsr::node::PeerAddress> higher_id_peers(const RaceState& state) {
    std::vector<dsr::node::PeerAddress> result;

    for (const auto& peer : state.peers) {
        if (peer.node_id > state.local_node_id) {
            result.push_back(peer);
        }
    }

    return result;
}

/*
 * Retorna todos os peers ordenados por node_id.
 */
std::vector<dsr::node::PeerAddress> all_peers_sorted(const RaceState& state) {
    auto peers = state.peers;

    std::sort(peers.begin(), peers.end(), [](const auto& a, const auto& b) {
        return a.node_id < b.node_id;
    });

    return peers;
}

} // namespace dsr::race