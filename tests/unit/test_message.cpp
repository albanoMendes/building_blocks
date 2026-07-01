#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

#include "messaging/message.hpp"

int main() {
    dsr::messaging::Message original;
    original.type = dsr::common::MessageType::HELLO;
    original.sender_node_id = 1;
    original.receiver_node_id = 2;
    original.term = 7;
    original.timestamp_ms = 123456789ULL;
    original.payload = {
        {"text", "hello world"},
        {"lap", 3},
        {"speed", 12.5}
    };

    const std::string raw = dsr::messaging::serialize_message(original);
    const dsr::messaging::Message restored =
        dsr::messaging::deserialize_message(raw);

    assert(restored.type == dsr::common::MessageType::HELLO);
    assert(restored.sender_node_id == 1);
    assert(restored.receiver_node_id == 2);
    assert(restored.term == 7);
    assert(restored.timestamp_ms == 123456789ULL);
    assert(restored.payload.at("text") == "hello world");
    assert(restored.payload.at("lap") == 3);
    assert(restored.payload.at("speed") == 12.5);

    const std::string wire = dsr::messaging::to_wire_message(original);
    assert(!wire.empty());
    assert(wire.back() == '\n');

    const dsr::messaging::Message restored_from_wire =
        dsr::messaging::deserialize_message(wire);

    assert(restored_from_wire.type == dsr::common::MessageType::HELLO);
    assert(restored_from_wire.sender_node_id == 1);
    assert(restored_from_wire.receiver_node_id == 2);
    assert(restored_from_wire.term == 7);
    assert(restored_from_wire.timestamp_ms == 123456789ULL);
    assert(restored_from_wire.payload.at("text") == "hello world");

    std::cout << "test_message: OK\n";
    return 0;
}