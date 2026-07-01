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
           (state.demo_failure_active || state.demo_failure_done);
}

} // namespace

int main(int argc, char* argv[]) {
    using dsr::app::build_config_from_args;
    using dsr::app::check_leader_timeout;
    using dsr::app::handle_incoming_message;
    using dsr::app::log_event_header;
    using dsr::app::log_separator;
    //using dsr::app::maybe_emit_periodic_hello;
    using dsr::app::maybe_finish_election_without_ok;
    using dsr::app::maybe_restart_election_waiting_coordinator;
    using dsr::app::send_hello_to_peers;
    using dsr::app::send_ready_to_leader;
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
        log_separator();

        send_hello_to_peers(transport, state);
        //std::uint64_t last_hello_ms = now_ms();

        //state.ready_nodes.clear();
        //state.all_nodes_ready = false;
        //state.ready_sent_to_leader = false;
        //state.coordinator_announced = false;
        //state.start_race_broadcast_sent = false;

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

            if (state.is_leader &&
                state.local_node_id == state.demo_failure_target_node_id &&
                state.race_started &&
                !state.race_finished &&
                state.demo_failure_enabled &&
                !state.demo_failure_done &&
                !state.demo_failure_active &&
                state.tick >= dsrcommon::DEMO_LEADER_FAILURE_TICK) {
                state.demo_failure_armed = true;
                state.demo_failure_active = true;
                state.demo_failure_done = true;
                state.demo_failure_start_tick = state.tick;
                state.demo_rejoin_sent = false;
                state.leader_alive = false;
                state.leader_monitoring_enabled = false;
            }

            if (leader_is_in_demo_failure(state)) {
                state.leader_alive = false;
                state.leader_monitoring_enabled = false;
            }
            /*
            const std::uint64_t demo_failure_duration_ms =
                static_cast<std::uint64_t>(state.demo_failure_duration_ticks) *
                static_cast<std::uint64_t>(dsrcommon::RACE_TICK_INTERVAL_MS);

            if (leader_is_in_demo_failure(state) &&
                current_ms - state.demo_failure_start_ms >= demo_failure_duration_ms) {
                state.demo_failure_active = false;
                state.demo_failure_done = true;
                state.demo_rejoin_sent = false;

                log_event_header("DEMO_LEADER_REJOIN_DISABLED");
                std::cout << "leader_node_id=" << state.local_node_id << '\n';
                std::cout << "tick=" << state.tick << '\n';
                std::cout << "reason=demo-rejoin-disabled-until-race-end" << '\n';
                log_separator();

                last_hello_ms = current_ms;
                last_replication_ms = current_ms;
                last_snapshot_ms = current_ms;
                last_tick_ms = current_ms;
            }
            */
            if (state.is_leader &&
                state.race_started &&
                !state.race_finished &&
                !leader_is_in_demo_failure(state)) {
                const std::uint64_t tick_elapsed = current_ms - last_tick_ms;

                if (tick_elapsed >=
                    static_cast<std::uint64_t>(dsrcommon::RACE_TICK_INTERVAL_MS)) {
                    const double delta_seconds =
                        static_cast<double>(tick_elapsed) / 1000.0;

                    update_race_tick(state, delta_seconds);
                    last_tick_ms = current_ms;

                    send_state_replication(transport, state);

                    if (state.tick > 0 &&
                        (state.tick % dsrcommon::SNAPSHOT_EVERY_N_TICKS) == 0 &&
                        state.last_snapshot_sent_tick != state.tick) {
                        capture_snapshot(state);
                        send_snapshot_marker(transport, state);
                        send_snapshot_state(transport, state);
                        state.last_snapshot_sent_tick = state.tick;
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