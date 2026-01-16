# How to Clean Rebuild & Update

You have made significant changes to both C++ and MQL5. You MUST rebuild both for the new features (Live Stream, P&L) to work.

## 1. Rebuild C++ Bridge
1. Open terminal in `c:\Users\Shri\Desktop\cppAPI`.
2. Run:
   ```powershell
   g++ -O3 -I./include src/main.cpp src/HttpServer.cpp src/SharedMemory.cpp src/TcpServer.cpp -o bin/trading_bridge.exe -lws2_32 -lwinmm
   ```
   *(If you are using MSVC/Visual Studio, use "Build Solution" or "Rebuild" in the IDE).*

## 2. Recompile MQL5 EA
1. Open `CppBridgeEA.mq5` in MetaEditor.
2. Click **Compile** (F7).
3. Ensure there are **0 Errors**.

## 3. Restart Everything
1. Close any running `trading_bridge.exe` windows.
2. Remove the EA from the chart in MT5.
3. Start `trading_bridge.exe` again.
4. Drag `CppBridgeEA` back onto the chart.

## 4. Verification
1. Run `python live_stream_positions.py`.
2. Open a trade manually in MT5 or use `python open_trade.py`.
3. Watch for `🔔 [LIVE POS]` updates.
