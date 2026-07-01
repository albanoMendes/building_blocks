#ifndef DISTRIBUTED_SKATING_RACE_RACE_TRACK_HPP
#define DISTRIBUTED_SKATING_RACE_RACE_TRACK_HPP

#include <vector>

namespace dsr::race {

// Bandeiras / marcos principais da pista.
// A ideia é deixar explícito quando o patinador cruza cada trecho importante.
inline const std::vector<double>& track_flags_m() {
    static const std::vector<double> flags = {25.0, 50.0, 75.0, 100.0};
    return flags;
}

// Retorna o índice da última bandeira já cruzada.
// -1 = ainda não cruzou nenhuma
inline int flag_index_for_distance(double distance_m) {
    const auto& flags = track_flags_m();

    int idx = -1;
    for (int i = 0; i < static_cast<int>(flags.size()); ++i) {
        if (distance_m >= flags[i]) {
            idx = i;
        } else {
            break;
        }
    }

    return idx;
}

} // namespace dsr::race

#endif