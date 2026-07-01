#ifndef DISTRIBUTED_SKATING_RACE_RACE_SKATER_HPP
#define DISTRIBUTED_SKATING_RACE_RACE_SKATER_HPP

#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

namespace dsr::race {

struct Skater {
    int skater_id{0};
    std::string name{};

    double base_speed_mps{0.0};
    double current_speed_mps{0.0};
    double distance_m{0.0};

    bool finished{false};

    int last_rank_position{0};
    int last_flag_index{-1};

    std::uint64_t finish_tick{0};
    double finish_time_seconds{0.0};
};

Skater create_skater(int skater_id, const std::string& name);
void update_skater_speed(Skater& skater);
void advance_skater(Skater& skater, double delta_seconds, double race_length_m);
nlohmann::json skater_to_json(const Skater& skater);
Skater skater_from_json(const nlohmann::json& json_obj);

} // namespace dsr::race

#endif