#include "node/node_config.hpp"

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace dsr::node {
namespace {

std::uint64_t current_timestamp_ms() {
    const auto now = std::chrono::system_clock::now();
    const auto epoch_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()
        ).count();

    return static_cast<std::uint64_t>(epoch_ms);
}

void validate_node_id(int node_id) {
    if (node_id <= 0) {
        throw std::invalid_argument("node_id must be greater than zero");
    }
}

void validate_demo_topology_constraints(
    int expected_nodes,
    const std::vector<ControlPoint>& control_points
) {
    if (expected_nodes <= 0) {
        throw std::invalid_argument("expected_nodes must be greater than zero");
    }

    if (control_points.empty()) {
        throw std::invalid_argument("control_points cannot be empty");
    }
}

} // namespace

int port_for_node(int node_id) {
    validate_node_id(node_id);
    return 5000 + node_id;
}

std::vector<ControlPoint> default_control_points() {
    return {
        ControlPoint{1, 25.0, "CHECKPOINT_1", "🔵"},
        ControlPoint{2, 50.0, "CHECKPOINT_2", "🟢"},
        ControlPoint{3, 75.0, "CHECKPOINT_3", "🟣"}
    };
}

NodeMarker choose_marker_for_node(
    int node_id,
    const std::vector<ControlPoint>& control_points
) {
    validate_node_id(node_id);

    if (control_points.empty()) {
        throw std::invalid_argument("control_points cannot be empty");
    }

    NodeMarker marker;
    marker.node_id = node_id;

    const std::size_t direct_index =
        static_cast<std::size_t>(node_id - 1);

    if (direct_index < control_points.size()) {
        const ControlPoint& selected = control_points.at(direct_index);
        marker.position_m = selected.position_m;
        marker.control_point_index = selected.index;
        marker.label = selected.label;
        marker.flag_emoji = selected.flag_emoji;
        return marker;
    }

    marker.position_m = static_cast<double>(node_id * 25);
    marker.control_point_index = node_id;
    marker.label = "CHECKPOINT_" + std::to_string(node_id);
    marker.flag_emoji = "🏁";
    return marker;
}

NodeConfig build_node_config(
    int node_id,
    std::uint64_t startup_sequence
) {
    validate_node_id(node_id);

    NodeConfig config;
    config.local_node_id = node_id;
    config.host = "127.0.0.1";
    config.listen_port = port_for_node(node_id);
    config.expected_nodes = 3;

    config.startup_sequence =
        (startup_sequence == 0
             ? static_cast<std::uint64_t>(node_id)
             : startup_sequence);

    config.startup_timestamp_ms = current_timestamp_ms();
    config.provisional_leader_on_bootstrap = true;
    config.valid_control_points = default_control_points();

    validate_demo_topology_constraints(
        config.expected_nodes,
        config.valid_control_points
    );

    config.local_marker = choose_marker_for_node(
        node_id,
        config.valid_control_points
    );

    for (int candidate_id = 1; candidate_id <= config.expected_nodes; ++candidate_id) {
        if (candidate_id == node_id) {
            continue;
        }

        config.peers.push_back(
            PeerAddress{
                candidate_id,
                "127.0.0.1",
                port_for_node(candidate_id)
            }
        );
    }

    return config;
}

} // namespace dsr::node