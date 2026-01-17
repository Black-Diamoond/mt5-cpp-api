//+------------------------------------------------------------------+
//|                                                     OrderEA.mq5 |
//|        Parallel Order Execution EA (Batch Fire + Event Match)    |
//|                  Optimized for True 0ms Latency                  |
//+------------------------------------------------------------------+
#property copyright "Agent"
#property version   "3.00"

#define FILE_MAP_ALL_ACCESS 0xF001F
#define PAGE_READWRITE 0x04

// Command IDs
#define CMD_BUY 1
#define CMD_SELL 2
#define CMD_CLOSE_ALL 3
#define CMD_SYMBOL_INFO 5
#define CMD_LIST_POSITIONS 6
#define CMD_CLOSE_TICKET 7
#define CMD_GET_PNL 8
#define CMD_ACCOUNT_INFO 10

#define TRADING_STATUS_PENDING 0
#define TRADING_STATUS_OK 1
#define TRADING_STATUS_ERROR 2

struct TradingCommand {
   int commandId;
   int status;
   double param1;
   double param2;
   uchar symbol[32];
   uchar message[512]; 
   double responseValue;
   long request_id;  // HFT-style tracking
};

#define CMD_BUFFER_SIZE 20000 

struct CommandRingBuffer {
   long head; 
   long tail; 
   TradingCommand buffer[CMD_BUFFER_SIZE];
};

ulong hMapFile = 0;
ulong pSharedData = 0;
ulong baseAddress = 0;

// Import Windows DLL functions
#import "kernel32.dll"
   ulong OpenFileMappingW(uint dwDesiredAccess, int bInheritHandle, string lpName);
   ulong CreateFileMappingW(ulong hFile, int lpFileMappingAttributes, uint flProtect, uint dwMaximumSizeHigh, uint dwMaximumSizeLow, string lpName);
   ulong MapViewOfFile(ulong hFileMappingObject, uint dwDesiredAccess, uint dwFileOffsetHigh, uint dwFileOffsetLow, ulong dwNumberOfBytesToMap);
   int UnmapViewOfFile(ulong lpBaseAddress);
   int CloseHandle(ulong hObject);
   
   void RtlMoveMemory(ulong &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, ulong &src, uint size);
   void RtlMoveMemory(long &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, long &src, uint size);
   void RtlMoveMemory(int &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, int &src, uint size);
   void RtlMoveMemory(double &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, double &src, uint size);
   void RtlMoveMemory(TradingCommand &dst, ulong src, uint size);
   void RtlMoveMemory(ulong dst, TradingCommand &src, uint size);
   void RtlMoveMemory(ulong dst, const uchar &src[], uint size);
   void RtlMoveMemory(uchar &dst[], ulong src, uint size);
#import

int OnInit()
{
   Print("OrderEA v3.0: Parallel Execution Mode");
   
   hMapFile = OpenFileMappingW(FILE_MAP_ALL_ACCESS, 0, "Local\\MT5_CPP_Bridge");
   if(hMapFile == 0) {
      Print("Creating Shared Memory...");
      hMapFile = CreateFileMappingW(0xFFFFFFFFFFFFFFFF, 0, PAGE_READWRITE, 0, (uint)sizeof(CommandRingBuffer), "Local\\MT5_CPP_Bridge");
      if(hMapFile == 0) return(INIT_FAILED);
   }
   
   pSharedData = MapViewOfFile(hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, (uint)sizeof(CommandRingBuffer)); 
   if(pSharedData == 0) return(INIT_FAILED);
   
   baseAddress = pSharedData + 16; // Skip head/tail
   
   Print("OrderEA: Connected! Batch Processing Active.");
   EventSetMillisecondTimer(1); // Ultra-fast polling
   return(INIT_SUCCEEDED);
}

void OnDeinit(const int reason)
{
   if(pSharedData != 0) UnmapViewOfFile(pSharedData);
   if(hMapFile != 0) CloseHandle(hMapFile);
}

void OnTimer()
{
   ProcessBatchOrders();
}

