//+------------------------------------------------------------------+
//|                                                      DataEA.mq5 |
//|        Dedicated Data Streaming EA (Ticks & Positions)           |
//|                 Optimized for High-Speed Broadcasting            |
//+------------------------------------------------------------------+
#property copyright "Agent"
#property version   "2.00"

#define FILE_MAP_ALL_ACCESS 0xF001F
#define PAGE_READWRITE 0x04

// --- DATA STRUCTURES ---

struct TickData {
   uchar symbol[32];
   double bid;
   double ask;
   long time_msc;
   ulong sequence; 
};

#define TICK_BUFFER_SIZE 65536
#define STREAM_BUFFER_SIZE 1024

struct TickRingBuffer {
   long head; 
   TickData buffer[TICK_BUFFER_SIZE];
};

struct StreamData {
   char message[256];
   ulong sequence;
};

struct StreamRingBuffer {
   long head;
   StreamData buffer[STREAM_BUFFER_SIZE];
};

// --- SHARED GLOBALS ---
ulong hTickMap = 0;
ulong pTickRingBuffer = 0; 

ulong hStreamMap = 0;
ulong pSharedData_Stream = 0;

// --- HFT CACHE ---
string g_SymbolNames[]; 
MqlTick g_LastTicks[];  
int g_TotalSymbols = 0;
input string InpFilterSymbols = "";

// Import Windows DLL functions
#import "kernel32.dll"
   ulong OpenFileMappingW(uint dwDesiredAccess, int bInheritHandle, string lpName);
   ulong CreateFileMappingW(ulong hFile, int lpFileMappingAttributes, uint flProtect, uint dwMaximumSizeHigh, uint dwMaximumSizeLow, string lpName);
   ulong MapViewOfFile(ulong hFileMappingObject, uint dwDesiredAccess, uint dwFileOffsetHigh, uint dwFileOffsetLow, ulong dwNumberOfBytesToMap);
   int UnmapViewOfFile(ulong lpBaseAddress);
   int CloseHandle(ulong hObject);
   
   void RtlMoveMemory(ulong &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, ulong &src, uint size);
   void RtlMoveMemory(TickData &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, TickData &src, uint size);
   void RtlMoveMemory(StreamData &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, StreamData &src, uint size);
   void RtlMoveMemory(ulong dst, const uchar &src[], uint size);
   void RtlMoveMemory(uchar &dst[], ulong src, uint size);
#import

int OnInit()
{
   Print("DataEA: Connecting to Tick/Stream Channels...");
   
   // 1. Tick Channel
   hTickMap = OpenFileMappingW(FILE_MAP_ALL_ACCESS, 0, "Local\\MT5_CPP_Ticks_V3");
   if(hTickMap == 0) {
      hTickMap = CreateFileMappingW(0xFFFFFFFFFFFFFFFF, 0, PAGE_READWRITE, 0, (uint)sizeof(TickRingBuffer), "Local\\MT5_CPP_Ticks_V3");
   }
   if(hTickMap != 0) {
      pTickRingBuffer = MapViewOfFile(hTickMap, FILE_MAP_ALL_ACCESS, 0, 0, (uint)sizeof(TickRingBuffer));
   }

   // 2. Stream Channel
   hStreamMap = OpenFileMappingW(FILE_MAP_ALL_ACCESS, 0, "Local\\MT5_CPP_Stream");
   if(hStreamMap == 0) {
      hStreamMap = CreateFileMappingW(0xFFFFFFFFFFFFFFFF, 0, PAGE_READWRITE, 0, (uint)sizeof(StreamRingBuffer), "Local\\MT5_CPP_Stream");
   }
   if(hStreamMap != 0) {
      pSharedData_Stream = MapViewOfFile(hStreamMap, FILE_MAP_ALL_ACCESS, 0, 0, (uint)sizeof(StreamRingBuffer));
   }

   Print("DataEA: Configured. Filtering symbols...");
   
   string filter_array[];
   int filter_count = StringSplit(InpFilterSymbols, ',', filter_array);
   for(int i=0; i<filter_count; i++) {
       StringTrimLeft(filter_array[i]); StringTrimRight(filter_array[i]);
   }

   int total_market_watch = SymbolsTotal(true);
   int final_count = 0;
   
   // Pre-scan for array sizing
   for(int i=0; i<total_market_watch; i++) {
        string name = SymbolName(i, true);
        bool match = (filter_count == 0);
        for(int j=0; j<filter_count; j++) { if(name == filter_array[j]) { match = true; break; } }
        if(match) final_count++;
   }
   
   g_TotalSymbols = final_count;
   ArrayResize(g_SymbolNames, g_TotalSymbols);
   ArrayResize(g_LastTicks, g_TotalSymbols);
   
   int idx = 0;
   for(int i=0; i<total_market_watch; i++) {
      string name = SymbolName(i, true);
      bool match = (filter_count == 0); 
      for(int j=0; j<filter_count; j++) { if(name == filter_array[j]) { match = true; break; } }
      if(match) {
         g_SymbolNames[idx] = name;
         ZeroMemory(g_LastTicks[idx]);
         idx++;
      }
   }
   
   Print("DataEA: Scanning ", g_TotalSymbols, " Symbols.");

   // Use OnTimer for loop
   EventSetMillisecondTimer(10); 
   return(INIT_SUCCEEDED);
}

