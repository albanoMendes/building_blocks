#include <chrono>
#include <csignal>
#include <cstdint>
#include <exception>
#include <iostream>
#include <thread>
#include <vector>

#include "app/node_logging.hpp"
#include "app/node_runtime.hpp"
#include "common/constants.hpp"
#include "network/tcp_transport.hpp"
#include "race/race_state.hpp"

namespace {

volatile std::sig_atomic_t g_running = 1;

void signal_handler(int) {
    g_running = 0;
}

bool leader_is_in_demo_failure(const dsr::race::RaceState& state) {
    return state.demo_failure_enabled &&
           state.race_started &&
           !state.race_finished &&
           state.local_node_id == state.demo_failure_target_node_id &&
           state.demo_node_offline;
}

void maybe_rejoin_demo_node(
    dsr::network::TcpTransport&,
    dsr::race::RaceState&,
    std::uint64_t&
) {
    // Nodo caído não volta mais nesta demo.
}

void maybe_activate_demo_failure(dsr::race::RaceState& state) {
    
    if (!state.demo_failure_enabled ||
        state.demo_failure_done ||
        state.demo_node_offline ||
        !state.race_started ||
        state.race_finished) {
        // do nothing until the leader (target) actually is the leader at trigger tick
        return;
    }

    // Only the actual leader node should trigger demo failure logic.
    if (!(state.is_leader && state.local_node_id == state.demo_failure_target_node_id)) {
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
    state.leader_alive = false;
    state.is_leader = false;
    state.leader_monitoring_enabled = false;

    dsr::app::log_event_header("DEMO_LEADER_FAILURE_TRIGGERED");
    std::cout << "leader_node_id " << state.local_node_id << "\n";
    std::cout << "tick " << state.tick << "\n";
    std::cout << "demo_failure_return_tick " << state.demo_failure_return_tick << "\n";
    std::cout << "demo_active_nodes_count " << state.demo_active_nodes_count << "\n";
    dsr::app::log_separator();
}

} // namespace

int main(int argc, char* argv[]) {
    using dsr::app::build_config_from_args;
    using dsr::app::check_leader_timeout;
    using dsr::app::handle_incoming_message;
    using dsr::app::log_event_header;
    using dsr::app::log_separator;
    using dsr::app::maybe_finish_election_without_ok;
    using dsr::app::maybe_restart_election_waiting_coordinator;
    using dsr::app::send_hello_to_peers;
    using dsr::app::send_shutdown;
    using dsr::app::send_snapshot_marker;
    using dsr::app::send_snapshot_state;
    using dsr::app::send_state_replication;
    using dsr::network::TcpTransport;
    using dsr::race::capture_snapshot;
    using dsr::race::create_initial_race_state;
    using dsr::race::now_ms;
    using dsr::race::print_final_scoreboard_block;
    using dsr::race::print_finish_order_block;
    using dsr::race::update_race_tick;

    try {
        std::signal(SIGINT, signal_handler);
        std::signal(SIGTERM, signal_handler);

        const dsr::node::NodeConfig config = build_config_from_args(argc, argv);

        TcpTransport transport(config.listen_port);

        dsr::race::RaceState state = create_initial_race_state(
            config.local_node_id,
            false,
            config.expected_nodes,
            dsrcommon::DEFAULT_RACE_LENGTH_M,
            config.peers
        );

        state.local_track_position_m = config.local_marker.position_m;
        state.local_startup_sequence = config.startup_sequence;
        state.local_startup_time_ms = config.startup_timestamp_ms;

        dsr::race::upsert_node_presence(
            state,
            state.local_node_id,
            state.local_track_position_m,
            state.local_startup_sequence,
            state.local_startup_time_ms,
            true
        );

        state.demo_failure_enabled = true;
        state.demo_failure_armed = false;
        state.demo_failure_active = false;
        state.demo_failure_done = false;
        state.demo_rejoin_sent = false;
        state.demo_failure_target_node_id = 3;
        state.demo_failure_trigger_tick = dsrcommon::DEMO_LEADER_FAILURE_TICK;
        state.demo_failure_return_tick = dsrcommon::DEMO_LEADER_FAILURE_TICK + 4;
        state.demo_failure_start_tick = -1;
        state.demo_failure_duration_ticks = 4;
        state.demo_node_offline = false;
        state.demo_node_rejoined = false;
        state.demo_original_leader_node_id = 0;
        state.demo_active_nodes_count = state.expected_nodes;
        state.pause_tick_after_leader_handoff = false;
        state.skip_replication_on_first_tick_after_handoff = false;
        state.suppress_rejoin_triggered_election = false;
        state.allow_rejoin_as_leader = false;

        bool final_result_printed = false;
        bool shutdown_sent = false;
        std::uint64_t election_started_ms = 0;
        const std::uint64_t bootstrap_now = now_ms();
        std::uint64_t last_tick_ms = bootstrap_now;

        log_event_header("NODE_BOOTSTRAP");
        std::cout << "local_node_id " << config.local_node_id << "\n";
        std::cout << "listen_port " << config.listen_port << "\n";
        std::cout << "expected_nodes " << config.expected_nodes << "\n";
        std::cout << "provisional_leader_on_bootstrap "
                  << (config.provisional_leader_on_bootstrap ? "true" : "false")
                  << "\n";
        std::cout << "startup_sequence " << state.local_startup_sequence << "\n";
        std::cout << "startup_timestamp_ms " << state.local_startup_time_ms << "\n";
        std::cout << "local_marker.position_m " << state.local_track_position_m << "\n";
        std::cout << "demo_failure_target_node_id " << state.demo_failure_target_node_id << "\n";
        std::cout << "demo_failure_trigger_tick " << state.demo_failure_trigger_tick << "\n";
        std::cout << "demo_failure_return_tick " << state.demo_failure_return_tick << "\n";
        log_separator();

        send_hello_to_peers(transport, state);

        while (g_running) {
            for (const auto& raw_message : transport.poll()) {
                handle_incoming_message(
                    transport,
                    state,
                    raw_message,
                    election_started_ms,
                    final_result_printed,
                    g_running
                );
            }

            maybe_rejoin_demo_node(transport, state, last_tick_ms);

            if (!leader_is_in_demo_failure(state)) {
                if (state.race_started) {
                    check_leader_timeout(transport, state, election_started_ms);
                }

                maybe_finish_election_without_ok(transport, state, election_started_ms);
                maybe_restart_election_waiting_coordinator(
                    transport,
                    state,
                    election_started_ms
                );
            }

            const std::uint64_t current_ms = now_ms();

            if (state.race_started &&
                state.race_start_time_ms != 0 &&
                last_tick_ms < state.race_start_time_ms) {
                last_tick_ms = state.race_start_time_ms;
            }

            if (leader_is_in_demo_failure(state)) {
            state.leader_alive = false;
            state.leader_monitoring_enabled = false;
        }

        // If leader changed in this iteration (coordinator processed), ensure followers
        // and new leader realign last_tick_ms to avoid large accumulated deltas.
        // We detect leadership change by comparing last known advertised leader to current.
        static int last_seen_leader = 0;
        if (last_seen_leader != state.leader_node_id) {
            last_seen_leader = state.leader_node_id;
            // only adjust last_tick_ms on the local process when we are leader
            if (state.is_leader) {
                last_tick_ms = now_ms();
                // ensure handoff pause only applies to the new leader (see node_runtime changes)
                state.pause_tick_after_leader_handoff = true;
                state.skip_replication_on_first_tick_after_handoff = true;
            }
    }

            if (state.is_leader &&
                state.race_started &&
                !state.race_finished &&
                !leader_is_in_demo_failure(state)) {
                const std::uint64_t tick_elapsed = current_ms - last_tick_ms;

                if (tick_elapsed >=
                    static_cast<std::uint64_t>(dsrcommon::RACE_TICK_INTERVAL_MS)) {
                    if (state.pause_tick_after_leader_handoff) {
                        state.pause_tick_after_leader_handoff = false;
                        last_tick_ms = current_ms;
                    } else {
                        const double delta_seconds =
                            static_cast<double>(tick_elapsed) / 1000.0;

                        update_race_tick(state, delta_seconds);
                        last_tick_ms = current_ms;

                        const bool should_publish_this_tick =
                            !state.skip_replication_on_first_tick_after_handoff;

                        if (state.skip_replication_on_first_tick_after_handoff) {
                            state.skip_replication_on_first_tick_after_handoff = false;
                        }

                        if (should_publish_this_tick) {
                            send_state_replication(transport, state);

                            maybe_activate_demo_failure(state);

                            if (!leader_is_in_demo_failure(state) &&
                                state.tick > 0 &&
                                (state.tick % dsrcommon::SNAPSHOT_EVERY_N_TICKS) == 0 &&
                                state.last_snapshot_sent_tick != state.tick) {
                                capture_snapshot(state);
                                send_snapshot_marker(transport, state);
                                send_snapshot_state(transport, state);
                                state.last_snapshot_sent_tick = state.tick;
                            }
                        }
                    }
                }
            }

            if (state.race_finished && !final_result_printed) {
                print_finish_order_block(state);
                print_final_scoreboard_block(state);
                final_result_printed = true;
            }

            if (state.is_leader && state.race_finished && !shutdown_sent) {
                send_shutdown(transport, state);
                shutdown_sent = true;
            }

            std::this_thread::sleep_for(
                std::chrono::milliseconds(dsrcommon::MAIN_LOOP_SLEEP_MS)
            );
        }

        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FATAL]\n";
        std::cerr << "error " << ex.what() << "\n";
        return 1;
    }
}