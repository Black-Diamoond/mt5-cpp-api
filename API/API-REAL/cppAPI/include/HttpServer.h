#ifndef HTTPSERVER_H
#define HTTPSERVER_H

#include <string> // Keep existing include for std::string
#include <winsock2.h> // Keep existing include for SOCKET
#include <memory> // Required for std::unique_ptr
#include <cstring> // Added as per Code Edit
#include "../include/SharedMemory.h" // Keep original path unless explicitly told to change
#include "ThreadPool.h" // Added as per instruction

#pragma comment(lib, "ws2_32.lib") // Added as per Code Edit

class HttpServer {
private:
    SOCKET serverSocket;
    SharedMemoryManager* sm;
    std::string apiSecret;
    std::unique_ptr<ThreadPool> threadPool; // Added as per instruction

    void handleClient(SOCKET clientSocket);
    bool validateSecret(const std::string& request);
    std::string parseRequest(const std::string& request, std::string& path, std::string& query);
    void sendResponse(SOCKET clientSocket, const std::string& body);

public:
    HttpServer(SharedMemoryManager* sm, const std::string& secret);
    ~HttpServer();
    void start(int port);
};

#endif // HTTPSERVER_H
