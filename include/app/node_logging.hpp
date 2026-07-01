#ifndef DISTRIBUTED_SKATING_RACE_APP_NODE_LOGGING_HPP
#define DISTRIBUTED_SKATING_RACE_APP_NODE_LOGGING_HPP

#include <string>

#include "messaging/message.hpp"
#include "race/race_state.hpp"

namespace dsr::app {

/*
 * Linha separadora para organizar a saída da demonstração.
 */
void log_separator();

/*
 * Imprime um cabeçalho padrão para eventos do sistema.
 */
void log_event_header(const std::string& name);

/*
 * Converte um ID de nodo para a posição visual fixa associada
 * ao marcador daquele processo na pista.
 *
 * Observação:
 * esta função é principalmente visual/demonstrativa para os logs.
 */
double marker_position_for_node(int node_id);

/*
 * Converte um ID de nodo para a flag/emoji exibida nos logs.
 */
std::string marker_flag_for_node(int node_id);

/*
 * Monta a estrutura padronizada de candidato para o nodo local.
 *
 * Isso centraliza os metadados usados por READY, ELECTION e COORDINATOR.
 */
dsr::messaging::ElectionCandidateInfo local_candidate_info(
    const dsr::race::RaceState& state
);

/*
 * Imprime um bloco resumido de candidato para facilitar
 * depuração da eleição no terminal.
 */
void print_candidate_block(
    const dsr::messaging::ElectionCandidateInfo& candidate,
    const std::string& title
);

/*
 * Bloco visual para evidenciar o líder corrente do cluster.
 */
void print_leader_block(const dsr::race::RaceState& state);

/*
 * Bloco visual indicando que houve replicação periódica.
 */
void print_replication_block(const dsr::race::RaceState& state);

/*
 * Bloco visual para indicar que um snapshot lógico foi gerado.
 */
void print_snapshot_block(const dsr::race::RaceState& state);

/*
 * Bloco visual para mostrar encerramento coordenado.
 */
void print_shutdown_block(int local_node_id, int leader_node_id);

} // namespace dsr::app

#endif