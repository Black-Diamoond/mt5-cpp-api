#ifndef WSSERVER_H
#define WSSERVER_H

#include <winsock2.h>
#include <vector>
#include <string>
#include <mutex>
#include <deque>
#include <condition_variable>
#include "TickMemory.h"
#include "StreamMemory.h"
#include "LockFreeQueue.h"

class WsServer {
public:
    WsServer(TickMemoryManager* tickMem, StreamMemoryManager* streamMem);
    ~WsServer();
    void start(int port);

private:
    SOCKET serverSocket;
    std::vector<SOCKET> clients;
    std::mutex clientsMutex;
    TickMemoryManager* tm;
    StreamMemoryManager* sm;

    LockFreeQueue<std::vector<char>> internalQueue;

    bool performHandshake(SOCKET clientSocket);
    void readLoop(); // Producer (Shared Memory -> Queue)
    void sendLoop(); // Consumer (Queue -> Network)
};

#endif
