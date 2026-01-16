#include "../include/WsServer.h"
#include "../include/CryptoHelper.h"
#include <iostream>
#include <sstream>
#include <vector>
#include <thread>

#ifndef SOMAXCONN
#define SOMAXCONN 0x7fffffff
#endif

WsServer::WsServer(TickMemoryManager* tickMem, StreamMemoryManager* streamMem) 
    : tm(tickMem), sm(streamMem), serverSocket(INVALID_SOCKET), internalQueue(10000) {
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
    std::cout << "WebSocket Server running on port " << port << " (Lock-Free + CPU Pinned)" << std::endl;

    // Start Producer (Reader) Thread - Pin to Core 1
    std::thread readerThread([this]() { 
        SetThreadAffinityMask(GetCurrentThread(), 1 << 1); // Core 1
        this->readLoop(); 
    });
    readerThread.detach();
    
    // Start Consumer (Sender) Thread - Pin to Core 2
    std::thread senderThread([this]() { 
        SetThreadAffinityMask(GetCurrentThread(), 1 << 2); // Core 2
        this->sendLoop(); 
    });
    senderThread.detach();

    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL);
        if (clientSocket != INVALID_SOCKET) {
             int flag = 1;
             setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(int));
             
             DWORD timeout = 5; 
             setsockopt(clientSocket, SOL_SOCKET, SO_SNDTIMEO, (char*)&timeout, sizeof(DWORD));

             if (performHandshake(clientSocket)) {
                 std::lock_guard<std::mutex> lock(clientsMutex);
                 clients.push_back(clientSocket);
                 std::cout << "New WS Client Connected! " << clientSocket << std::endl;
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
// PRODUCER THREAD: Never Blocks. Reads SM -> Memory Queue
// ---------------------------------------------------------
void WsServer::readLoop() {
    long long localTail = 0; 
    long long streamTail = 0;
    
    // Local batch buffer to accumulate small ticks before locking mutex
    std::vector<char> currentBatch;
    currentBatch.reserve(131072);

    try {
        TickRingBuffer* ring = tm->getBuffer();
        StreamRingBuffer* streamRing = sm->getBuffer();

        if (ring) { localTail = ring->head; }
        if (streamRing) { streamTail = streamRing->head; }

        while (true) {
            bool hasData = false;
            long long currentHead = ring->head;
            long long backlog = currentHead - localTail;
            
            // 1. Process Ticks (Binary)
            if (backlog > 0) {
                 while (localTail < currentHead && currentBatch.size() < 130000) { 
                     TickData* data = &ring->buffer[localTail % TICK_BUFFER_SIZE];
                     
                     if (data->symbol[0] != 0 && data->bid > 0) { 
                          hasData = true;
                          size_t oldSize = currentBatch.size();
                          currentBatch.resize(oldSize + 32);
                          char* ptr = &currentBatch[oldSize];
                          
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
            long long currentStreamHead = streamRing->head;
            if (streamTail != currentStreamHead) {
                while (streamTail < currentStreamHead && currentBatch.size() < 129000) {
                    StreamData* sData = &streamRing->buffer[streamTail % STREAM_BUFFER_SIZE];
                    if (sData->message[0] != 0) {
                        hasData = true;
                        int msgLen = strlen(sData->message);
                        if (msgLen > 250) msgLen = 250;
                        
                        size_t oldSize = currentBatch.size();
                        currentBatch.resize(oldSize + 3 + msgLen);
                        char* ptr = &currentBatch[oldSize];

                        ptr[0] = 0x02; // Type 2
                        unsigned short lenShort = (unsigned short)msgLen;
                        memcpy(ptr + 1, &lenShort, 2);
                        memcpy(ptr + 3, sData->message, msgLen);
                    }
                    streamTail++;
                }
            }

            // 3. Push to Queue (Lock-Free)
            if (hasData) {
                while(!internalQueue.push(currentBatch)) {
                    // Queue full, yield and retry (rare case)
                    std::this_thread::yield();
                }
                currentBatch.resize(0); // Clear for next batch
            } else {
                 std::this_thread::yield(); 
            }
        }
    } catch (...) {
        std::cerr << "Read Loop Crash" << std::endl;
    }
}

// ---------------------------------------------------------
// CONSUMER THREAD: Network Bound. Queue -> Clients
// ---------------------------------------------------------
void WsServer::sendLoop() {
    static char frameBuffer[140000];
    
    while(true) {
        std::vector<char> batch;
        
        // Wait for data (Lock-Free Pop)
        while(!internalQueue.pop(batch)) {
            std::this_thread::yield(); // Spin-wait (ultra-low latency)
        }
        
        if (batch.empty()) continue;
        
        // Wrap logic (same as before)
        int batchLen = (int)batch.size();
        int headerLen = 0;
        frameBuffer[0] = 0x82; // FIN + BINARY Opcode
        
        if (batchLen < 126) {
            frameBuffer[1] = (char)batchLen;
            headerLen = 2;
        } else if (batchLen <= 65535) {
            frameBuffer[1] = 126;
            frameBuffer[2] = (batchLen >> 8) & 0xFF;
            frameBuffer[3] = batchLen & 0xFF;
            headerLen = 4;
        } else {
            frameBuffer[1] = 127;
            for(int i=0; i<8; i++) frameBuffer[2+i] = (batchLen >> ((7-i)*8)) & 0xFF;
            headerLen = 10;
        }

        memcpy(frameBuffer + headerLen, batch.data(), batchLen);
        int totalFrameSize = headerLen + batchLen;
        
        // Broadcast
        std::lock_guard<std::mutex> lock(clientsMutex);
        for (auto it = clients.begin(); it != clients.end(); ) {
             int totalSent = 0;
             bool sendFailed = false;
             
             while(totalSent < totalFrameSize) {
                 int result = send(*it, frameBuffer + totalSent, totalFrameSize - totalSent, 0);
                 if (result == SOCKET_ERROR) {
                     closesocket(*it);
                     it = clients.erase(it);
                     sendFailed = true;
                     break; 
                 }
                 totalSent += result;
             }
             
             if (!sendFailed) ++it;
         }
    }
}