void OnDeinit(const int reason)
{
   if(pTickRingBuffer != 0) UnmapViewOfFile(pTickRingBuffer);
   if(hTickMap != 0) CloseHandle(hTickMap);
   if(pSharedData_Stream != 0) UnmapViewOfFile(pSharedData_Stream);
   if(hStreamMap != 0) CloseHandle(hStreamMap);
}

void OnTimer()
{
   EventKillTimer();
   RunDataLoop();
}

void RunDataLoop()
{
   Print("DATA STREAMING LOOP STARTED 📡");
   ulong lastHeartbeat = GetMicrosecondCount();
   
   while(!IsStopped()) {
      if(GetMicrosecondCount() - lastHeartbeat > 5000000) {
         Print("❤️ DataEA Alive... (Stream: ", pSharedData_Stream ? "OK" : "NULL", ")");
         lastHeartbeat = GetMicrosecondCount();
      }

      // 1. Update Ticks (SCAN ALL SYMBOLS - MAXIMUM SPEED)
      MqlTick ct;
      for(int i=0; i<g_TotalSymbols; i++) {
         if(SymbolInfoTick(g_SymbolNames[i], ct)) {
            // Basic Changed Check (Time or Ask/Bid)
            if(ct.time_msc != g_LastTicks[i].time_msc || 
               ct.ask != g_LastTicks[i].ask || 
               ct.bid != g_LastTicks[i].bid) {
                
                WriteTickToSharedMemory(g_SymbolNames[i], ct);
                g_LastTicks[i] = ct;
                
                // Debug Print REMOVED for Max Speed
                /*
                static int debug_counter = 0;
                debug_counter++;
                if(debug_counter % 100 == 0) {
                    Print("DEBUG: DataEA Writing Tick ", g_SymbolNames[i]);
                }
                */
            }
         }
      }
      
      // 2. Broadcast Live Positions (Full 0ms Streaming)
      BroadcastAllPositions();
      
      Sleep(0); // Yield only (Max Speed)
   }
}

void WriteTickToSharedMemory(string symbol, const MqlTick &tick) {
   if(pTickRingBuffer == 0) return;
   
   ulong headPosition = 0;
   RtlMoveMemory(headPosition, (ulong)pTickRingBuffer, sizeof(ulong)); 
   
   TickData data;
   StringToCharArray(symbol, data.symbol); 
   data.bid = tick.bid;
   data.ask = tick.ask;
   data.time_msc = tick.time_msc;
   data.sequence = headPosition + 1;
   
   ulong offset = sizeof(ulong) + (headPosition % TICK_BUFFER_SIZE) * sizeof(TickData);
   RtlMoveMemory(pTickRingBuffer + offset, data, sizeof(TickData));
   
   headPosition++;
   RtlMoveMemory((ulong)pTickRingBuffer, headPosition, sizeof(ulong));
}

void WriteToStream(string msg) {
   if(pSharedData_Stream == 0) return;
   
   ulong head = 0; 
   // Cast Address to (ulong) to force Pass-By-Value overload (Reading FROM memory)
   RtlMoveMemory(head, (ulong)pSharedData_Stream, 8); 
   
   StreamData data;
   StringToCharArray(msg, data.message);
   data.sequence = head;
   
   ulong index = head % STREAM_BUFFER_SIZE;
   ulong slotAddr = pSharedData_Stream + 8 + (index * sizeof(StreamData));
   // Cast Address to (ulong) (Writing TO memory)
   RtlMoveMemory((ulong)slotAddr, data, sizeof(StreamData));
   
   head++;
   // Cast Address to (ulong) (Writing TO memory)
   RtlMoveMemory((ulong)pSharedData_Stream, head, 8);
}

// Extract request_id from comment "REQ_123_SLOT_45" -> 123
long ExtractRequestId(string comment) {
   int pos = StringFind(comment, "REQ_");
   if(pos < 0) return 0;
   int endPos = StringFind(comment, "_SLOT_", pos);
   if(endPos < 0) return 0;
   string reqStr = StringSubstr(comment, pos + 4, endPos - (pos + 4));
   return StringToInteger(reqStr);
}

