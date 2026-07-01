#include "race/skater.hpp"

#include <algorithm>
#include <random>
#include <stdexcept>
#include <string>

namespace dsr::race {

namespace {

constexpr double MIN_SPEED_MPS = 0.5;
constexpr double DEFAULT_BASE_SPEED_MPS = 8.0;
constexpr double SPEED_VARIATION_MIN = -1.5;
constexpr double SPEED_VARIATION_MAX = 1.5;

void normalize_skater_state(Skater& skater) {
    skater.base_speed_mps = std::max(0.0, skater.base_speed_mps);
    skater.current_speed_mps = std::max(0.0, skater.current_speed_mps);
    skater.distance_m = std::max(0.0, skater.distance_m);
    skater.finish_time_seconds = std::max(0.0, skater.finish_time_seconds);
    skater.last_rank_position = std::max(0, skater.last_rank_position);
    skater.last_flag_index = std::max(-1, skater.last_flag_index);

    if (skater.finished) {
        skater.current_speed_mps = 0.0;
    }
}

double base_speed_for_skater(int skater_id) {
    switch (skater_id) {
        case 1: return 8.4;
        case 2: return 8.1;
        case 3: return 7.8;
        default: return DEFAULT_BASE_SPEED_MPS;
    }
}

} // namespace

Skater create_skater(int skater_id, const std::string& name) {
    Skater skater;
    skater.skater_id = skater_id;
    skater.name = name;
    skater.base_speed_mps = base_speed_for_skater(skater_id);
    skater.current_speed_mps = skater.base_speed_mps;
    skater.distance_m = 0.0;
    skater.finished = false;
    skater.last_rank_position = 0;
    skater.last_flag_index = -1;
    skater.finish_tick = 0;
    skater.finish_time_seconds = 0.0;

    normalize_skater_state(skater);
    return skater;
}

void update_skater_speed(Skater& skater) {
    if (skater.finished) {
        skater.current_speed_mps = 0.0;
        return;
    }

    skater.base_speed_mps = std::max(0.0, skater.base_speed_mps);

    thread_local std::mt19937 gen(std::random_device{}());
    thread_local std::uniform_real_distribution<double> variation_dist(
        SPEED_VARIATION_MIN,
        SPEED_VARIATION_MAX
    );

    const double variation = variation_dist(gen);
    skater.current_speed_mps =
        std::max(MIN_SPEED_MPS, skater.base_speed_mps + variation);
}

void advance_skater(Skater& skater, double delta_seconds, double race_length_m) {
    if (skater.finished) {
        skater.current_speed_mps = 0.0;
        return;
    }

    if (delta_seconds <= 0.0 || race_length_m <= 0.0) {
        return;
    }

    skater.current_speed_mps = std::max(0.0, skater.current_speed_mps);
    skater.distance_m += skater.current_speed_mps * delta_seconds;

    if (skater.distance_m >= race_length_m) {
        skater.distance_m = race_length_m;
        skater.finished = true;
        skater.current_speed_mps = 0.0;
    }

    normalize_skater_state(skater);
}

nlohmann::json skater_to_json(const Skater& skater) {
    return nlohmann::json{
        {"skater_id", skater.skater_id},
        {"name", skater.name},
        {"base_speed_mps", skater.base_speed_mps},
        {"current_speed_mps", skater.current_speed_mps},
        {"distance_m", skater.distance_m},
        {"finished", skater.finished},
        {"last_rank_position", skater.last_rank_position},
        {"last_flag_index", skater.last_flag_index},
        {"finish_tick", skater.finish_tick},
        {"finish_time_seconds", skater.finish_time_seconds}
    };
}

Skater skater_from_json(const nlohmann::json& json_obj) {
    if (!json_obj.is_object()) {
        throw std::runtime_error("Skater JSON must be an object");
    }

    Skater skater;
    try {
        skater.skater_id = json_obj.value("skater_id", 0);
        skater.name = json_obj.value("name", std::string{});
        skater.base_speed_mps = json_obj.value("base_speed_mps", 0.0);
        skater.current_speed_mps = json_obj.value("current_speed_mps", 0.0);
        skater.distance_m = json_obj.value("distance_m", 0.0);
        skater.finished = json_obj.value("finished", false);
        skater.last_rank_position = json_obj.value("last_rank_position", 0);
        skater.last_flag_index = json_obj.value("last_flag_index", -1);
        skater.finish_tick =
            json_obj.value("finish_tick", static_cast<std::uint64_t>(0));
        skater.finish_time_seconds =
            json_obj.value("finish_time_seconds", 0.0);
    } catch (const std::exception& ex) {
        throw std::runtime_error(
            std::string("Invalid skater JSON fields: ") + ex.what()
        );
    }

    normalize_skater_state(skater);
    return skater;
}

} // namespace dsr::race