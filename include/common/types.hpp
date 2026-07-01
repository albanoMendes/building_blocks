#ifndef DISTRIBUTED_SKATING_RACE_COMMON_TYPES_HPP
#define DISTRIBUTED_SKATING_RACE_COMMON_TYPES_HPP

#include <stdexcept>
#include <string>
#include <string_view>

namespace dsr::common {

/*
 * Tipos de mensagem usados no protocolo distribuído da corrida.
 *
 * Organização por grupos:
 *
 * 1) Bootstrap / reconhecimento entre nodos
 *    - HELLO:
 *        mensagem de apresentação inicial ou redescoberta de um peer.
 *        Pode carregar metadados do nodo, inclusive o candidato local
 *        à liderança (node_id, position_m, startup_sequence etc.).
 *
 *    - READY:
 *        indica que o nodo terminou sua inicialização local e já pode
 *        participar da coordenação distribuída e da corrida.
 *
 *    - START_RACE:
 *        emitida quando o líder atual conclui que o cluster já está
 *        em condição de iniciar a corrida.
 *
 * 2) Replicação de estado
 *    - STATE_REPLICATION:
 *        replica o estado corrente da corrida
 *        (tick, ranking, posições, flags dos patinadores etc.).
 *
 * 3) Eleição / transição de liderança
 *    - ELECTION:
 *        inicia ou propaga uma eleição distribuída.
 *
 *    - OK:
 *        resposta informando que outro nodo ativo recebeu a eleição
 *        e que continuará participando do processo.
 *
 *    - COORDINATOR:
 *        anúncio oficial do líder atual após convergência da eleição.
 *
 *    Observação importante:
 *    - a prioridade NÃO é mais "maior node_id";
 *    - a regra formal desejada no sistema é:
 *         1) maior position_m vence;
 *         2) empate -> menor startup_sequence vence;
 *         3) empate total -> menor node_id vence.
 *
 * 4) Snapshot distribuído
 *    - SNAPSHOT_MARKER:
 *        marcador de início de snapshot distribuído.
 *
 *    - SNAPSHOT_STATE:
 *        estado/snapshot consolidado enviado entre nodos.
 *
 * 5) Encerramento
 *    - SHUTDOWN:
 *        mensagem de encerramento coordenado, usada quando
 *        a corrida termina e os nodos podem finalizar de forma limpa.
 */
enum class MessageType {
    HELLO,
    READY,
    START_RACE,
    STATE_REPLICATION,
    ELECTION,
    OK,
    COORDINATOR,
    SNAPSHOT_MARKER,
    SNAPSHOT_STATE,
    SHUTDOWN
};

/*
 * Converte o enum para a representação textual usada no JSON do protocolo.
 *
 * Essa função é usada na serialização das mensagens.
 */
inline std::string to_string(MessageType type) {
    switch (type) {
        case MessageType::HELLO:
            return "HELLO";
        case MessageType::READY:
            return "READY";
        case MessageType::START_RACE:
            return "START_RACE";
        case MessageType::STATE_REPLICATION:
            return "STATE_REPLICATION";
        case MessageType::ELECTION:
            return "ELECTION";
        case MessageType::OK:
            return "OK";
        case MessageType::COORDINATOR:
            return "COORDINATOR";
        case MessageType::SNAPSHOT_MARKER:
            return "SNAPSHOT_MARKER";
        case MessageType::SNAPSHOT_STATE:
            return "SNAPSHOT_STATE";
        case MessageType::SHUTDOWN:
            return "SHUTDOWN";
        default:
            throw std::invalid_argument("Unknown MessageType enum value");
    }
}

/*
 * Verifica se a representação textual corresponde a um tipo de mensagem válido.
 *
 * Esta função é útil quando o chamador quer validar a string antes
 * de converter para enum e lançar exceção.
 */
inline bool is_valid_message_type_string(std::string_view value) {
    return value == "HELLO" ||
           value == "READY" ||
           value == "START_RACE" ||
           value == "STATE_REPLICATION" ||
           value == "ELECTION" ||
           value == "OK" ||
           value == "COORDINATOR" ||
           value == "SNAPSHOT_MARKER" ||
           value == "SNAPSHOT_STATE" ||
           value == "SHUTDOWN";
}

/*
 * Converte a representação textual recebida no JSON para o enum interno.
 *
 * Essa função é usada na desserialização das mensagens recebidas via TCP.
 *
 * Lança std::invalid_argument se o valor textual não pertencer
 * ao conjunto conhecido pelo protocolo.
 */
inline MessageType message_type_from_string(const std::string& value) {
    if (value == "HELLO") return MessageType::HELLO;
    if (value == "READY") return MessageType::READY;
    if (value == "START_RACE") return MessageType::START_RACE;
    if (value == "STATE_REPLICATION") return MessageType::STATE_REPLICATION;
    if (value == "ELECTION") return MessageType::ELECTION;
    if (value == "OK") return MessageType::OK;
    if (value == "COORDINATOR") return MessageType::COORDINATOR;
    if (value == "SNAPSHOT_MARKER") return MessageType::SNAPSHOT_MARKER;
    if (value == "SNAPSHOT_STATE") return MessageType::SNAPSHOT_STATE;
    if (value == "SHUTDOWN") return MessageType::SHUTDOWN;

    throw std::invalid_argument("Unknown message type string: " + value);
}

} // namespace dsr::common

#endif