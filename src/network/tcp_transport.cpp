#include "network/tcp_transport.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <netinet/in.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

#include "common/constants.hpp"

namespace dsr::network {

TcpTransport::TcpTransport(int listen_port) {
    server_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd_ < 0) {
        throw std::runtime_error("Falha ao criar socket do servidor");
    }

    configure_server_socket(server_fd_);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<std::uint16_t>(listen_port));

    if (::bind(server_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(server_fd_);
        server_fd_ = -1;
        throw std::runtime_error("Falha ao executar bind");
    }

    if (::listen(server_fd_, dsrcommon::TCP_LISTEN_BACKLOG) < 0) {
        ::close(server_fd_);
        server_fd_ = -1;
        throw std::runtime_error("Falha ao executar listen");
    }
}

TcpTransport::~TcpTransport() {
    stop_server();
}

void TcpTransport::configure_server_socket(int fd) {
    const int opt = 1;
    if (::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        throw std::runtime_error("Falha ao configurar SO_REUSEADDR");
    }
}

bool TcpTransport::send(
    const std::string& host,
    int port,
    const std::string& message
) {
    const int client_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (client_fd < 0) {
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(port));

    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        ::close(client_fd);
        return false;
    }

    if (::connect(
            client_fd,
            reinterpret_cast<sockaddr*>(&addr),
            sizeof(addr)) < 0) {
        ::close(client_fd);
        return false;
    }

    const char* data = message.c_str();
    std::size_t total_sent = 0;
    const std::size_t size = message.size();

    while (total_sent < size) {
        const ssize_t sent = ::send(
            client_fd,
            data + total_sent,
            size - total_sent,
            0
        );

        if (sent <= 0) {
            ::close(client_fd);
            return false;
        }

        total_sent += static_cast<std::size_t>(sent);
    }

    ::shutdown(client_fd, SHUT_WR);
    ::close(client_fd);
    return true;
}

std::vector<std::string> TcpTransport::poll_messages(int timeout_ms) {
    std::vector<std::string> messages;

    if (server_fd_ < 0) {
        return messages;
    }

    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(server_fd_, &readfds);

    timeval tv{};
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;

    const int ready =
        ::select(server_fd_ + 1, &readfds, nullptr, nullptr, &tv);

    if (ready <= 0) {
        return messages;
    }

    if (!FD_ISSET(server_fd_, &readfds)) {
        return messages;
    }

    sockaddr_in client_addr{};
    socklen_t client_len = sizeof(client_addr);
    const int client_fd = ::accept(
        server_fd_,
        reinterpret_cast<sockaddr*>(&client_addr),
        &client_len
    );

    if (client_fd < 0) {
        return messages;
    }

    std::string raw_buffer;
    raw_buffer.reserve(dsrcommon::TCP_RECV_BUFFER_SIZE);

    char buffer[dsrcommon::TCP_RECV_BUFFER_SIZE];

    while (true) {
        const ssize_t bytes_read = ::recv(client_fd, buffer, sizeof(buffer), 0);

        if (bytes_read < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }

        if (bytes_read == 0) {
            break;
        }

        raw_buffer.append(buffer, static_cast<std::size_t>(bytes_read));
    }

    ::close(client_fd);

    if (!raw_buffer.empty()) {
        messages.push_back(raw_buffer);
    }

    return messages;
}

std::vector<std::string> TcpTransport::poll() {
    return poll_messages(static_cast<int>(dsrcommon::POLL_TIMEOUT_MS));
}

void TcpTransport::stop_server() {
    if (server_fd_ >= 0) {
        ::close(server_fd_);
        server_fd_ = -1;
    }
}

} // namespace dsr::network