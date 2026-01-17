#include "../include/WsServer.h"
#include "../include/CryptoHelper.h"
#include <iostream>
#include <sstream>
#include <vector>
#include <thread>
#include <algorithm>

#ifndef SOMAXCONN
#define SOMAXCONN 0x7fffffff
#endif

WsServer::WsServer(TickMemoryManager* tickMem, StreamMemoryManager* streamMem) 
    : tm(tickMem), sm(streamMem), serverSocket(INVALID_SOCKET) {
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
}

WsServer::~WsServer() {
    closesocket(serverSocket);
    WSACleanup();
}

void WsServer::start(int port) {
    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port);

    if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "Bind failed" << std::endl;
        return;
    }

    int flag = 1;
    setsockopt(serverSocket, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(int));

    listen(serverSocket, SOMAXCONN);
    std::cout << "WebSocket Server running on port " << port << " [Thread-Per-Client Mode]" << std::endl;

    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL);
        if (clientSocket != INVALID_SOCKET) {
             int flag = 1;
             setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(int));
             
             if (performHandshake(clientSocket)) {
                 std::cout << "New WS Client Connected! " << clientSocket << std::endl;
                 
                 // SPAWN DEDICATED THREAD FOR THIS CLIENT
                 std::thread clientThread([this, clientSocket]() {
                     this->handleSingleClient(clientSocket);
                 });
                 clientThread.detach();
             } else {
                 closesocket(clientSocket);
             }
        }
    }
}

bool WsServer::performHandshake(SOCKET clientSocket) {
    char buffer[4096];
    int bytesReceived = recv(clientSocket, buffer, 4096, 0);
    if (bytesReceived <= 0) return false;

    std::string request(buffer, bytesReceived);
    if (request.find("Upgrade: websocket") == std::string::npos) return false;

    std::string keyHeader = "Sec-WebSocket-Key: ";
    size_t keyStart = request.find(keyHeader);
    if (keyStart == std::string::npos) return false;
    
    keyStart += keyHeader.length();
    size_t keyEnd = request.find("\r\n", keyStart);
    std::string key = request.substr(keyStart, keyEnd - keyStart);

    std::string acceptKey = CryptoHelper::ComputeWebSocketAccept(key);

    std::string response = "HTTP/1.1 101 Switching Protocols\r\n"
                           "Upgrade: websocket\r\n"
                           "Connection: Upgrade\r\n"
                           "Sec-WebSocket-Accept: " + acceptKey + "\r\n\r\n";

    send(clientSocket, response.c_str(), (int)response.length(), 0);
    return true;
}

// ---------------------------------------------------------
// DEDICATED WORKER PER CLIENT (Thread-Per-Client Mode)
// ---------------------------------------------------------
void WsServer::handleSingleClient(SOCKET clientSocket) {
    TickRingBuffer* ring = tm->getBuffer();
    StreamRingBuffer* streamRing = sm->getBuffer();
    
    long long localTail = (ring) ? ring->head : 0;
    long long streamTail = (streamRing) ? streamRing->head : 0;
    
    // Per-Thread Buffer (64KB)
    std::vector<char> batchBuffer;
    batchBuffer.reserve(65536);
    char headerBuffer[10];

    while(true) {
        bool hasData = false;
        long long currentHead = ring->head;
        long long currentStream = streamRing->head;

        // 1. Process Ticks (Binary)
        if (localTail < currentHead) {
            while (localTail < currentHead && batchBuffer.size() < 64000) {
                 TickData* data = &ring->buffer[localTail % TICK_BUFFER_SIZE];
                 if (data->symbol[0] != 0 && data->bid > 0) {
                      hasData = true;
                      size_t oldSize = batchBuffer.size();
                      batchBuffer.resize(oldSize + 32);
                      char* ptr = &batchBuffer[oldSize];
                      
                      ptr[0] = 0x01; // Type 1
                      memset(ptr + 1, 0, 7);
                      strncpy(ptr + 1, data->symbol, 7);
                      memcpy(ptr + 8, &data->bid, 8);
                      memcpy(ptr + 16, &data->ask, 8);
                      memcpy(ptr + 24, &data->time_msc, 8);
                 }
                 localTail++;
            }
        }

        // 2. Process Stream (Binary)
        if (streamTail < currentStream) {
            while (streamTail < currentStream && batchBuffer.size() < 64000) {
                StreamData* sData = &streamRing->buffer[streamTail % STREAM_BUFFER_SIZE];
                if (sData->message[0] != 0) {
                    hasData = true;
                    int msgLen = (int)strlen(sData->message);
                    if (msgLen > 250) msgLen = 250;
                    
                    size_t oldSize = batchBuffer.size();
                    batchBuffer.resize(oldSize + 3 + msgLen);
                    char* ptr = &batchBuffer[oldSize];

                    ptr[0] = 0x02; // Type 2
                    unsigned short lenShort = (unsigned short)msgLen;
                    memcpy(ptr + 1, &lenShort, 2);
                    memcpy(ptr + 3, sData->message, msgLen);
                }
                streamTail++;
            }
        }

        // 3. Send Batch
        if (hasData) {
            int batchLen = (int)batchBuffer.size();
            int headerLen = 0;
            headerBuffer[0] = 0x82; // FIN + BINARY

            if (batchLen < 126) {
                headerBuffer[1] = (char)batchLen;
                headerLen = 2;
            } else if (batchLen <= 65535) {
                headerBuffer[1] = 126;
                headerBuffer[2] = (batchLen >> 8) & 0xFF;
                headerBuffer[3] = batchLen & 0xFF;
                headerLen = 4;
            } else {
                headerBuffer[1] = 127;
                 for(int i=0; i<8; i++) headerBuffer[2+i] = (batchLen >> ((7-i)*8)) & 0xFF;
                headerLen = 10;
            }

            if (send(clientSocket, headerBuffer, headerLen, 0) == SOCKET_ERROR) break;
            if (send(clientSocket, batchBuffer.data(), batchLen, 0) == SOCKET_ERROR) break;
            
            batchBuffer.clear();
        } else {
             std::this_thread::sleep_for(std::chrono::microseconds(10)); // 0.01ms CPU Yield
        }
    }
    
    closesocket(clientSocket);
    std::cout << "Client Disconnected: " << clientSocket << std::endl;
}
