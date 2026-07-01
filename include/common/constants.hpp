#ifndef DISTRIBUTEDSKATINGRACE_COMMON_CONSTANTS_HPP
#define DISTRIBUTEDSKATINGRACE_COMMON_CONSTANTS_HPP

#include <cstddef>
#include <cstdint>

namespace dsrcommon {

// Tick lógico da corrida.
inline constexpr std::uint32_t RACE_TICK_MS = 1000;

// Alias de compatibilidade com o main atual.
inline constexpr std::uint32_t RACE_TICK_INTERVAL_MS = RACE_TICK_MS;

// Timeout de polling do socket do servidor.
inline constexpr std::uint32_t POLL_TIMEOUT_MS = 200;

// Pequena pausa no loop principal para evitar busy wait.
inline constexpr std::uint32_t MAIN_LOOP_SLEEP_MS = 50;

// Intervalo de replicação do estado do líder para os seguidores.
//inline constexpr std::uint32_t REPLICATION_INTERVAL_MS = 1000;

// Tick em que a demo força a falha do líder.
inline constexpr int DEMO_LEADER_FAILURE_TICK = 4;

// Alias de compatibilidade com o main atual.
//inline constexpr std::uint32_t STATE_REPLICATION_INTERVAL_MS = REPLICATION_INTERVAL_MS;
// Replicação ocorre a cada tick lógico da corrida.
inline constexpr std::uint32_t REPLICATION_INTERVAL_MS = RACE_TICK_MS;

// Alias de compatibilidade com o código legado.
inline constexpr std::uint32_t STATE_REPLICATION_INTERVAL_MS = REPLICATION_INTERVAL_MS;

// Intervalo de snapshot distribuído.
//inline constexpr std::uint32_t SNAPSHOT_INTERVAL_MS = 5000;

// Snapshot distribuído a cada N ticks lógicos.
inline constexpr std::uint32_t SNAPSHOT_EVERY_N_TICKS = 2;

// Intervalo sugerido para mensagens periódicas de descoberta/saudação.
//inline constexpr std::uint32_t HELLO_INTERVAL_MS = 1000;

// Intervalo de descoberta no bootstrap, usado somente antes do cluster fechar.
inline constexpr std::uint32_t HELLO_INTERVAL_MS = 1000;

// Ajustado para o cenário de demonstração:
// líder fica silencioso por 3 ticks e os seguidores detectam falha com folga.
inline constexpr std::uint32_t LEADER_TIMEOUT_MS = 4500;

// Janela de espera no processo de eleição.
inline constexpr std::uint32_t ELECTION_TIMEOUT_MS = 2000;

// Janela de espera pela confirmação de coordinator.
inline constexpr std::uint32_t COORDINATOR_TIMEOUT_MS = 2000;

// Distância padrão da corrida.
inline constexpr double DEFAULT_RACE_LENGTH_M = 100.0;

// Configurações TCP.
inline constexpr int TCP_LISTEN_BACKLOG = 10;
inline constexpr std::size_t TCP_RECV_BUFFER_SIZE = 4096;

} // namespace dsrcommon

#endif