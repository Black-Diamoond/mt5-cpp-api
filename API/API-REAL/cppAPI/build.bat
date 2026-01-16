@echo off
echo Building Trading Bridge...
g++ -O3 -I./include src/main.cpp src/HttpServer.cpp src/SharedMemory.cpp src/WsServer.cpp src/TickMemory.cpp -o bin/trading_bridge.exe -lws2_32 -lwinmm -lcrypt32
if %errorlevel% neq 0 (
    echo Build Failed!
    exit /b %errorlevel%
)
echo Build Success! bin\trading_bridge.exe created.
