#include "app/node_runtime.hpp"

#include <algorithm>
#include <cstdint>
#include <csignal>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "app/node_logging.hpp"
#include "common/constants.hpp"
#include "common/types.hpp"
#include "messaging/message.hpp"
#include "node/node_config.hpp"
#include "race/race_state.hpp"

namespace dsr::app {
namespace {
using dsr::race::print_leader_election_started_block;
using dsr::common::MessageType;
using dsr::messaging::ElectionCandidateInfo;
using dsr::messaging::Message;
using dsr::messaging::candidate_from_payload;
using dsr::messaging::current_leader_node_id_from_payload;
using dsr::messaging::deserialize_message;
using dsr::messaging::make_message;
using dsr::messaging::payload_has_candidate;
using dsr::messaging::payload_has_current_leader_node_id;
using dsr::messaging::to_wire_message;
using dsr::messaging::with_candidate;
using dsr::messaging::with_current_leader_node_id;
using dsr::network::TcpTransport;
using dsr::node::NodeConfig;
using dsr::node::PeerAddress;
using dsr::race::RaceState;
using dsr::race::NodePresence;
using dsr::race::find_node_presence;
using dsr::race::apply_replication_payload;
using dsr::race::build_replication_payload;
using dsr::race::capture_snapshot;
using dsr::race::evaluate_leader_on_node_join;
using dsr::race::get_ranking_snapshot;
using dsr::race::higher_id_peers;
using dsr::race::now_ms;
using dsr::race::print_final_scoreboard_block;
using dsr::race::print_finish_order_block;
using dsr::race::print_flags_block;
using dsr::race::print_known_nodes_block;
using dsr::race::print_last_snapshot_block;
using dsr::race::print_ranking_block;
using dsr::race::print_waiting_block;

using dsr::race::print_demo_failure_triggered_block;
using dsr::race::print_demo_cluster_degraded_block;
using dsr::race::print_demo_node_rejoin_block;
using dsr::race::print_demo_cluster_restored_block;

using dsr::race::recompute_leader_from_known_nodes;
using dsr::race::snapshot_from_json;
using dsr::race::snapshot_to_json;
using dsr::race::upsert_node_presence;


int extract_advertised_leader_node_id(const Message& message) {
    if (payload_has_current_leader_node_id(message.payload)) {
        return current_leader_node_id_from_payload(message.payload);
    }
    if (message.payload.contains("leadernodeid")) {
        return message.payload.value("leadernodeid", 0);
    }
    if (message.payload.contains("leader_node_id")) {
        return message.payload.value("leader_node_id", 0);
    }
    return 0;
}

void set_advertised_leader(nlohmann::json& payload, int leader_node_id) {
    if (leader_node_id != 0) {
        payload = with_current_leader_node_id(payload, leader_node_id);
    }
}

void send_message_to_peer(
    TcpTransport& transport,
    const PeerAddress& peer,
    const Message& message
) {
    transport.send(peer.host, peer.port, to_wire_message(message));
}

void broadcast_message(
    TcpTransport& transport,
    const std::vector<PeerAddress>& peers,
    const Message& message
) {
    for (const auto& peer : peers) {
        send_message_to_peer(transport, peer, message);
    }
}

ElectionCandidateInfo build_local_candidate_info(const RaceState& state) {
    ElectionCandidateInfo candidate;
    candidate.node_id = state.local_node_id;
    candidate.position_m = state.local_track_position_m;
    candidate.startup_sequence = state.local_startup_sequence;
    candidate.startup_timestamp_ms = state.local_startup_time_ms;
    return candidate;
}

void reply_hello_to_sender(
    TcpTransport& transport,
    const RaceState& state,
    int target_node_id
) {
    for (const auto& peer : state.peers) {
        if (peer.node_id != target_node_id) {
            continue;
        }

        nlohmann::json payload = nlohmann::json::object();
        payload["nodeid"] = state.local_node_id;
        payload["term"] = state.term;
        payload["hello_reply"] = true;
        payload = with_candidate(payload, build_local_candidate_info(state));

        if (state.coordinator_announced && state.leader_node_id != 0) {
            set_advertised_leader(payload, state.leader_node_id);
        }

        const Message msg = make_message(
            MessageType::HELLO,
            state.local_node_id,
            target_node_id,
            state.term,
            payload
        );

        send_message_to_peer(transport, peer, msg);
        return;
    }
}

bool is_candidate_better_than(
    const ElectionCandidateInfo& lhs,
    const ElectionCandidateInfo& rhs
) {
    if (lhs.position_m != rhs.position_m) {
        return lhs.position_m > rhs.position_m;
    }
    if (lhs.startup_sequence != rhs.startup_sequence) {
        return lhs.startup_sequence < rhs.startup_sequence;
    }
    return lhs.node_id < rhs.node_id;
}

bool demo_leader_is_offline(const RaceState& state) {
    return state.demo_failure_enabled &&
           state.race_started &&
           !state.race_finished &&
           state.local_node_id == state.demo_failure_target_node_id &&
           state.demo_node_offline;
}

void refresh_demo_active_nodes_count(RaceState& state) {
    int active_nodes_count = 0;

    for (const auto& node : state.known_nodes) {
        if (node.active) {
            ++active_nodes_count;
        }
    }

    state.demo_active_nodes_count = active_nodes_count;
}

void maybe_activate_demo_failure(RaceState& state) {
    if (!state.demo_failure_enabled ||
        state.demo_failure_done ||
        state.demo_node_offline ||
        !state.race_started ||
        state.race_finished ||
        !state.is_leader ||
        state.local_node_id != state.demo_failure_target_node_id) {
        return;
    }

    if (state.tick != state.demo_failure_trigger_tick) {
        return;
    }

    state.demo_failure_armed = true;
    state.demo_failure_active = true;
    state.demo_failure_done = true;
    state.demo_node_offline = true;
    state.demo_node_rejoined = false;
    state.demo_failure_start_tick = state.tick;
    state.demo_original_leader_node_id = state.local_node_id;
    state.demo_active_nodes_count = std::max(0, state.expected_nodes - 1);

    print_demo_failure_triggered_block(state);
}

void maybe_rejoin_demo_node(TcpTransport& transport, RaceState& state) {
    if (!state.demo_failure_enabled ||
        !state.demo_node_offline ||
        state.demo_node_rejoined ||
        state.local_node_id != state.demo_failure_target_node_id ||
        state.race_finished) {
        return;
    }

    if (state.tick < state.demo_failure_return_tick) {
        return;
    }

    state.demo_node_offline = false;
    state.demo_failure_active = false;
    state.demo_node_rejoined = true;
    state.demo_rejoin_sent = false;
    state.leader_alive = false;
    state.is_leader = false;
    state.leader_monitoring_enabled = true;
    state.last_leader_message_ms = now_ms();

    print_demo_node_rejoin_block(state);

    if (!state.demo_rejoin_sent) {
        send_hello_to_peers(transport, state);
        state.demo_rejoin_sent = true;
    }
}


void register_remote_candidate_if_present(
    RaceState& state,
    const Message& message
) {
    if (!payload_has_candidate(message.payload)) {
        return;
    }

    const ElectionCandidateInfo candidate =
        candidate_from_payload(message.payload);

    upsert_node_presence(
        state,
        candidate.node_id,
        candidate.position_m,
        candidate.startup_sequence,
        candidate.startup_timestamp_ms,
        true
    );
}

bool remote_candidate_should_trigger_election(
    const RaceState& state,
    const ElectionCandidateInfo& remote_candidate,
    int previous_leader_node_id,
    int advertised_leader_node_id,
    int sender_node_id
) {
    if (remote_candidate.node_id == state.local_node_id) {
        return false;
    }

    if (state.election_in_progress || state.race_finished) {
        return false;
    }
    /*
    
    
    if (state.race_started && state.leader_node_id != 0 && state.leader_alive) {
        return false;
    }*/

    if (state.race_started) {
        return false;
    }

    if (previous_leader_node_id != 0) {
        if (remote_candidate.node_id == previous_leader_node_id ||
            sender_node_id == previous_leader_node_id ||
            advertised_leader_node_id == previous_leader_node_id) {
            return false;
        }
    }

    ElectionCandidateInfo local_candidate = build_local_candidate_info(state);

    const NodePresence* known_leader =
        (state.leader_node_id != 0 ? find_node_presence(state, state.leader_node_id) : nullptr);

    ElectionCandidateInfo baseline = local_candidate;
    if (known_leader != nullptr && known_leader->active) {
        baseline.node_id = known_leader->node_id;
        baseline.position_m = known_leader->track_position_m;
        baseline.startup_sequence = known_leader->startup_sequence;
        baseline.startup_timestamp_ms = known_leader->startup_time_ms;
    }

    return is_candidate_better_than(remote_candidate, baseline);
}

bool should_send_ready_after_hello(
    const RaceState& state,
    int /*advertised_leader_node_id*/
) {
    if (state.race_started) {
        return false;
    }

    if (state.election_in_progress) {
        return false;
    }

    if (state.all_nodes_ready) {
        return false;
    }

    if (state.leader_node_id == 0) {
        return false;
    }

    if (state.leader_node_id == state.local_node_id) {
        return false;
    }

    return true;
}
void handle_hello(
    TcpTransport& transport,
    RaceState& state,
    const Message& message,
    std::uint64_t& election_started_ms
) {
    (void)election_started_ms;

    register_remote_candidate_if_present(state, message);

    upsert_node_presence(
        state,
        state.local_node_id,
        state.local_track_position_m,
        state.local_startup_sequence,
        state.local_startup_time_ms,
        true
    );

    const int advertised_leader_node_id =
        extract_advertised_leader_node_id(message);

    const bool is_hello_reply =
        message.payload.value("hello_reply", false);

    if (!state.race_started) {
        recompute_leader_from_known_nodes(state);
        state.is_leader = (state.leader_node_id == state.local_node_id);
    }

    const bool cluster_is_complete =
        static_cast<int>(state.known_nodes.size()) >= state.expected_nodes;

    if (!state.race_started &&
        !is_hello_reply &&
        message.sender_node_id != state.local_node_id) {
        reply_hello_to_sender(transport, state, message.sender_node_id);
    }

    // Ensure followers learn advertised leader quickly and log leader elected block.
    const int advertised_leader = extract_advertised_leader_node_id(message);
    if (advertised_leader != 0) {
        // update local view of leader and print elected block if changed
        const bool leader_changed = (state.leader_node_id != advertised_leader);
        state.leader_node_id = advertised_leader;
        if (leader_changed) {
            print_leader_elected_block(state);
        }
    }

    if (!state.race_started &&
        cluster_is_complete &&
        state.leader_node_id == state.local_node_id &&
        !state.coordinator_announced) {
        state.all_nodes_ready = true;
        state.election_in_progress = true;
        state.election_initiator_node_id = state.local_node_id;
        state.election_cause = "bootstrap_cluster_complete";
        state.ready_sent_to_leader = false;

        print_known_nodes_block(state);
        print_flags_block(state);
        print_leader_election_started_block(state.local_node_id);

        state.coordinator_announced = true;
        send_coordinator(transport, state);
        print_leader_elected_block(state);

        if (!state.start_race_broadcast_sent) {
            send_start_race(transport, state);
        }
        return;
    }

    if (should_send_ready_after_hello(state, advertised_leader_node_id) &&
        !state.ready_sent_to_leader) {
        send_ready_to_leader(transport, state);
        state.ready_sent_to_leader = true;
    }
}

void handle_ready(
    TcpTransport& transport,
    RaceState& state,
    const Message& message
) {
    if (state.race_started || !state.is_leader) {
        return;
    }

    const int ready_node_id =
        message.payload.value("nodeid", message.sender_node_id);

    state.ready_nodes.insert(ready_node_id);
    state.ready_nodes.insert(state.local_node_id);
    register_remote_candidate_if_present(state, message);

    const bool ready_quorum_reached =
    static_cast<int>(state.ready_nodes.size()) >= state.expected_nodes;

    state.all_nodes_ready = ready_quorum_reached;


    /*state.all_nodes_ready =
        static_cast<int>(state.ready_nodes.size()) >= state.expected_nodes;

    log_event_header("READY_RECEIVED");
    std::cout << "leader_node " << state.local_node_id << "\n";
    std::cout << "ready_node_id " << ready_node_id << "\n";
    log_separator();

    if (payload_has_candidate(message.payload)) {
        const ElectionCandidateInfo candidate =
            candidate_from_payload(message.payload);
        print_candidate_block(candidate, "READY_RECEIVED_CANDIDATE");
    }

    print_known_nodes_block(state);
    print_waiting_block(state);

    
    if (state.all_nodes_ready && !state.race_started) {
        state.leader_node_id = state.local_node_id;
        state.is_leader = true;
        send_start_race(transport, state);
    }
    */
    if (!state.all_nodes_ready ||
        state.race_started ||
        state.election_in_progress ||
        state.coordinator_announced) {
        return;
    }

    state.leader_node_id = state.local_node_id;
    state.is_leader = true;
    state.election_in_progress = true;
    state.election_initiator_node_id = state.local_node_id;
    state.election_cause = "all_nodes_ready";
    state.ready_sent_to_leader = false;

    print_known_nodes_block(state);
    print_flags_block(state);
    print_leader_election_started_block(state.local_node_id);

    state.coordinator_announced = true;
    send_coordinator(transport, state);
    print_leader_elected_block(state);

    if (!state.start_race_broadcast_sent) {
        send_start_race(transport, state);
    }
}

void handle_start_race(RaceState& state, const Message& message) {
    const int advertised_leader_node_id =
        (extract_advertised_leader_node_id(message) != 0)
            ? extract_advertised_leader_node_id(message)
            : message.sender_node_id;

    if (advertised_leader_node_id != 0 &&
        message.sender_node_id != advertised_leader_node_id) {
        return;
    }

    state.race_started = true;
    state.race_finished = false;
    state.term = std::max(state.term, message.term);
    state.leader_node_id = advertised_leader_node_id;
    state.is_leader = (state.leader_node_id == state.local_node_id);
    state.leader_monitoring_enabled = !state.is_leader;
    state.leader_alive = true;
    state.last_leader_message_ms = now_ms();
    state.received_ok = false;
    state.election_in_progress = false;
    state.coordinator_announced = true;
    state.start_race_broadcast_sent = true;
    if (state.tick == 0) {
        state.demo_failure_armed = false;
        state.demo_failure_active = false;
        state.demo_failure_done = false;
        state.demo_rejoin_sent = false;
        state.demo_failure_start_tick = -1;
        state.demo_node_offline = false;
        state.demo_node_rejoined = false;
        state.demo_original_leader_node_id = state.leader_node_id;
        state.demo_active_nodes_count = state.expected_nodes;
        state.pause_tick_after_leader_handoff = false;
        state.skip_replication_on_first_tick_after_handoff = false;
    }

    if (message.payload.contains("term")) {
        state.term = std::max(state.term, message.payload.value("term", state.term));
    }

    log_event_header("RACE_STARTED");
    std::cout << "local_node " << state.local_node_id << "\n";
    std::cout << "leader_node_id " << state.leader_node_id << "\n";
    std::cout << "term " << state.term << "\n";
    log_separator();

    if (payload_has_candidate(message.payload)) {
        print_candidate_block(
            candidate_from_payload(message.payload),
            "START_RACE_LEADER_CANDIDATE"
        );
    } else {
        print_candidate_block(
            build_local_candidate_info(state),
            "START_RACE_LEADER_CANDIDATE"
        );
    }
}

void handle_state_replication(
    RaceState& state,
    const Message& message,
    bool& final_result_printed
) {
    const int advertised_leader_node_id =
        (extract_advertised_leader_node_id(message) != 0)
            ? extract_advertised_leader_node_id(message)
            : message.sender_node_id;

    if (advertised_leader_node_id != 0 &&
        message.sender_node_id != advertised_leader_node_id) {
        return;
    }

    if (message.term < state.term) {
        return;
    }

    const int incoming_tick = message.payload.value("tick", state.tick);
    if (incoming_tick < state.tick) {
        return;
    }

    apply_replication_payload(state, message.payload);
    state.term = std::max(state.term, message.term);
    state.leader_node_id = advertised_leader_node_id;
    state.is_leader = (state.leader_node_id == state.local_node_id);
    state.leader_alive = true;
    state.leader_monitoring_enabled = !state.is_leader;
    state.election_in_progress = false;
    state.received_ok = false;
    state.coordinator_announced = true;
    state.last_leader_message_ms = now_ms();

    log_event_header("STATE_REPLICATION_RECEIVED");
    std::cout << "local_node " << state.local_node_id << "\n";
    std::cout << "leader_node_id " << state.leader_node_id << "\n";
    std::cout << "tick " << state.tick << "\n";
    log_separator();

    print_ranking_block(
        state.local_node_id,
        state.tick,
        get_ranking_snapshot(state)
    );

    if (state.race_finished && !final_result_printed) {
        print_finish_order_block(state);
        print_final_scoreboard_block(state);
        final_result_printed = true;
    }

    refresh_demo_active_nodes_count(state);

    if (state.demo_failure_enabled &&
        state.race_started &&
        !state.race_finished &&
        state.demo_active_nodes_count == 2 &&
        state.demo_original_leader_node_id != 0 &&
        state.leader_node_id != state.demo_original_leader_node_id) {
        print_demo_cluster_degraded_block(state);
    }

    if (state.demo_failure_enabled &&
        state.demo_node_rejoined &&
        state.demo_active_nodes_count >= state.expected_nodes &&
        state.leader_node_id != 0) {
        print_demo_cluster_restored_block(state);
    }
}

void handle_snapshot_marker(RaceState& state, const Message& message) {
    const int advertised_leader_node_id =
        (extract_advertised_leader_node_id(message) != 0)
            ? extract_advertised_leader_node_id(message)
            : message.sender_node_id;

    if (advertised_leader_node_id != 0 &&
        message.sender_node_id != advertised_leader_node_id) {
        return;
    }

    if (message.term < state.term) {
        return;
    }

    state.snapshot_in_progress = true;
    state.term = std::max(state.term, message.term);
    state.leader_node_id = advertised_leader_node_id;
    state.is_leader = (state.leader_node_id == state.local_node_id);
    state.leader_alive = true;
    state.leader_monitoring_enabled = !state.is_leader;
    state.last_leader_message_ms = now_ms();

    if (state.is_leader) {
        return;
    }

    log_event_header("SNAPSHOT_MARKER_RECEIVED");
    std::cout << "local_node " << state.local_node_id << "\n";
    std::cout << "leader_node_id " << state.leader_node_id << "\n";
    std::cout << "tick " << state.tick << "\n";
    log_separator();

    print_snapshot_started_block(state);
}

void handle_snapshot_state(RaceState& state, const Message& message) {
    const int advertised_leader_node_id =
    (extract_advertised_leader_node_id(message) != 0)
        ? extract_advertised_leader_node_id(message)
        : message.sender_node_id;

    if (advertised_leader_node_id != 0 &&
        message.sender_node_id != advertised_leader_node_id) {
        return;
    }

    state.snapshot_in_progress = true;
    state.term = std::max(state.term, message.term);
    state.leader_node_id = advertised_leader_node_id;
    state.is_leader = (state.leader_node_id == state.local_node_id);
    state.leader_alive = true;
    state.last_leader_message_ms = now_ms();

    if (message.payload.contains("tick")) {
        state.tick = std::max(state.tick, message.payload.value("tick", state.tick));
    }

    if (message.payload.contains("snapshot") &&
        message.payload.at("snapshot").is_object()) {
        state.last_snapshot = snapshot_from_json(message.payload.at("snapshot"));
        state.has_snapshot = true;
        state.snapshot_in_progress = false;
    }

    if (state.is_leader) {
        return;
    }

    print_last_snapshot_block(state);
}

void handle_election(
    TcpTransport& transport,
    RaceState& state,
    const Message& message,
    std::uint64_t& election_started_ms
) {
    register_remote_candidate_if_present(state, message);

    if (!payload_has_candidate(message.payload)) {
        return;
    }

    const ElectionCandidateInfo candidate =
        candidate_from_payload(message.payload);

    const ElectionCandidateInfo local_candidate = build_local_candidate_info(state);
    if (!is_candidate_better_than(local_candidate, candidate)) {
        return;
    }

    evaluate_leader_on_node_join(
        state,
        candidate.node_id,
        candidate.position_m,
        candidate.startup_sequence,
        candidate.startup_timestamp_ms
    );

    const Message ok_msg = make_message(
        MessageType::OK,
        state.local_node_id,
        message.sender_node_id,
        std::max(state.term, message.term),
        {{"respondernodeid", state.local_node_id}}
    );

    for (const auto& peer : state.peers) {
        if (peer.node_id == message.sender_node_id) {
            send_message_to_peer(transport, peer, ok_msg);
            break;
        }
    }

    /*log_event_header("OK_SENT");
    std::cout << "from_node " << state.local_node_id << "\n";
    std::cout << "to_node " << message.sender_node_id << "\n";
    log_separator();*/

    print_candidate_block(candidate, "REMOTE_ELECTION_CANDIDATE");

    if (!state.election_in_progress) {
        start_election(transport, state, election_started_ms);
    }
}

void handle_ok(
    RaceState& state,
    const Message&,
    std::uint64_t& election_started_ms
) {
    state.received_ok = true;
    state.election_in_progress = true;
    state.last_leader_message_ms = now_ms();
    election_started_ms = now_ms();

    /*  log_event_header("OK_RECEIVED");
    std::cout << "local_node " << state.local_node_id << "\n";
    std::cout << "responder_node_id "
              << message.payload.value("respondernodeid", message.sender_node_id)
              << "\n";
    log_separator(); */
}

void handle_coordinator(
    TcpTransport& transport,
    RaceState& state,
    const Message& message
) {
    (void)transport;

    register_remote_candidate_if_present(state, message);

    int new_leader_node_id = extract_advertised_leader_node_id(message);
    if (new_leader_node_id == 0) {
        new_leader_node_id = message.sender_node_id;
    }

    // Always log the coordinator/leader announcement *immediately* for followers
    const bool leadership_changed = (state.leader_node_id != new_leader_node_id);
    state.leader_node_id = new_leader_node_id;
    state.leader_alive = true;
    state.leader_monitoring_enabled = !state.is_leader;

    // Print elected block for followers when leadership changed
    if (!state.is_leader && leadership_changed) {
        print_leader_elected_block(state);
    }

    if (state.demo_failure_enabled &&
        state.demo_node_offline &&
        state.local_node_id == state.demo_failure_target_node_id) {
        return;
    }

    const int incoming_term = message.payload.value("term", message.term);
    const std::uint64_t incoming_election_id =
        message.payload.value<std::uint64_t>("election_id", 0);


    if (incoming_term < state.term) {
        return;
    }

    if (incoming_term == state.term &&
        new_leader_node_id == state.leader_node_id &&
        incoming_election_id <= state.election_id) {
        return;
    }

    state.term = std::max(state.term, incoming_term);
    state.election_id = std::max(state.election_id, incoming_election_id);

    state.leader_node_id = new_leader_node_id;
    state.is_leader = (new_leader_node_id == state.local_node_id);
    state.election_initiator_node_id =
        message.payload.value("election_initiator_node_id", message.sender_node_id);
    state.election_cause =
        message.payload.value("election_cause", std::string("coordinator-received"));

    state.leader_alive = true;
    state.leader_monitoring_enabled = !state.is_leader;
    state.election_in_progress = false;
    state.received_ok = false;
    state.coordinator_announced = true;
    state.last_leader_message_ms = now_ms();

        const bool local_became_new_leader =
        state.race_started &&
        state.is_leader &&
        leadership_changed;

    // Preserve original logging/announcement behavior for followers:
    // only set handoff flags when this node itself *became* leader (not on followers).
    if (local_became_new_leader && state.local_node_id == state.leader_node_id) {
        state.pause_tick_after_leader_handoff = true;
        state.skip_replication_on_first_tick_after_handoff = true;
    } else {
        // followers must still observe and log the new leader immediately
        state.pause_tick_after_leader_handoff = false;
        state.skip_replication_on_first_tick_after_handoff = false;
    }

    if (message.sender_node_id == state.local_node_id) {
        return;
    }

    log_event_header("COORDINATOR_RECEIVED");
    std::cout << "local_node_id=" << state.local_node_id << '\n';
    std::cout << "leader_node_id=" << state.leader_node_id << '\n';
    std::cout << "is_leader=" << (state.is_leader ? "true" : "false") << '\n';
    std::cout << "term=" << state.term << '\n';
    std::cout << "election_id=" << state.election_id << '\n';
    std::cout << "election_cause=" << state.election_cause << '\n';
    log_separator();

    print_leader_elected_block(state);
}

void handle_shutdown(
    RaceState& state,
    const Message& message,
    volatile std::sig_atomic_t& running_flag
) {
    
    /*if (payload_has_current_leader_node_id(message.payload)) {
        state.leader_node_id =
            current_leader_node_id_from_payload(message.payload);
    } else {
        state.leader_node_id =
            message.payload.value("leadernodeid", message.sender_node_id);
    }*/

    state.leader_node_id = extract_advertised_leader_node_id(message);
    if (state.leader_node_id == 0) {
        state.leader_node_id = message.sender_node_id;
    }

    state.is_leader = (state.leader_node_id == state.local_node_id);
    state.leader_alive = false;
    state.race_finished = true;

    log_event_header("SHUTDOWN_RECEIVED");
    std::cout << "local_node " << state.local_node_id << "\n";
    std::cout << "leader_node_id " << state.leader_node_id << "\n";
    std::cout << "reason "
              << message.payload.value("reason", std::string("unknown")) << "\n";
    log_separator();

    print_shutdown_block(state.local_node_id, state.leader_node_id);
    running_flag = 0;
}

} // namespace

void send_hello_to_peers(TcpTransport& transport, const RaceState& state) {
    if (demo_leader_is_offline(state)) {
        return;
    }

    nlohmann::json payload = nlohmann::json::object();
    payload["nodeid"] = state.local_node_id;
    payload["term"] = state.term;
    payload = with_candidate(payload, build_local_candidate_info(state));

    if (state.coordinator_announced && state.leader_node_id != 0) {
        set_advertised_leader(payload, state.leader_node_id);
    }
    /*
         if (state.leader_node_id != 0) {
            payload = with_current_leader_node_id(payload, state.leader_node_id);
        }
    */
   

    const Message msg = make_message(
        MessageType::HELLO,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    broadcast_message(transport, state.peers, msg);

    log_event_header("HELLO_BROADCAST");
    std::cout << "local_node " << state.local_node_id << "\n";
    //std::cout << "known_leader_node_id " << state.leader_node_id << "\n";
    std::cout << "known_leader_node_id "
            << ((state.coordinator_announced && state.leader_node_id != 0)
                    ? state.leader_node_id
                    : 0)
            << "\n";
    log_separator();

    print_candidate_block(
        build_local_candidate_info(state),
        "HELLO_LOCAL_CANDIDATE"
    );
}

void send_ready_to_leader(TcpTransport& transport, const RaceState& state) {
    if (state.leader_node_id == 0) {
        return;
    }

    if (state.leader_node_id == state.local_node_id) {
        return;
    }

    if (state.all_nodes_ready) {
        return;
    }

    for (const auto& peer : state.peers) {
        if (peer.node_id != state.leader_node_id) {
            continue;
        }

        nlohmann::json payload = nlohmann::json::object();
        payload["nodeid"] = state.local_node_id;
        payload = with_candidate(payload, build_local_candidate_info(state));
        set_advertised_leader(payload, state.leader_node_id);

        const Message msg = make_message(
            MessageType::READY,
            state.local_node_id,
            state.leader_node_id,
            state.term,
            payload
        );

        send_message_to_peer(transport, peer, msg);
        return;
    }
}

void send_start_race(TcpTransport& transport, RaceState& state) {
    if (state.start_race_broadcast_sent || state.race_started) {
        return;
    }

    nlohmann::json payload = nlohmann::json::object();
    payload["term"] = state.term;
    payload = with_candidate(payload, build_local_candidate_info(state));
    set_advertised_leader(payload, state.local_node_id);

    const Message msg = make_message(
        MessageType::START_RACE,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    state.leader_node_id = state.local_node_id;
    state.is_leader = true;
    state.race_started = true;
    state.race_start_time_ms = now_ms();
    state.leader_monitoring_enabled = true;
    state.leader_alive = true;
    state.last_leader_message_ms = state.race_start_time_ms;
    state.received_ok = false;
    state.election_in_progress = false;
    state.coordinator_announced = true;
    state.tick = 0;
    state.demo_failure_armed = false;
    state.demo_failure_active = false;
    state.demo_failure_done = false;
    state.demo_rejoin_sent = false;
    state.demo_failure_start_tick = -1;
    state.last_snapshot_sent_tick = -1;
    state.start_race_broadcast_sent = true;

        state.demo_failure_armed = false;
    state.demo_failure_active = false;
    state.demo_failure_done = false;
    state.demo_rejoin_sent = false;
    state.demo_failure_start_tick = -1;
    state.demo_node_offline = false;
    state.demo_node_rejoined = false;
    state.demo_original_leader_node_id = state.local_node_id;
    state.demo_active_nodes_count = state.expected_nodes;
    state.pause_tick_after_leader_handoff = false;
    state.last_snapshot_sent_tick = -1;
    state.start_race_broadcast_sent = true;

    log_event_header("START_RACE_BROADCAST");
    std::cout << "leader_node_id " << state.local_node_id << "\n";
    std::cout << "term " << state.term << "\n";
    log_separator();

    broadcast_message(transport, state.peers, msg);
}

void send_state_replication(TcpTransport& transport, const RaceState& state) {
    if (demo_leader_is_offline(state)) {
        return;
    }
    nlohmann::json payload = build_replication_payload(state);
    //payload = with_current_leader_node_id(payload, state.local_node_id);
    set_advertised_leader(payload, state.local_node_id);

    const Message msg = make_message(
        MessageType::STATE_REPLICATION,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    broadcast_message(transport, state.peers, msg);
    print_replication_block(state);
}

void send_snapshot_marker(TcpTransport& transport, const RaceState& state) {
    
    if (demo_leader_is_offline(state)) {
        return;
    }

    nlohmann::json payload = nlohmann::json::object();
   // payload["leadernodeid"] = state.leader_node_id;
    payload["tick"] = state.tick;
    payload["term"] = state.term;
    set_advertised_leader(payload, state.leader_node_id);

    /*
        if (state.leader_node_id != 0) {
            payload = with_current_leader_node_id(payload, state.leader_node_id);
        }
    */
    

    const Message msg = make_message(
        MessageType::SNAPSHOT_MARKER,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    broadcast_message(transport, state.peers, msg);

    log_event_header("SNAPSHOT_MARKER_BROADCAST");
    std::cout << "leader_node_id " << state.leader_node_id << "\n";
    std::cout << "tick " << state.tick << "\n";
    std::cout << "term " << state.term << "\n";
    log_separator();

    print_snapshot_started_block(state);
}

void send_snapshot_state(TcpTransport& transport, const RaceState& state) {
   if (demo_leader_is_offline(state)) {
        return;
    }
    nlohmann::json payload = nlohmann::json::object();
    //payload["leadernodeid"] = state.leader_node_id;
    payload["tick"] = state.tick;
    payload["term"] = state.term;
    payload["snapshot"] = snapshot_to_json(state.last_snapshot);
    set_advertised_leader(payload, state.leader_node_id);

    /*
        if (state.leader_node_id != 0) {
            payload = with_current_leader_node_id(payload, state.leader_node_id);
        }
    */
    

    const Message msg = make_message(
        MessageType::SNAPSHOT_STATE,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    broadcast_message(transport, state.peers, msg);

    log_event_header("SNAPSHOT_STATE_BROADCAST");
    std::cout << "leader_node_id " << state.leader_node_id << "\n";
    std::cout << "tick " << state.tick << "\n";
    std::cout << "term " << state.term << "\n";
    log_separator();

    //print_last_snapshot_block(state);
}

void send_shutdown(TcpTransport& transport, const RaceState& state) {
    
    if (demo_leader_is_offline(state)) {
        return;
    }

    nlohmann::json payload = nlohmann::json::object();
    //payload["leadernodeid"] = state.local_node_id;
    payload["tick"] = state.tick;
    payload["reason"] = "race_finished";
    set_advertised_leader(payload, state.local_node_id);
    //payload = with_current_leader_node_id(payload, state.local_node_id);

    const Message msg = make_message(
        MessageType::SHUTDOWN,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    broadcast_message(transport, state.peers, msg);

    log_event_header("SHUTDOWN_BROADCAST");
    std::cout << "leader_node_id " << state.local_node_id << "\n";
    std::cout << "tick " << state.tick << "\n";
    log_separator();
}

void send_coordinator(TcpTransport& transport, RaceState& state) {
    if (demo_leader_is_offline(state)) {
        return;
    }
    nlohmann::json payload = nlohmann::json::object();
    payload["leader_node_id"] = state.local_node_id;
    payload["term"] = state.term;
    payload["election_id"] = state.election_id;
    payload["election_initiator_node_id"] = state.election_initiator_node_id;
    payload["election_cause"] = state.election_cause;
    payload = with_candidate(payload, build_local_candidate_info(state));
    set_advertised_leader(payload, state.local_node_id);

    const Message msg = make_message(
        MessageType::COORDINATOR,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    broadcast_message(transport, state.peers, msg);

    const bool leadership_changed =
        state.leader_node_id != state.local_node_id;

    state.is_leader = true;
    state.leader_node_id = state.local_node_id;
    state.leader_alive = true;
    state.election_in_progress = false;
    state.received_ok = false;
    state.last_leader_message_ms = now_ms();
    
    const bool local_became_new_leader = state.leader_node_id != state.local_node_id;

    // Only arm the handoff pause on the node that is actually becoming leader.
    if (local_became_new_leader && state.local_node_id == state.leader_node_id) {
        state.pause_tick_after_leader_handoff = true;
        state.skip_replication_on_first_tick_after_handoff = true;
    } else {
        state.pause_tick_after_leader_handoff = false;
        state.skip_replication_on_first_tick_after_handoff = false;
    }

    log_event_header("COORDINATOR_BROADCAST");
    std::cout << "new_leader_node_id=" << state.local_node_id << '\n';
    std::cout << "term=" << state.term << '\n';
    std::cout << "election_id=" << state.election_id << '\n';
    std::cout << "election_cause=" << state.election_cause << '\n';
    log_separator();

    print_candidate_block(
        build_local_candidate_info(state),
        "COORDINATOR_CANDIDATE"
    );
    //print_leader_elected_block(state);
}

std::vector<PeerAddress> better_candidate_peers(const RaceState& state) {
    std::vector<PeerAddress> result;
    const ElectionCandidateInfo local = build_local_candidate_info(state);

    for (const auto& peer : state.peers) {
        const NodePresence* presence = find_node_presence(state, peer.node_id);
        if (presence == nullptr || !presence->active) {
            continue;
        }

        ElectionCandidateInfo remote;
        remote.node_id = presence->node_id;
        remote.position_m = presence->track_position_m;
        remote.startup_sequence = presence->startup_sequence;
        remote.startup_timestamp_ms = presence->startup_time_ms;

        if (is_candidate_better_than(remote, local)) {
            result.push_back(peer);
        }
    }

    return result;
}

void start_election(
    TcpTransport& transport,
    RaceState& state,
    std::uint64_t& election_started_ms
) {
    if (state.election_in_progress) {
        return;
    }

    state.election_in_progress = true;
    state.received_ok = false;
    state.leader_alive = false;
    state.coordinator_announced = false;
    state.term += 1;
    state.election_id += 1;

    if (state.election_initiator_node_id == 0) {
        state.election_initiator_node_id = state.local_node_id;
    }

    if (state.election_cause.empty()) {
        state.election_cause = "unspecified";
    }

    election_started_ms = now_ms();
    const auto better_peers = better_candidate_peers(state);

    print_leader_election_started_block(state.local_node_id);
    print_known_nodes_block(state);

    if (better_peers.empty()) {
        state.coordinator_announced = true;
        send_coordinator(transport, state);
        return;
    }

    nlohmann::json payload = nlohmann::json::object();
    payload["candidate_node_id"] = state.local_node_id;
    payload["term"] = state.term;
    payload["election_id"] = state.election_id;
    payload["election_initiator_node_id"] = state.election_initiator_node_id;
    payload["election_cause"] = state.election_cause;
    payload = with_candidate(payload, build_local_candidate_info(state));

    set_advertised_leader(payload, state.leader_node_id);

    const Message msg = make_message(
        MessageType::ELECTION,
        state.local_node_id,
        0,
        state.term,
        payload
    );

    for (const auto& peer : better_peers) {
        send_message_to_peer(transport, peer, msg);
    }
}

void maybe_finish_election_without_ok(
    TcpTransport& transport,
    RaceState& state,
    std::uint64_t election_started_ms
) {
    if (!state.election_in_progress || state.received_ok) {
        return;
    }

    const std::uint64_t elapsed = now_ms() - election_started_ms;
    if (elapsed < static_cast<std::uint64_t>(dsrcommon::ELECTION_TIMEOUT_MS)) {
        return;
    }

    send_coordinator(transport, state);
}

void maybe_restart_election_waiting_coordinator(
    TcpTransport& transport,
    RaceState& state,
    std::uint64_t& election_started_ms
) {
    if (!state.election_in_progress || !state.received_ok) {
        return;
    }

    if (state.leader_node_id != 0 && state.leader_alive && state.coordinator_announced) {
        return;
    }

    const std::uint64_t elapsed = now_ms() - election_started_ms;
    if (elapsed < static_cast<std::uint64_t>(dsrcommon::COORDINATOR_TIMEOUT_MS)) {
        return;
    }

    log_event_header("COORDINATOR_TIMEOUT");
    std::cout << "local_node " << state.local_node_id << "\n";
    std::cout << "last_known_leader_node_id " << state.leader_node_id << "\n";
    std::cout << "elapsed_ms " << elapsed << "\n";
    log_separator();

    state.election_in_progress = false;
    state.received_ok = false;
    start_election(transport, state, election_started_ms);
}

void check_leader_timeout(
    TcpTransport& transport,
    RaceState& state,
    std::uint64_t& election_started_ms
) {
    if (!state.race_started ||
        state.is_leader ||
        !state.leader_monitoring_enabled ||
        state.race_finished ||
        state.election_in_progress) {
        return;
    }

    if (state.leader_node_id == 0) {
        return;
    }

    const NodePresence* current_leader =
        find_node_presence(state, state.leader_node_id);

    if (current_leader != nullptr && current_leader->active && state.leader_alive) {
        const std::uint64_t elapsed = now_ms() - state.last_leader_message_ms;
        if (elapsed < static_cast<std::uint64_t>(dsrcommon::LEADER_TIMEOUT_MS)) {
            return;
        }
    }

    const std::uint64_t elapsed =
        now_ms() - state.last_leader_message_ms;

    if (elapsed < static_cast<std::uint64_t>(dsrcommon::LEADER_TIMEOUT_MS)) {
        return;
    }

    const int failed_leader_node_id = state.leader_node_id;

    if (failed_leader_node_id != 0) {
        const NodePresence* failed =
            find_node_presence(state, failed_leader_node_id);

        if (failed != nullptr) {
            upsert_node_presence(
                state,
                failed_leader_node_id,
                failed->track_position_m,
                failed->startup_sequence,
                failed->startup_time_ms,
                false
            );
        }
    }

    refresh_demo_active_nodes_count(state);

    state.leader_alive = false;
    state.election_cause = "leader-timeout";
    state.election_initiator_node_id = state.local_node_id;

    recompute_leader_from_known_nodes(state);

    log_event_header("LEADER_TIMEOUT");
    std::cout << "local_node_id=" << state.local_node_id << '\n';
    std::cout << "last_leader_node_id=" << failed_leader_node_id << '\n';
    std::cout << "elapsed_ms=" << elapsed << '\n';
    std::cout << "election_cause=" << state.election_cause << '\n';
    log_separator();

    print_last_snapshot_block(state);

    start_election(transport, state, election_started_ms);
}


void handle_incoming_message(
    TcpTransport& transport,
    RaceState& state,
    const std::string& raw_message,
    std::uint64_t& election_started_ms,
    bool& final_result_printed,
    volatile std::sig_atomic_t& running_flag
) {
    Message message;

    try {
        message = deserialize_message(raw_message);
    } catch (const std::exception& ex) {
        log_event_header("MESSAGE_PARSE_ERROR");
        std::cout << "local_node " << state.local_node_id << "\n";
        std::cout << "error " << ex.what() << "\n";
        log_separator();
        return;
    }

    if (demo_leader_is_offline(state)) {
        /*log_event_header("DEMO_LEADER_OFFLINE_DROP");
        std::cout << "local_node " << state.local_node_id << "\n";
        std::cout << "sender_node_id " << message.sender_node_id << "\n";
        std::cout << "dropped_message_type " << static_cast<int>(message.type) << "\n";
        log_separator();*/
        return;
    }

    switch (message.type) {
        case MessageType::HELLO:
            handle_hello(transport, state, message, election_started_ms);
            break;
        case MessageType::READY:
            handle_ready(transport, state, message);
            break;
        case MessageType::START_RACE:
            handle_start_race(state, message);
            break;
        case MessageType::STATE_REPLICATION:
            handle_state_replication(state, message, final_result_printed);
            break;
        case MessageType::SNAPSHOT_MARKER:
            handle_snapshot_marker(state, message);
            break;
        case MessageType::SNAPSHOT_STATE:
            handle_snapshot_state(state, message);
            break;
        case MessageType::ELECTION:
            handle_election(transport, state, message, election_started_ms);
            break;
        case MessageType::OK:
            handle_ok(state, message, election_started_ms);
            break;
        case MessageType::COORDINATOR:
            handle_coordinator(transport, state, message);
            break;
        case MessageType::SHUTDOWN:
            handle_shutdown(state, message, running_flag);
            break;
        default:
            log_event_header("UNKNOWN_MESSAGE");
            std::cout << "local_node " << state.local_node_id << "\n";
            log_separator();
            break;
    }
}

NodeConfig build_config_from_args(int argc, char* argv[]) {
    if (argc < 2) {
        throw std::runtime_error("Uso: ./bin/skate_node <node_id>");
    }

    const int node_id = std::stoi(argv[1]);
    return dsr::node::build_node_config(node_id);
}

} // namespace dsr::app