#include "../include/HttpServer.h"
#include "../include/WsServer.h"
#include "../include/SharedMemory.h"
#include "../include/TickMemory.h"
#include "../include/StreamMemory.h"
#include <iostream>
#include <string>
#include <thread>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winmm.lib")
#include <timeapi.h>

int main() {
    timeBeginPeriod(1); 
    std::cout << "Initializing Trading Bridge (WebSocket Edition)..." << std::endl;

    // 1. Order Channel
    SharedMemoryManager sm(L"Local\\MT5_CPP_Bridge");
    if (!sm.initialize()) {
        std::cerr << "Failed to initialize Shared Memory (Orders)." << std::endl;
        return 1;
    }

    // 2. Tick Channel
    TickMemoryManager tm(L"Local\\MT5_CPP_Ticks_V3");
    if (!tm.initialize()) {
        std::cerr << "Failed to initialize Shared Memory (Ticks)." << std::endl;
        return 1;
    }
    
    // 3. Stream Channel (New)
    StreamMemoryManager streamMem(L"Local\\MT5_CPP_Stream");
    if (!streamMem.initialize()) {
        std::cerr << "Failed to initialize Shared Memory (Stream)." << std::endl;
        return 1;
    }
    
    std::cout << "Shared Memory connected." << std::endl;
    
    std::string apiSecret = "shri_secret_123";
    HttpServer httpServer(&sm, apiSecret);
    WsServer wsServer(&tm, &streamMem); // Changed to WsServer

    try {
        // Run WebSocket Server in a separate thread
        std::thread wsThread([&wsServer]() {
            try {
                wsServer.start(8081);
            } catch (const std::exception& e) {
                std::cerr << "WS Server Thread Crash: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "WS Server Thread Crash: Unknown Error" << std::endl;
            }
        });

        // Run HTTP Server in main thread (blocking)
        httpServer.start(8080);
        
        if (wsThread.joinable()) wsThread.join();

    } catch (const std::exception& e) {
        std::cerr << "Main Thread Crash: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
