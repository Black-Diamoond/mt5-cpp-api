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
    TickMemoryManager* tm;
    StreamMemoryManager* sm;

    void handleSingleClient(SOCKET clientSocket);
    bool performHandshake(SOCKET clientSocket);
};

#endif
