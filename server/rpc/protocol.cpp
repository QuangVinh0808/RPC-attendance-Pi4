#include "protocol.h"

#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>


void waitSocket( int socket_fd, short events, std::chrono::steady_clock::time_point deadline) {
    while (true) {
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            throw std::runtime_error(
                "Het thoi gian cho truyen message"
            );
        }
        auto remaining = std::chrono::ceil<std::chrono::milliseconds>( deadline - now );
        pollfd socketInfo{};
        socketInfo.fd = socket_fd;
        socketInfo.events = events;

        int result = poll(&socketInfo,1,static_cast<int>(remaining.count()));
        if (result < 0) {
            if (errno == EINTR) {
                continue; // thu lai
            }

            throw std::runtime_error(std::string("Cho socket that bai: ") + std::strerror(errno));
        }

        if (result == 0) {
            continue;
        }
        if (socketInfo.revents & POLLNVAL) {
            throw std::runtime_error("Socket khong hop le");
        }

        if (std::chrono::steady_clock::now() >= deadline) {
            throw std::runtime_error(
                "Het thoi gian cho truyen message"
            );
        }

        if (socketInfo.revents & (events | POLLERR | POLLHUP)) {
            return;
        }
    }
}

void receiveExact(int socket_fd,char* buffer,std::size_t size,std::chrono::steady_clock::time_point deadline) {
    std::size_t totalReceived = 0;

    while (totalReceived < size) {
        waitSocket(socket_fd, POLLIN, deadline);
        ssize_t received = recv( socket_fd, buffer + totalReceived, size - totalReceived, MSG_DONTWAIT);

        if (received < 0) {
            if (errno == EINTR ||
                errno == EAGAIN ||
                errno == EWOULDBLOCK) {
                continue;
            }

            throw std::runtime_error(
                std::string("Nhan message that bai: ") +
                std::strerror(errno)
            );
        }

        if (received == 0) {
            throw std::runtime_error(
                "Ket noi dong truoc khi nhan du message"
            );
        }

        totalReceived += static_cast<std::size_t>(received);
    }

    if (std::chrono::steady_clock::now() >= deadline) {
        throw std::runtime_error("Het thoi gian nhan message");
    }
}

void send_message(int socket_fd, const nlohmann::json& message, int timeoutSeconds) {
    if (timeoutSeconds <= 0) {
        throw std::runtime_error("Timeout phai lon hon 0 giay");
    }
    std::string payload = message.dump();

    if (payload.empty() || payload.size() > MAX_PACKET_SIZE) {
        throw std::runtime_error("Kich thuoc payload khong hop le");
    }

    // Chuyen kich thuoc sang big-endian
    std::uint32_t networkSize = htonl(
        static_cast<std::uint32_t>(payload.size())
    );

    // Ghep header 4 byte va payload
    std::string packet(sizeof(networkSize), '\0');

    std::memcpy(
        packet.data(),
        &networkSize,
        sizeof(networkSize)
    );

    packet += payload;

    auto deadline =std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);

    std::size_t totalSent = 0;
    while (totalSent < packet.size()) {
        waitSocket(socket_fd, POLLOUT, deadline);

        ssize_t sent = send(
            socket_fd,
            packet.data() + totalSent,
            packet.size() - totalSent,
            MSG_NOSIGNAL | MSG_DONTWAIT
        );

        if (sent < 0) {
            if (errno == EINTR ||
                errno == EAGAIN ||
                errno == EWOULDBLOCK) {
                continue;
            }

            throw std::runtime_error(
                std::string("Gui message that bai: ") +
                std::strerror(errno)
            );
        }

        if (sent == 0) {
            throw std::runtime_error(
                "Khong gui them duoc du lieu"
            );
        }

        totalSent += static_cast<std::size_t>(sent);
    }

    if (std::chrono::steady_clock::now() >= deadline) {
        throw std::runtime_error("Het thoi gian gui message");
    }
}

nlohmann::json receive_message(int socket_fd, int timeoutSeconds) {
    if (timeoutSeconds <= 0) {
        throw std::runtime_error("Timeout phai lon hon 0 giay");
    }
    auto deadline =std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);

    std::uint32_t networkSize = 0;

    receiveExact(
        socket_fd,
        reinterpret_cast<char*>(&networkSize),
        sizeof(networkSize),
        deadline
    );
    std::uint32_t payloadSize = ntohl(networkSize);

    if (payloadSize == 0 || payloadSize > MAX_PACKET_SIZE) {
        throw std::runtime_error(
            "Kich thuoc payload khong hop le: " +
            std::to_string(payloadSize)
        );
    }

    std::string payload(payloadSize, '\0');

    receiveExact(
        socket_fd,
        payload.data(),
        payload.size(),
        deadline
    );

    nlohmann::json message = nlohmann::json::parse(payload);

    if (!message.is_object()) {
        throw std::runtime_error(
            "Message nhan duoc khong phai la mot object JSON"
        );
    }

    return message;
}