#include "messaging/message.hpp"

#include <chrono>
#include <stdexcept>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace dsr::messaging {
namespace {

std::uint64_t current_timestamp_ms() {
    const auto now = std::chrono::system_clock::now();
    const auto epoch_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()
        ).count();

    return static_cast<std::uint64_t>(epoch_ms);
}

std::string trim_line_endings(std::string raw) {
    while (!raw.empty() && (raw.back() == '\n' || raw.back() == '\r')) {
        raw.pop_back();
    }
    return raw;
}

void validate_payload_object(const nlohmann::json& payload) {
    if (!payload.is_object()) {
        throw std::runtime_error("Message payload must be a JSON object");
    }
}

void validate_node_id_non_negative(int node_id, const char* field_name) {
    if (node_id < 0) {
        throw std::runtime_error(
            std::string("Invalid negative value for '") + field_name + "'"
        );
    }
}

void validate_election_candidate_semantics(const ElectionCandidateInfo& candidate) {
    if (candidate.node_id < 0) {
        throw std::runtime_error(
            "Election candidate field 'node_id' must be non-negative"
        );
    }
}

} // namespace

nlohmann::json election_candidate_to_json(const ElectionCandidateInfo& candidate) {
    validate_election_candidate_semantics(candidate);

    return nlohmann::json{
        {"node_id", candidate.node_id},
        {"position_m", candidate.position_m},
        {"startup_sequence", candidate.startup_sequence},
        {"startup_timestamp_ms", candidate.startup_timestamp_ms}
    };
}

ElectionCandidateInfo election_candidate_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        throw std::runtime_error("Election candidate must be a JSON object");
    }

    if (!j.contains("node_id")) {
        throw std::runtime_error("Election candidate missing required field 'node_id'");
    }
    if (!j.contains("position_m")) {
        throw std::runtime_error("Election candidate missing required field 'position_m'");
    }
    if (!j.contains("startup_sequence")) {
        throw std::runtime_error("Election candidate missing required field 'startup_sequence'");
    }
    if (!j.contains("startup_timestamp_ms")) {
        throw std::runtime_error("Election candidate missing required field 'startup_timestamp_ms'");
    }

    ElectionCandidateInfo candidate;
    try {
        candidate.node_id = j.at("node_id").get<int>();
        candidate.position_m = j.at("position_m").get<double>();
        candidate.startup_sequence = j.at("startup_sequence").get<std::uint64_t>();
        candidate.startup_timestamp_ms = j.at("startup_timestamp_ms").get<std::uint64_t>();
    } catch (const std::exception& ex) {
        throw std::runtime_error(
            std::string("Invalid election candidate fields: ") + ex.what()
        );
    }

    validate_election_candidate_semantics(candidate);
    return candidate;
}

bool payload_has_candidate(const nlohmann::json& payload) {
    validate_payload_object(payload);
    return payload.contains("candidate") && !payload.at("candidate").is_null();
}

nlohmann::json with_candidate(
    nlohmann::json payload,
    const ElectionCandidateInfo& candidate
) {
    if (payload.is_null()) {
        payload = nlohmann::json::object();
    }

    validate_payload_object(payload);
    payload["candidate"] = election_candidate_to_json(candidate);
    return payload;
}

nlohmann::json without_candidate(nlohmann::json payload) {
    if (payload.is_null()) {
        return nlohmann::json::object();
    }

    validate_payload_object(payload);
    payload.erase("candidate");
    return payload;
}

ElectionCandidateInfo candidate_from_payload(const nlohmann::json& payload) {
    validate_payload_object(payload);

    if (!payload.contains("candidate")) {
        throw std::runtime_error("Payload missing required field 'candidate'");
    }

    return election_candidate_from_json(payload.at("candidate"));
}

nlohmann::json with_current_leader_node_id(
    nlohmann::json payload,
    int leader_node_id
) {
    if (payload.is_null()) {
        payload = nlohmann::json::object();
    }

    validate_payload_object(payload);

    if (leader_node_id < 0) {
        throw std::runtime_error("current_leader_node_id must be non-negative");
    }

    payload["current_leader_node_id"] = leader_node_id;
    return payload;
}

bool payload_has_current_leader_node_id(const nlohmann::json& payload) {
    validate_payload_object(payload);
    return payload.contains("current_leader_node_id") &&
           !payload.at("current_leader_node_id").is_null();
}

