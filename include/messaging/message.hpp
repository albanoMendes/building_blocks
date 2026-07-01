#ifndef DISTRIBUTED_SKATING_RACE_MESSAGING_MESSAGE_HPP
#define DISTRIBUTED_SKATING_RACE_MESSAGING_MESSAGE_HPP

#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

#include "common/types.hpp"

namespace dsr::messaging {

struct ElectionCandidateInfo {
    int node_id{0};
    double position_m{0.0};
    std::uint64_t startup_sequence{0};
    std::uint64_t startup_timestamp_ms{0};
};

struct Message {
    dsr::common::MessageType type{dsr::common::MessageType::HELLO};
    int sender_node_id{0};
    int receiver_node_id{0};
    int term{0};
    std::uint64_t timestamp_ms{0};
    nlohmann::json payload{nlohmann::json::object()};
};

nlohmann::json election_candidate_to_json(const ElectionCandidateInfo& candidate);
ElectionCandidateInfo election_candidate_from_json(const nlohmann::json& j);

bool payload_has_candidate(const nlohmann::json& payload);
nlohmann::json with_candidate(
    nlohmann::json payload,
    const ElectionCandidateInfo& candidate
);
nlohmann::json without_candidate(nlohmann::json payload);
ElectionCandidateInfo candidate_from_payload(const nlohmann::json& payload);

nlohmann::json with_current_leader_node_id(
    nlohmann::json payload,
    int leader_node_id
);
bool payload_has_current_leader_node_id(const nlohmann::json& payload);
int current_leader_node_id_from_payload(const nlohmann::json& payload);

std::string serialize_message(const Message& message);
std::string to_wire_message(const Message& message);
Message deserialize_message(const std::string& raw_message);

Message make_message(
    dsr::common::MessageType type,
    int sender_node_id,
    int receiver_node_id,
    int term,
    nlohmann::json payload = nlohmann::json::object(),
    std::uint64_t timestamp_ms = 0
);

} // namespace dsr::messaging

#endif