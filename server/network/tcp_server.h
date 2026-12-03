#ifndef TCP_SERVER_H
#define TCP_SERVER_H

class TcpServer {
private:
    int serverSocket;
    int port;
    int timeoutSeconds;
public:
    TcpServer(int port, int timeoutSeconds = 5);
    ~TcpServer();
    bool start();
    void stop();
    int acceptClient();
    int getTimeoutSeconds() const;
};

#endif // TCP_SERVER_H
