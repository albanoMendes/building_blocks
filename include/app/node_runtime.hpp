#ifndef DISTRIBUTED_SKATING_RACE_APP_NODE_RUNTIME_HPP
#define DISTRIBUTED_SKATING_RACE_APP_NODE_RUNTIME_HPP

#include <csignal>
#include <cstdint>
#include <string>

#include "network/tcp_transport.hpp"
#include "node/node_config.hpp"
#include "race/race_state.hpp"

namespace dsr::app {

/*
 * Nodo local anuncia sua presença aos peers conhecidos.
 *
 */
void send_hello_to_peers(
    dsr::network::TcpTransport& transport,
    const dsr::race::RaceState& state
);

/*
 * Follower envia READY ao líder após inicialização.
 */
void send_ready_to_leader(
    dsr::network::TcpTransport& transport,
    const dsr::race::RaceState& state
);

/*
 * Líder avisa todos os peers que a corrida começou oficialmente.
 */
void send_start_race(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state
);

/*
 * Líder replica o estado corrente da corrida a cada tick lógico.
 */
void send_state_replication(
    dsr::network::TcpTransport& transport,
    const dsr::race::RaceState& state
);

/*
 * Líder dispara o marcador de snapshot lógico quando o tick
 * corrente satisfaz a política de snapshot da demo.
 */
void send_snapshot_marker(
    dsr::network::TcpTransport& transport,
    const dsr::race::RaceState& state
);

/*
 * Líder envia o conteúdo do snapshot para os followers
 * a cada N ticks definidos pela demo.
 */
void send_snapshot_state(
    dsr::network::TcpTransport& transport,
    const dsr::race::RaceState& state
);

/*
 * Líder envia mensagem de encerramento coordenado.
 */
void send_shutdown(
    dsr::network::TcpTransport& transport,
    const dsr::race::RaceState& state
);

/*
 * Nodo local anuncia-se como novo coordenador após vencer a eleição.
 */
void send_coordinator(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state
);

/*
 * Inicia eleição a partir do nodo local.
 */
void start_election(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state,
    std::uint64_t& election_started_ms
);

/*
 * Se nenhum OK chegar no intervalo esperado, o nodo local
 * assume que pode tornar-se coordenador.
 */
void maybe_finish_election_without_ok(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state,
    std::uint64_t election_started_ms
);

/*
 * Se algum nodo respondeu OK mas o coordenador nunca apareceu,
 * reinicia a eleição.
 */
void maybe_restart_election_waiting_coordinator(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state,
    std::uint64_t& election_started_ms
);

/*
 * Follower monitora ausência de heartbeat/replicação do líder.
 */
void check_leader_timeout(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state,
    std::uint64_t& election_started_ms
);

/*
 * Faz parsing da mensagem recebida e despacha para o manipulador correto.
 */
void handle_incoming_message(
    dsr::network::TcpTransport& transport,
    dsr::race::RaceState& state,
    const std::string& raw_message,
    std::uint64_t& election_started_ms,
    bool& final_result_printed,
    volatile std::sig_atomic_t& running_flag
);

/*
 * Interpreta argumentos da linha de comando e monta a configuração.
 */
dsr::node::NodeConfig build_config_from_args(int argc, char* argv[]);

} // namespace dsr::app

#endif