// Combined: Position Updates + Execution Report Broadcasting
void OnTradeTransaction(const MqlTradeTransaction &trans,
                        const MqlTradeRequest &request,
                        const MqlTradeResult &result)
{
   // DEBUG: Print when called
   Print("🔔 OnTradeTransaction called! Type: ", trans.type, " Comment: ", request.comment);
   
   // 1. Broadcast position updates (original functionality)
   if(trans.type == TRADE_TRANSACTION_POSITION || 
      trans.type == TRADE_TRANSACTION_DEAL_ADD || 
      trans.type == TRADE_TRANSACTION_ORDER_DELETE) 
   {
       if(PositionSelectByTicket(trans.position)) {
           BroadcastAllPositions();
      }
   }
   
   // 2. Broadcast execution reports (HFT functionality)
   if(pSharedData_Stream == 0) {
      Print("⚠️ Stream memory not connected!");
      return;
   }
   
   if(trans.type != TRADE_TRANSACTION_DEAL_ADD) return;
   
   // Extract request_id from comment
   long request_id = ExtractRequestId(request.comment);
   Print("🔍 Extracted request_id: ", request_id, " from comment: ", request.comment);
   
   if(request_id == 0) {
      Print("⚠️ request_id is 0, skipping execution report");
      return; // Not our order
   }
   
   // Get deal details
   ulong deal_ticket = trans.deal;
   if(!HistoryDealSelect(deal_ticket)) {
      Print("⚠️ HistoryDealSelect failed for deal: ", deal_ticket);
      return;
   }
   
   string symbol = HistoryDealGetString(deal_ticket, DEAL_SYMBOL);
   double volume = HistoryDealGetDouble(deal_ticket, DEAL_VOLUME);
   double price = HistoryDealGetDouble(deal_ticket, DEAL_PRICE);
   double profit = HistoryDealGetDouble(deal_ticket, DEAL_PROFIT);
   long deal_time = HistoryDealGetInteger(deal_ticket, DEAL_TIME);
   long magic = HistoryDealGetInteger(deal_ticket, DEAL_MAGIC);
   ENUM_DEAL_TYPE deal_type = (ENUM_DEAL_TYPE)HistoryDealGetInteger(deal_ticket, DEAL_TYPE);
   ENUM_DEAL_ENTRY entry_type = (ENUM_DEAL_ENTRY)HistoryDealGetInteger(deal_ticket, DEAL_ENTRY);
   
   // Build execution report
   string report = "";
   
   if(entry_type == DEAL_ENTRY_IN) {
      // OPEN execution report
      report = "EXEC|" + IntegerToString(request_id) + "|FILLED|" + 
               IntegerToString(trans.order) + "|" +
               symbol + "|" +
               (deal_type == DEAL_TYPE_BUY ? "BUY" : "SELL") + "|" +
               DoubleToString(volume, 2) + "|" +
               DoubleToString(price, 5) + "|" +
               IntegerToString(magic) + "|" +
               IntegerToString(deal_time);
   } else if(entry_type == DEAL_ENTRY_OUT) {
      // CLOSE execution report
      report = "CLOSE|" + IntegerToString(request_id) + "|CLOSED|" +
               IntegerToString(trans.order) + "|" +
               symbol + "|" +
               DoubleToString(price, 5) + "|" +
               DoubleToString(profit, 2) + "|" +
               IntegerToString(deal_time);
   }
   
   if(report == "") return;
   
   // Broadcast via Stream channel
   long head = 0;
   RtlMoveMemory(head, pSharedData_Stream, 8);
   
   int index = (int)(head % STREAM_BUFFER_SIZE);
   ulong dataAddress = pSharedData_Stream + 8 + (index * sizeof(StreamData));
   
   StreamData sData;
   ZeroMemory(sData);
   StringToCharArray(report, sData.message, 0, WHOLE_ARRAY, CP_UTF8);
   sData.sequence = (ulong)head;
   
   RtlMoveMemory(dataAddress, sData, (uint)sizeof(StreamData));
   
   head++;
   RtlMoveMemory(pSharedData_Stream, head, 8);
}

void BroadcastAllPositions() {
    int total = PositionsTotal();
    for(int i=total-1; i>=0; i--) {
        ulong ticket = PositionGetTicket(i);
        if(PositionSelectByTicket(ticket)) {
            string msg = "POS:" + IntegerToString(ticket) + "," + 
                         PositionGetString(POSITION_SYMBOL) + "," + 
                         IntegerToString(PositionGetInteger(POSITION_TYPE)) + "," + 
                         DoubleToString(PositionGetDouble(POSITION_VOLUME), 2) + "," + 
                         DoubleToString(PositionGetDouble(POSITION_PRICE_OPEN), 5) + "," + 
                         DoubleToString(PositionGetDouble(POSITION_PROFIT), 2);
            WriteToStream(msg);
        }
    }
}