int current_leader_node_id_from_payload(const nlohmann::json& payload) {
    validate_payload_object(payload);

    if (!payload.contains("current_leader_node_id")) {
        throw std::runtime_error("Payload missing required field 'current_leader_node_id'");
    }

    try {
        const int leader_node_id = payload.at("current_leader_node_id").get<int>();
        if (leader_node_id < 0) {
            throw std::runtime_error(
                "Payload field 'current_leader_node_id' must be non-negative"
            );
        }
        return leader_node_id;
    } catch (const std::exception& ex) {
        throw std::runtime_error(
            std::string("Invalid payload field 'current_leader_node_id': ") + ex.what()
        );
    }
}

Message make_message(
    dsr::common::MessageType type,
    int sender_node_id,
    int receiver_node_id,
    int term,
    nlohmann::json payload,
    std::uint64_t timestamp_ms
) {
    if (payload.is_null()) {
        payload = nlohmann::json::object();
    }

    validate_payload_object(payload);
    validate_node_id_non_negative(sender_node_id, "sender_node_id");
    validate_node_id_non_negative(receiver_node_id, "receiver_node_id");

    if (term < 0) {
        throw std::runtime_error("Message field 'term' must be non-negative");
    }

    Message message;
    message.type = type;
    message.sender_node_id = sender_node_id;
    message.receiver_node_id = receiver_node_id;
    message.term = term;
    message.timestamp_ms = (timestamp_ms == 0 ? current_timestamp_ms() : timestamp_ms);
    message.payload = std::move(payload);
    return message;
}

std::string serialize_message(const Message& message) {
    validate_payload_object(message.payload);
    validate_node_id_non_negative(message.sender_node_id, "sender_node_id");
    validate_node_id_non_negative(message.receiver_node_id, "receiver_node_id");

    if (message.term < 0) {
        throw std::runtime_error("Message field 'term' must be non-negative");
    }

    const std::uint64_t timestamp =
        (message.timestamp_ms == 0 ? current_timestamp_ms() : message.timestamp_ms);

    const nlohmann::json j = {
        {"type", dsr::common::to_string(message.type)},
        {"sender_node_id", message.sender_node_id},
        {"receiver_node_id", message.receiver_node_id},
        {"term", message.term},
        {"timestamp_ms", timestamp},
        {"payload", message.payload}
    };

    return j.dump();
}

std::string to_wire_message(const Message& message) {
    std::string wire = serialize_message(message);

    if (wire.find('\n') != std::string::npos) {
        throw std::runtime_error(
            "Serialized message must be single-line for TCP framing"
        );
    }

    wire.push_back('\n');
    return wire;
}

Message deserialize_message(const std::string& raw_message) {
    const std::string sanitized = trim_line_endings(raw_message);

    if (sanitized.empty()) {
        throw std::runtime_error("Cannot deserialize empty message");
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(sanitized);
    } catch (const std::exception& ex) {
        throw std::runtime_error(
            std::string("Invalid JSON message: ") + ex.what()
        );
    }

    if (!j.is_object()) {
        throw std::runtime_error("Invalid message: root JSON value must be an object");
    }

    if (!j.contains("type")) {
        throw std::runtime_error("Invalid message: missing required field 'type'");
    }

    if (j.contains("payload") && !j.at("payload").is_object() && !j.at("payload").is_null()) {
        throw std::runtime_error(
            "Invalid message: 'payload' must be a JSON object or null"
        );
    }

    Message message;
    try {
        message.type = dsr::common::message_type_from_string(
            j.at("type").get<std::string>()
        );
        message.sender_node_id = j.value("sender_node_id", 0);
        message.receiver_node_id = j.value("receiver_node_id", 0);
        message.term = j.value("term", 0);
        message.timestamp_ms = j.value("timestamp_ms", static_cast<std::uint64_t>(0));

        if (!j.contains("payload") || j.at("payload").is_null()) {
            message.payload = nlohmann::json::object();
        } else {
            message.payload = j.at("payload");
        }
    } catch (const std::exception& ex) {
        throw std::runtime_error(
            std::string("Invalid message fields: ") + ex.what()
        );
    }

    validate_payload_object(message.payload);
    validate_node_id_non_negative(message.sender_node_id, "sender_node_id");
    validate_node_id_non_negative(message.receiver_node_id, "receiver_node_id");

    if (message.term < 0) {
        throw std::runtime_error("Invalid message: 'term' must be non-negative");
    }

    return message;
}

} // namespace dsr::messaging