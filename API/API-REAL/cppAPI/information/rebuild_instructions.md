# How to Clean Rebuild & Update

You have made significant changes to both C++ and MQL5. You MUST rebuild both for the new features (Live Stream, P&L) to work.

## 1. Rebuild C++ Bridge
1. Open terminal in `c:\Users\Shri\Desktop\cppAPI`.
2. Run:
   ```powershell
   g++ -O3 -I./include src/main.cpp src/HttpServer.cpp src/SharedMemory.cpp src/TcpServer.cpp -o bin/trading_bridge.exe -lws2_32 -lwinmm
   ```
   *(If you are using MSVC/Visual Studio, use "Build Solution" or "Rebuild" in the IDE).*

## 2. Recompile MQL5 EAs
1. Open MetaEditor (**F4**).
2. Compile `OrderEA.mq5` -> `OrderEA.ex5` (0 Errors).
3. Compile `DataEA.mq5` -> `DataEA.ex5` (0 Errors).

## 3. Restart Everything
1. Close `trading_bridge.exe`.
2. **Chart 1**: Attach `OrderEA`.
3. **Chart 2**: Attach `DataEA`.
4. Start `trading_bridge.exe` as Administrator.

## 4. Verification
1. Run `python live_stream_positions.py`.
2. Open a trade manually in MT5 or use `python open_trade.py`.
3. Watch for `🔔 [LIVE POS]` updates.
