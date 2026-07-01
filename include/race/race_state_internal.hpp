#ifndef DISTRIBUTED_SKATING_RACE_SRC_RACE_RACE_STATE_INTERNAL_HPP
#define DISTRIBUTED_SKATING_RACE_SRC_RACE_RACE_STATE_INTERNAL_HPP

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "node/node_config.hpp"
#include "race/race_state.hpp"
#include "race/skater.hpp"

namespace dsr::race {

/*
 * Helpers internos compartilhados entre os arquivos de implementação
 * do módulo race_state.
 *
 * Observação:
 * - estas declarações NÃO fazem parte da API pública;
 * - este header deve ser incluído apenas por arquivos .cpp do módulo.
 */

const char* bool_to_cstr(bool value);

/*
 * Mesmo helper público, reaproveitado internamente.
 * A assinatura precisa permanecer idêntica à do header público.
 */
std::uint64_t now_ms();

std::string format_seconds(double seconds);

const Skater* find_skater_const(const RaceState& state, int skater_id);
Skater* find_skater_mutable(RaceState& state, int skater_id);

const NodeFlag* find_flag_by_node_id(const RaceState& state, int node_id);
const NodeFlag* find_node_flag_for_index(const RaceState& state, int index);

/*
 * Mesmo helper público, reaproveitado internamente.
 */
const NodePresence* find_node_presence(const RaceState& state, int node_id);

/*
 * Mesmo helper público, reaproveitado internamente.
 */
const NodePresence* current_leader_presence(const RaceState& state);

/*
 * Mesmo helper público, reaproveitado internamente.
 */
double elapsed_race_time_seconds(const RaceState& state, int skater_id);

void print_separator();

/*
 * Mesmo helper público, reaproveitado internamente.
 */
bool has_known_node(const RaceState& state, int node_id);

/*
 * Mesmo helper público, reaproveitado internamente.
 *
 * Mantido com o mesmo nome e semântica do header público:
 * - o último parâmetro representa "active";
 * - não "ready".
 */
void upsert_node_presence(
    RaceState& state,
    int node_id,
    double track_position_m,
    std::uint64_t startup_sequence,
    std::uint64_t startup_time_ms,
    bool active
);

/*
 * Comparador principal da eleição por presença.
 */
bool candidate_should_replace_leader(
    const NodePresence& current_leader,
    const NodePresence& challenger
);

/*
 * Mesma função pública, com a MESMA assinatura.
 */
bool recompute_leader_from_known_nodes(RaceState& state);

/*
 * Mesmo helper público, reaproveitado internamente.
 */
std::vector<Skater> get_ranking_snapshot(const RaceState& state);

/*
 * Mesmo helper público, reaproveitado internamente.
 */
bool all_skaters_finished(const RaceState& state);

nlohmann::json node_presence_to_json(const NodePresence& presence);
NodePresence node_presence_from_json(const nlohmann::json& value);

void print_skater_flag_progress_block(const RaceState& state);

} // namespace dsr::race

#endif