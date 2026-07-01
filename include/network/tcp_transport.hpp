#ifndef DISTRIBUTED_SKATING_RACE_NETWORK_TCP_TRANSPORT_HPP
#define DISTRIBUTED_SKATING_RACE_NETWORK_TCP_TRANSPORT_HPP

#include <mutex>
#include <string>
#include <vector>

namespace dsr::network {

class TcpTransport {
public:
    /*
     * Construtor histórico.
     *
     * Permite criar o transporte e iniciar o servidor depois,
     * via start_server(...).
     */
    TcpTransport();

    /*
     * Construtor de conveniência usado pelo main atual.
     *
     * Já sobe o servidor na porta informada.
     */
    explicit TcpTransport(int port);

    ~TcpTransport();

    TcpTransport(const TcpTransport&) = delete;
    TcpTransport& operator=(const TcpTransport&) = delete;

    void start_server(int port);
    void stop_server();

    /*
     * Envia uma mensagem textual já serializada para um peer.
     * O protocolo usa framing por linha ('\n' ao final).
     */
    bool send(const std::string& host, int port, const std::string& message);

    /*
     * Faz poll no socket do servidor, aceita conexões pendentes,
     * recebe dados e devolve as mensagens completas já separadas por linha.
     */
    std::vector<std::string> poll_messages(int timeout_ms);

    /*
     * Wrapper de compatibilidade com o main atual.
     *
     * Usa o timeout padrão definido em common/constants.hpp.
     */
    std::vector<std::string> poll();

private:
    int server_fd_;
    bool running_;
    std::mutex inbox_mutex_;
    std::vector<std::string> inbox_;

    void configure_server_socket(int port);
    void enqueue_message(const std::string& message);
};

} // namespace dsr::network

#endif