#include "tcp_server.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

TcpServer::TcpServer(int port, int timeoutSeconds){
    this->port = port;
    this->timeoutSeconds = timeoutSeconds;
    serverSocket = -1;
}
TcpServer::~TcpServer() {
    stop();
}

bool TcpServer::start(){
    if(serverSocket != -1){
        std::cerr << "Server da mo socket roi!" << std::endl;
        return false;
    }
    if(port < 0 || port > 65535){
        std::cerr << "Port khong hop le!" << std::endl;
        return false;
    }
    if (timeoutSeconds <= 0) {
        std::cerr << "Timeout phai lon hon 0 giay!" << std::endl;
        return false;
    }
    serverSocket = socket(AF_INET, SOCK_STREAM, 0); // IPv4
    if(serverSocket == -1){
        std::cerr << "Khong the tao socket: " << std::strerror(errno) << std::endl;
        return false;
    }

    int opt = 1;
    if(setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1){
        std::perror("setsockopt");
        stop();
        return false;
    }
    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);

    if(bind(serverSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) == -1){
        std::perror("bind");
        stop();
        return false;
    }

    if(listen(serverSocket, 10) == -1){ // 10 la so luong ket noi toi da cho hang doi
        std::perror("listen");
        stop();
        return false;
    }
    std::cout << "Server dang lang nghe tren port " << port << std::endl;
    return true;
}

int TcpServer::acceptClient() {
    if (serverSocket == -1) {
        std::cerr << "Server chua duoc khoi tao!\n";
        return -1;
    }

    int clientSocket;

    do {
        clientSocket = accept(serverSocket, nullptr, nullptr);
    } while (clientSocket == -1 && errno == EINTR);

    if (clientSocket == -1) {
        std::perror("accept");
        return -1;
    }

    std::cout << "Client da ket noi.\n";
    return clientSocket;
}
void TcpServer::stop()
{
    if (serverSocket != -1) {
        close(serverSocket);
        serverSocket = -1;
    }
}

int TcpServer::getTimeoutSeconds() const {
    return timeoutSeconds;
}   