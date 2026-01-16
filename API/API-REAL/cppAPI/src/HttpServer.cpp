#include "../include/HttpServer.h"
#include <iostream>
#include <sstream>
#include <vector>
#include <thread>
#include <chrono>
#include <immintrin.h> // For _mm_pause

#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

HttpServer::HttpServer(SharedMemoryManager* sharedMem, const std::string& secret) 
    : sm(sharedMem), apiSecret(secret), serverSocket(INVALID_SOCKET) {
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
    timeBeginPeriod(1); // Enable 1ms sleep resolution
    
    // Initialize Thread Pool with 64 heavy workers
    threadPool = std::make_unique<ThreadPool>(64);
}

HttpServer::~HttpServer() {
    timeEndPeriod(1);
    closesocket(serverSocket);
    WSACleanup();
}

void HttpServer::start(int port) {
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
    std::cout << "HTTP Server running on port " << port << " [ThreadPool: 64 Workers]" << std::endl;

    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL);
        if (clientSocket != INVALID_SOCKET) {
            int flag = 1;
            setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(int));
            
            // Queue the task to Thread Pool
            threadPool->enqueue([this, clientSocket] {
                this->handleClient(clientSocket);
            });
        }
    }
}

void HttpServer::handleClient(SOCKET clientSocket) {
    auto startTime = std::chrono::high_resolution_clock::now();
    char buffer[4096];
    int bytesReceived = recv(clientSocket, buffer, 4096, 0);
    if (bytesReceived <= 0) {
        closesocket(clientSocket);
        return;
    }

    std::string request(buffer, bytesReceived);
    
    if (!validateSecret(request)) {
        sendResponse(clientSocket, "{\"status\":\"error\", \"msg\":\"Unauthorized: Invalid API Secret\"}");
        closesocket(clientSocket);
        return;
    }

    std::string path, query;
    parseRequest(request, path, query);

    std::string responseBody = "{\"status\":\"error\", \"msg\":\"unknown_command\"}";

    auto pollCommand = [&](int index, bool includeValue) {
        auto timeout = std::chrono::steady_clock::now() + std::chrono::milliseconds(5000);
        int spinCount = 0;
        while (std::chrono::steady_clock::now() < timeout) {
            TradingCommand* data = sm->getCommandSlot(index);
            if (data && data->status != 0) {
                if (includeValue) {
                    char msgVal[512];
                    
                    std::string typeStr = (int(data->param2) == 0) ? "buy" : "sell";
                    
                    snprintf(msgVal, 512, 
                        "{\"status\":\"ok\", \"msg\":\"%s\", \"value\":%f, \"ticket\":%lld, \"type\":\"%s\", \"lots\":%.2f}", 
                        (char*)data->message, 
                        data->responseValue, 
                        (long long)data->responseValue,
                        typeStr.c_str(),
                        data->param1
                    );
                    responseBody = std::string(msgVal);
                } else if (path == "/symbol_info" || path == "/info") {
                    responseBody = "{\"status\":\"ok\", \"data\":" + std::string((char*)data->message) + "}";
                } else if (path == "/positions") {
                    responseBody = "{\"status\":\"ok\", \"positions\":" + std::string((char*)data->message) + "}";
                } else if (path == "/account") {
                    responseBody = "{\"status\":\"ok\", \"account\":" + std::string((char*)data->message) + "}";
                } else {
                    responseBody = "{\"status\":\"ok\", \"msg\":\"" + std::string((char*)data->message) + "\"}";
                }
                return true;
            }
            
            if (spinCount++ < 1000) std::this_thread::yield();
            else std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        return false;
    };

    if (path == "/buy" || path == "/sell") {
        std::string symbol = "EURUSD";
        double lots = 0.1;
        size_t symPos = query.find("symbol=");
        if (symPos != std::string::npos) {
            size_t end = query.find("&", symPos);
            symbol = query.substr(symPos + 7, end - (symPos + 7));
        }
        size_t lotPos = query.find("lots=");
        if (lotPos != std::string::npos) {
            size_t end = query.find("&", lotPos);
            lots = std::stod(query.substr(lotPos + 5, end - (lotPos + 5)));
        }
        int cmd = (path == "/buy") ? 1 : 2;
        int index = sm->sendCommand(cmd, symbol, lots, 0);
        pollCommand(index, true);
    } else if (path == "/close_all") {
        std::string symbol = "ALL";
        size_t symPos = query.find("symbol=");
        if (symPos != std::string::npos) {
            size_t end = query.find("&", symPos);
            symbol = query.substr(symPos + 7, end - (symPos + 7));
        }
        int index = sm->sendCommand(3, symbol, 0, 0);
        pollCommand(index, false);
    } else if (path == "/symbol_info" || path == "/info") {
        std::string symbol = "EURUSD";
        size_t symPos = query.find("symbol=");
        if (symPos != std::string::npos) {
            size_t end = query.find("&", symPos);
            symbol = query.substr(symPos + 7, end - (symPos + 7));
        }
        int index = sm->sendCommand(CMD_SYMBOL_INFO, symbol, 0, 0);
        pollCommand(index, false);
    } else if (path == "/positions") {
        int index = sm->sendCommand(CMD_LIST_POSITIONS, "ALL", 0, 0);
        pollCommand(index, false);
    } else if (path == "/close") {
        double ticket = 0;
        size_t tickPos = query.find("ticket=");
        if (tickPos != std::string::npos) {
             size_t end = query.find("&", tickPos);
             ticket = std::stod(query.substr(tickPos + 7, end - (tickPos + 7)));
        }
        int index = sm->sendCommand(CMD_CLOSE_TICKET, "ALL", ticket, 0);
        pollCommand(index, false);
    } else if (path == "/pnl") {
        int index = sm->sendCommand(CMD_GET_PNL, "ALL", 0, 0);
        pollCommand(index, false);
    } else if (path == "/account") {
        int index = sm->sendCommand(CMD_ACCOUNT_INFO, "ALL", 0, 0);
        pollCommand(index, false);
    } else if (path == "/api_status") {
        responseBody = "{\"status\":\"ok\", \"msg\":\"Bridge is Online\", \"version\":\"1.0\", \"mode\":\"Stable\"}";
    }

    sendResponse(clientSocket, responseBody);
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto totalUs = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime).count();
    
    if (path != "/pnl") { 
        if (responseBody.find("unknown_command") != std::string::npos) {
            // std::cout << "[API Error] Unknown Path: [" << path << "]" << std::endl;
        }
        // printf("[API] %-12s | Status: 200 | Bridge Latency: %lld us (%.3f ms)\n", 
        //        path.c_str(), totalUs, totalUs / 1000.0);
    }

    closesocket(clientSocket);
}

bool HttpServer::validateSecret(const std::string& request) {
    if (apiSecret.empty()) return true;
    size_t headerPos = request.find("X-API-Secret: " + apiSecret);
    if (headerPos != std::string::npos) return true;
    size_t queryPos = request.find("secret=" + apiSecret);
    if (queryPos != std::string::npos) return true;
    return false;
}

std::string HttpServer::parseRequest(const std::string& request, std::string& path, std::string& query) {
    std::stringstream ss(request);
    std::string method, fullPath;
    ss >> method >> fullPath;
    size_t qPos = fullPath.find("?");
    if (qPos != std::string::npos) {
        path = fullPath.substr(0, qPos);
        query = fullPath.substr(qPos + 1);
    } else {
        path = fullPath;
        query = "";
    }
    return method;
}

void HttpServer::sendResponse(SOCKET clientSocket, const std::string& body) {
    std::string response = "HTTP/1.1 200 OK\r\n"
                           "Content-Type: application/json\r\n"
                           "Access-Control-Allow-Origin: *\r\n"
                           "Content-Length: " + std::to_string(body.length()) + "\r\n"
                           "\r\n" + body;
    send(clientSocket, response.c_str(), (int)response.length(), 0);
}
