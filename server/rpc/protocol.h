#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <nlohmann/json.hpp>
#include <stdint.h>
const unsigned int MAX_PACKET_SIZE = 1024 * 1024; // 1MB
void send_message(int socket_fd, const nlohmann::json &message, int timeoutSeconds);
nlohmann::json receive_message(int socket_fd, int timeoutSeconds);

#endif