// Extract slot index from comment "SLOT_123" -> 123
int ExtractSlotIndex(string comment) {
   int pos = StringFind(comment, "SLOT_");
   if(pos < 0) return -1;
   string numStr = StringSubstr(comment, pos + 5);
   return (int)StringToInteger(numStr);
}

// Batch parallel execution
void ProcessBatchOrders()
{
   if(pSharedData == 0) return;
   
   // Collect all pending orders
   for(int index = 0; index < CMD_BUFFER_SIZE; index++) {
      ulong slotAddress = baseAddress + (ulong)(index * sizeof(TradingCommand));
      TradingCommand cmd;
      RtlMoveMemory(cmd, slotAddress, (uint)sizeof(TradingCommand));
      
      if(cmd.status != TRADING_STATUS_PENDING) continue;
      
      string sym = CharArrayToString(cmd.symbol);
      
      // === BUY/SELL (Parallel Execution) ===
      if(cmd.commandId == CMD_BUY || cmd.commandId == CMD_SELL) {
         // Ensure symbol is selected
         if(!SymbolInfoInteger(sym, SYMBOL_SELECT)) {
            SymbolSelect(sym, true);
         }
         
         // Build request
         MqlTradeRequest request;
         MqlTradeResult result;
         ZeroMemory(request);
         ZeroMemory(result);
         
         request.symbol = sym;
         request.deviation = 10;
         request.magic = (ulong)cmd.param2;
         request.action = TRADE_ACTION_DEAL;
         request.volume = cmd.param1;
         request.comment = "REQ_" + IntegerToString(cmd.request_id) + "_SLOT_" + IntegerToString(index);
         
         int filling = (int)SymbolInfoInteger(sym, SYMBOL_FILLING_MODE);
         if((filling & SYMBOL_FILLING_IOC) == SYMBOL_FILLING_IOC) {
            request.type_filling = ORDER_FILLING_IOC;
         } else if((filling & SYMBOL_FILLING_FOK) == SYMBOL_FILLING_FOK) {
            request.type_filling = ORDER_FILLING_FOK;
         } else {
            request.type_filling = ORDER_FILLING_RETURN;
         }
         
         if(cmd.commandId == CMD_BUY) {
            request.type = ORDER_TYPE_BUY;
            request.price = SymbolInfoDouble(sym, SYMBOL_ASK);
         } else {
            request.type = ORDER_TYPE_SELL;
            request.price = SymbolInfoDouble(sym, SYMBOL_BID);
         }
         
         // FIRE IMMEDIATELY (Parallel execution)
         if(OrderSendAsync(request, result)) {
            cmd.status = TRADING_STATUS_OK;
            cmd.responseValue = (double)result.request_id;
            StringToCharArray("Processing...", cmd.message);
            RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
         } else {
            cmd.status = TRADING_STATUS_ERROR;
            StringToCharArray("Failed: " + IntegerToString(result.retcode), cmd.message);
            RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
         }
      }
      
      // === CLOSE_ALL (Parallel Execution) ===
      else if(cmd.commandId == CMD_CLOSE_ALL) {
         int fired = 0;
         for(int i = PositionsTotal() - 1; i >= 0; i--) {
            ulong ticket = PositionGetTicket(i);
            if(ticket > 0) {
               MqlTradeRequest req;
               MqlTradeResult res;
               ZeroMemory(req);
               req.action = TRADE_ACTION_DEAL;
               req.position = ticket;
               req.symbol = PositionGetString(POSITION_SYMBOL);
               req.volume = PositionGetDouble(POSITION_VOLUME);
               req.type = (PositionGetInteger(POSITION_TYPE) == POSITION_TYPE_BUY) ? ORDER_TYPE_SELL : ORDER_TYPE_BUY;
               req.price = (req.type == ORDER_TYPE_SELL) ? SymbolInfoDouble(req.symbol, SYMBOL_BID) : SymbolInfoDouble(req.symbol, SYMBOL_ASK);
               req.comment = "CLOSE_ALL_" + IntegerToString(ticket);
               
               if(OrderSendAsync(req, res)) fired++; // Parallel fire
            }
         }
         cmd.status = TRADING_STATUS_OK;
         cmd.responseValue = fired;
         StringToCharArray("Fired: " + IntegerToString(fired) + " close orders", cmd.message);
         RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
      }
      
      // === CLOSE_TICKET (Parallel Execution) ===
      else if(cmd.commandId == CMD_CLOSE_TICKET) {
         ulong ticket = (ulong)cmd.param1;
         if(PositionSelectByTicket(ticket)) {
            MqlTradeRequest req;
            MqlTradeResult res;
            ZeroMemory(req);
            req.action = TRADE_ACTION_DEAL;
            req.position = ticket;
            req.symbol = PositionGetString(POSITION_SYMBOL);
            req.volume = PositionGetDouble(POSITION_VOLUME);
            req.type = (PositionGetInteger(POSITION_TYPE) == POSITION_TYPE_BUY) ? ORDER_TYPE_SELL : ORDER_TYPE_BUY;
            req.price = (req.type == ORDER_TYPE_SELL) ? SymbolInfoDouble(req.symbol, SYMBOL_BID) : SymbolInfoDouble(req.symbol, SYMBOL_ASK);
            req.comment = "CLOSE_" + IntegerToString(ticket);
            
            if(OrderSendAsync(req, res)) {
               cmd.status = TRADING_STATUS_OK;
               cmd.responseValue = (double)ticket;
               StringToCharArray("Closing ticket: " + IntegerToString(ticket), cmd.message);
            } else {
               cmd.status = TRADING_STATUS_ERROR;
               StringToCharArray("Failed: " + IntegerToString(res.retcode), cmd.message);
            }
         } else {
            cmd.status = TRADING_STATUS_ERROR;
            StringToCharArray("Ticket not found: " + IntegerToString(ticket), cmd.message);
         }
         RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
      }
      
      // === LIST_POSITIONS (Detailed) ===
      else if(cmd.commandId == CMD_LIST_POSITIONS) {
         int total = PositionsTotal();
         cmd.status = TRADING_STATUS_OK;
         cmd.responseValue = total;
         
         // Build detailed position list (first 5 positions for message size limit)
         string details = "";
         int count = (total > 5) ? 5 : total;
         for(int i = 0; i < count; i++) {
            if(PositionGetTicket(i) > 0) {
               ulong ticket = PositionGetTicket(i);
               string symbol = PositionGetString(POSITION_SYMBOL);
               long type = PositionGetInteger(POSITION_TYPE);
               double volume = PositionGetDouble(POSITION_VOLUME);
               double open_price = PositionGetDouble(POSITION_PRICE_OPEN);
               double profit = PositionGetDouble(POSITION_PROFIT);
               long magic = PositionGetInteger(POSITION_MAGIC);
               
               details += IntegerToString(ticket) + "," + symbol + "," + 
                         IntegerToString(type) + "," + DoubleToString(volume, 2) + "," +
                         DoubleToString(open_price, 5) + "," + DoubleToString(profit, 2) + "," +
                         IntegerToString(magic) + ";";
            }
         }
         
         StringToCharArray("Total: " + IntegerToString(total) + "|" + details, cmd.message);
         RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
      }
      
      // === POSITION_INFO (Single Position Details) ===
      else if(cmd.commandId == CMD_SYMBOL_INFO) {
         // Reuse CMD_SYMBOL_INFO (5) for position info when param1 is ticket number
         if(cmd.param1 > 0) {
            // Position info mode
            ulong ticket = (ulong)cmd.param1;
            if(PositionSelectByTicket(ticket)) {
               string symbol = PositionGetString(POSITION_SYMBOL);
               long type = PositionGetInteger(POSITION_TYPE);
               double volume = PositionGetDouble(POSITION_VOLUME);
               double open_price = PositionGetDouble(POSITION_PRICE_OPEN);
               double current_price = PositionGetDouble(POSITION_PRICE_CURRENT);
               double profit = PositionGetDouble(POSITION_PROFIT);
               long magic = PositionGetInteger(POSITION_MAGIC);
               long open_time = PositionGetInteger(POSITION_TIME);
               
               cmd.status = TRADING_STATUS_OK;
               cmd.responseValue = (double)ticket;
               cmd.param1 = open_price;
               cmd.param2 = profit;
               
               // Format: ticket|symbol|type|volume|open_price|current_price|profit|magic|open_time
               string msg = IntegerToString(ticket) + "|" + symbol + "|" + 
                           IntegerToString(type) + "|" + DoubleToString(volume, 2) + "|" +
                           DoubleToString(open_price, 5) + "|" + DoubleToString(current_price, 5) + "|" +
                           DoubleToString(profit, 2) + "|" + IntegerToString(magic) + "|" +
                           IntegerToString(open_time);
               
               StringToCharArray(msg, cmd.message);
            } else {
               cmd.status = TRADING_STATUS_ERROR;
               StringToCharArray("Position not found: " + IntegerToString(ticket), cmd.message);
            }
            RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
         } else {
            // Symbol info mode (original)
            double bid = SymbolInfoDouble(sym, SYMBOL_BID);
            double ask = SymbolInfoDouble(sym, SYMBOL_ASK);
            cmd.status = TRADING_STATUS_OK;
            cmd.responseValue = bid;
            cmd.param1 = ask;
            StringToCharArray("Bid: " + DoubleToString(bid, 5) + " Ask: " + DoubleToString(ask, 5), cmd.message);
            RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
         }
      }
      
      // === GET_PNL ===
      else if(cmd.commandId == CMD_GET_PNL) {
         double pnl = 0;
         for(int i = 0; i < PositionsTotal(); i++) {
            if(PositionGetTicket(i) > 0) {
               pnl += PositionGetDouble(POSITION_PROFIT);
            }
         }
         cmd.status = TRADING_STATUS_OK;
         cmd.responseValue = pnl;
         StringToCharArray("PNL: " + DoubleToString(pnl, 2), cmd.message);
         RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
      }
      
      // === ACCOUNT_INFO ===
      else if(cmd.commandId == CMD_ACCOUNT_INFO) {
         double balance = AccountInfoDouble(ACCOUNT_BALANCE);
         double equity = AccountInfoDouble(ACCOUNT_EQUITY);
         cmd.status = TRADING_STATUS_OK;
         cmd.responseValue = balance;
         cmd.param1 = equity;
         StringToCharArray("Bal: " + DoubleToString(balance, 2) + " Eq: " + DoubleToString(equity, 2), cmd.message);
         RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
      }
   }
}

