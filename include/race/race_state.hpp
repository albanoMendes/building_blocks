#ifndef DISTRIBUTED_SKATING_RACE_RACE_RACE_STATE_HPP
#define DISTRIBUTED_SKATING_RACE_RACE_RACE_STATE_HPP

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include "common/constants.hpp"
#include "node/node_config.hpp"
#include "race/skater.hpp"

namespace dsr::race {

struct NodeFlag {
    int node_id{0};
    double position_m{0.0};
    std::string emoji{};
};

struct NodePresence {
    int node_id{0};
    double track_position_m{0.0};
    std::uint64_t startup_sequence{0};
    std::uint64_t startup_time_ms{0};
    bool active{true};
};

struct SnapshotData {
    int leader_node_id{0};
    int term{1};
    int tick{0};
    bool race_started{false};
    bool race_finished{false};
    bool all_nodes_ready{false};
    std::size_t total_finished{0};
    std::vector<int> finish_order{};
    nlohmann::json skaters{nlohmann::json::array()};
};

struct RaceState {
    int local_node_id{0};
    bool is_leader{false};
    int leader_node_id{0};
    int term{1};

    std::uint64_t election_id{0};
    int election_initiator_node_id{0};
    std::string election_cause{"bootstrap"};

    double local_track_position_m{0.0};
    std::uint64_t local_startup_sequence{0};
    std::uint64_t local_startup_time_ms{0};

    bool race_started{false};
    bool race_finished{false};
    bool snapshot_in_progress{false};
    bool leader_alive{true};
    bool replication_ok{true};
    bool election_in_progress{false};
    bool received_ok{false};

    bool allow_rejoin_as_leader{false};
    bool suppress_rejoin_triggered_election{true};

    int expected_nodes{3};
    bool all_nodes_ready{false};
    std::set<int> ready_nodes{};
    bool ready_sent_to_leader{false};
    bool coordinator_announced{false};
    bool start_race_broadcast_sent{false};

    int tick{0};
    double race_length_m{dsrcommon::DEFAULT_RACE_LENGTH_M};
    std::uint64_t last_leader_message_ms{0};
    bool leader_monitoring_enabled{false};
    std::uint64_t race_start_time_ms{0};
    std::unordered_map<int, std::uint64_t> finish_times_ms{};

    std::vector<dsr::node::PeerAddress> peers{};
    std::vector<NodeFlag> node_flags{};
    std::vector<NodePresence> known_nodes{};
    std::vector<Skater> skaters{};
    std::vector<int> finish_order{};
    std::set<int> finished_skater_ids{};

    SnapshotData last_snapshot{};
    bool has_snapshot{false};
    int last_snapshot_sent_tick{-1};


    bool demo_failure_enabled{false};
    bool demo_failure_armed{false};
    bool demo_failure_active{false};
    bool demo_failure_done{false};
    bool demo_rejoin_sent{false};

    int demo_failure_target_node_id{0};
    int demo_failure_trigger_tick{0};
    int demo_failure_return_tick{0};
    int demo_failure_start_tick{-1};
    int demo_failure_duration_ticks{0};

    bool demo_node_offline{false};
    bool demo_node_rejoined{false};

    int demo_original_leader_node_id{0};
    int demo_active_nodes_count{0};

    bool pause_tick_after_leader_handoff{false};
    bool skip_replication_on_first_tick_after_handoff{false};
};

std::uint64_t now_ms();

RaceState create_initial_race_state(
    int local_node_id,
    bool is_leader,
    int expected_nodes,
    double race_length_m,
    const std::vector<dsr::node::PeerAddress>& peers);

void upsert_node_presence(
    RaceState& state,
    int node_id,
    double track_position_m,
    std::uint64_t startup_sequence,
    std::uint64_t startup_time_ms,
    bool active = true);

bool has_known_node(const RaceState& state, int node_id);
const NodePresence* find_node_presence(const RaceState& state, int node_id);
const NodePresence* current_leader_presence(const RaceState& state);
bool candidate_should_replace_leader(
    const NodePresence& current_leader,
    const NodePresence& challenger);
bool recompute_leader_from_known_nodes(RaceState& state);
bool evaluate_leader_on_node_join(
    RaceState& state,
    int joining_node_id,
    double joining_track_position_m,
    std::uint64_t joining_startup_sequence,
    std::uint64_t joining_startup_time_ms);

std::vector<Skater> get_ranking_snapshot(const RaceState& state);
bool all_skaters_finished(const RaceState& state);
double elapsed_race_time_seconds(const RaceState& state, int skater_id);

void print_ranking_block(
    int local_node_id,
    int tick,
    const std::vector<Skater>& ranking);
void print_flags_block(const RaceState& state);
void print_waiting_block(const RaceState& state);
void print_finish_order_block(const RaceState& state);
void print_final_scoreboard_block(const RaceState& state);
void print_node_flags_block(const RaceState& state);
void print_known_nodes_block(const RaceState& state);
void print_leader_election_started_block(int local_node_id);
void print_leader_elected_block(const RaceState& state);
void print_replication_started_block(const RaceState& state);
void print_snapshot_started_block(const RaceState& state);
void print_last_snapshot_block(const RaceState& state);

void print_demo_failure_triggered_block(const RaceState& state);
void print_demo_cluster_degraded_block(const RaceState& state);
void print_demo_node_rejoin_block(const RaceState& state);
void print_demo_cluster_restored_block(const RaceState& state);

void capture_snapshot(RaceState& state);
nlohmann::json snapshot_to_json(const SnapshotData& snapshot);
SnapshotData snapshot_from_json(const nlohmann::json& value);

void update_race_tick(RaceState& state, double delta_seconds);
nlohmann::json build_replication_payload(const RaceState& state);
void apply_replication_payload(RaceState& state, const nlohmann::json& payload);

std::vector<dsr::node::PeerAddress> higher_id_peers(const RaceState& state);
std::vector<dsr::node::PeerAddress> all_peers_sorted(const RaceState& state);

} // namespace dsr::race

#endif