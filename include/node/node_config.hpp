#ifndef DISTRIBUTED_SKATING_RACE_NODE_NODE_CONFIG_HPP
#define DISTRIBUTED_SKATING_RACE_NODE_NODE_CONFIG_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace dsr::node {

/*
 * Endereço de um peer conhecido na topologia local da demonstração.
 *
 * Observação importante:
 * a topologia continua fixa do ponto de vista de rede
 * (hosts/portas previamente conhecidos),
 * mas a liderança NÃO é mais fixa por node_id.
 */
struct PeerAddress {
    int node_id{0};
    std::string host{"127.0.0.1"};
    int port{0};
};

/*
 * Representa um ponto de controle válido da pista.
 *
 * A nova regra de eleição exige que cada nodo receba, ao subir,
 * uma posição de referência dentro do conjunto de pontos válidos.
 *
 * Exemplo típico:
 *   25m, 50m, 75m
 *
 * Esses pontos podem ser usados tanto para a eleição
 * quanto para os logs de passagem dos patinadores.
 */
struct ControlPoint {
    int index{0};
    double position_m{0.0};
    std::string label{};
    std::string flag_emoji{};
};

/*
 * Metadados do marcador físico/visual do nodo local.
 *
 * Estes são os dados que interessam para:
 * - eleição por posição;
 * - logs da topologia;
 * - comparação entre líder atual e novo nodo;
 * - demonstração visual do cluster na pista.
 */
struct NodeMarker {
    int node_id{0};

    /*
     * Posição associada ao nodo dentro do conjunto de control points válidos.
     */
    double position_m{0.0};

    /*
     * Índice do ponto de controle escolhido.
     * É útil para logs, depuração e validação.
     */
    int control_point_index{0};

    /*
     * Rótulo textual do ponto de controle.
     * Ex.: "CHECKPOINT_1", "CHECKPOINT_2", etc.
     */
    std::string label{};

    /*
     * Ícone/emoji visual para enriquecer os logs.
     */
    std::string flag_emoji{};
};

/*
 * Configuração completa do nodo local.
 *
 * Mudanças principais em relação ao modelo antigo:
 * - removemos a ideia de líder inicial fixo por node_id;
 * - adicionamos um "startup_sequence" para desempate estável;
 * - adicionamos a lista de pontos válidos da pista;
 * - o marcador local passa a ser definido no bootstrap.
 *
 * Regra de liderança prevista para o restante do sistema:
 *   1) maior position_m vence;
 *   2) empate de posição -> menor startup_sequence vence;
 *   3) empate total -> menor node_id vence.
 */
struct NodeConfig {
    int local_node_id{0};
    std::string host{"127.0.0.1"};
    int listen_port{0};

    /*
     * Total esperado de nodos na demonstração.
     */
    int expected_nodes{3};

    /*
     * Sequência/ordem lógica de subida do nodo.
     *
     * Quanto menor, mais cedo o nodo subiu.
     * Isso será usado como segundo critério de desempate
     * na eleição quando dois nodos ocuparem a mesma posição.
     *
     * Na demo local, este valor pode ser igual ao próprio node_id
     * apenas como fallback. O ideal é ele ser informado no bootstrap.
     */
    std::uint64_t startup_sequence{0};

    /*
     * Instante local de subida do nodo em milissegundos.
     *
     * Este campo complementa o startup_sequence e pode ser usado
     * em logs ou validações. Para a regra formal, o campo mais
     * seguro para desempate continua sendo startup_sequence.
     */
    std::uint64_t startup_timestamp_ms{0};

    /*
     * Indica apenas a situação local de bootstrap:
     * se o nodo subir e ainda não conhecer ninguém ativo,
     * ele pode assumir liderança provisória.
     *
     * ATENÇÃO:
     * isto NÃO define liderança permanente.
     * A liderança definitiva deve sempre ser recalculada
     * pelo protocolo distribuído.
     */
    bool provisional_leader_on_bootstrap{false};

    /*
     * Topologia local conhecida.
     */
    std::vector<PeerAddress> peers{};

    /*
     * Conjunto de pontos de controle válidos para alocação dos nodos.
     */
    std::vector<ControlPoint> valid_control_points{};

    /*
     * Marcador efetivamente associado ao nodo local.
     */
    NodeMarker local_marker{};
};

/*
 * Convenção simples para demo local:
 * a porta do nodo é calculada como 5000 + node_id.
 */
int port_for_node(int node_id);

/*
 * Retorna a lista de pontos de controle válidos da pista
 * para alocação dos nodos do cluster.
 *
 * Convenção atual da demo:
 *   checkpoint 1 -> 25m
 *   checkpoint 2 -> 50m
 *   checkpoint 3 -> 75m
 */
std::vector<ControlPoint> default_control_points();

/*
 * Escolhe deterministicamente um ponto de controle para o nodo local.
 *
 * Estratégia adotada:
 * - embaralha os pontos válidos com seed derivada do node_id;
 * - usa o node_id para selecionar uma posição estável;
 * - preserva a ideia de "aleatoriedade demonstrável" sem depender
 *   de coordenação extra já neste arquivo.
 *
 * Observação:
 * como o cluster da demo tem 3 nodos fixos e 3 pontos válidos,
 * este mapeamento funciona bem para o cenário atual.
 *
 * Se no futuro você quiser aleatoriedade realmente distribuída
 * e sem possibilidade de colisão em cenários dinâmicos,
 * o ponto certo para resolver isso será o protocolo de entrada/join.
 */
NodeMarker choose_marker_for_node(
    int node_id,
    const std::vector<ControlPoint>& control_points
);

/*
 * Monta a configuração do nodo para a topologia local fixa da demonstração.
 *
 * O chamador pode informar startup_sequence.
 * Se não informar, o fallback será o próprio node_id.
 */
NodeConfig build_node_config(
    int node_id,
    std::uint64_t startup_sequence = 0
);

} // namespace dsr::node

#endif