// Event-driven result matching
void OnTradeTransaction(const MqlTradeTransaction &trans,
                        const MqlTradeRequest &request,
                        const MqlTradeResult &result)
{
   if(trans.type != TRADE_TRANSACTION_ORDER_ADD && 
      trans.type != TRADE_TRANSACTION_DEAL_ADD) return;
   
   // Extract slot index from comment
   int slotIndex = ExtractSlotIndex(request.comment);
   if(slotIndex < 0 || slotIndex >= CMD_BUFFER_SIZE) return;
   
   // Update correct slot with final result
   ulong slotAddress = baseAddress + (ulong)(slotIndex * sizeof(TradingCommand));
   TradingCommand cmd;
   RtlMoveMemory(cmd, slotAddress, (uint)sizeof(TradingCommand));
   
   // Write accurate result
   cmd.responseValue = (double)trans.order;
   cmd.status = TRADING_STATUS_OK;
   
   string statusMsg = "Order: " + IntegerToString(trans.order);
   if(result.retcode == 10008) statusMsg = "Placed (10008): " + IntegerToString(trans.order);
   
   StringToCharArray(statusMsg, cmd.message);
   RtlMoveMemory(slotAddress, cmd, (uint)sizeof(TradingCommand));
}

// Handle other commands (CLOSE, INFO, etc.)
void OnTick()
{
   // Keep for compatibility
}
