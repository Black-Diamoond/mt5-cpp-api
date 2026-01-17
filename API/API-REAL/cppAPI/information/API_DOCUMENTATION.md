# MT5 C++ Bridge API Documentation (HFT Edition)

Complete API reference for the High-Frequency Trading optimized MT5 C++ Bridge with instant acknowledgment and async execution reports.

---

## 1. Quick Start

### Build & Run
```powershell
.\build.bat
.\bin\trading_bridge.exe
```

**Servers:**
- **HTTP API**: `http://127.0.0.1:8080` (Order execution)
- **WebSocket**: `ws://127.0.0.1:8081` (Live data + Execution reports)

### MT5 Setup (Dual-EA Architecture)
1. **Chart 1**: Attach `OrderEA.ex5` (Order processing)
2. **Chart 2**: Attach `DataEA.ex5` (Data streaming)
3. Enable **Algo Trading**

---

## 2. Authentication

All HTTP requests require authentication:

**Method 1: Query Parameter**
```
http://localhost:8080/buy?symbol=BTCUSDm&lots=0.01&secret=shri_secret_123
```

**Method 2: Header**
```
X-API-Secret: shri_secret_123
```

---

## 3. HTTP API Endpoints

### 3.1 Place Buy Order

**Endpoint:** `GET /buy`

**Parameters:**
- `symbol` (required): Trading symbol (e.g., `BTCUSDm`, `EURUSD`)
- `lots` (required): Volume (e.g., `0.01`, `1.0`)
- `magic` (optional): Magic number for order tracking
- `secret` (required): API authentication secret

**Request Example:**
```
GET http://localhost:8080/buy?symbol=BTCUSDm&lots=0.01&magic=12345&secret=shri_secret_123
```

**Instant Response (0ms):**
```json
{
  "status": "ACCEPTED",
  "request_id": 1737122340123,
  "slot": 5
}
```

**WebSocket Execution Report (50-100ms later):**
```
EXEC|1737122340123|FILLED|987654|BTCUSDm|BUY|0.01|95234.50|12345|1737122340
```

**Format:** `EXEC|request_id|status|ticket|symbol|side|volume|price|magic|timestamp`

---

### 3.2 Place Sell Order

**Endpoint:** `GET /sell`

**Parameters:**
- `symbol` (required): Trading symbol
- `lots` (required): Volume
- `magic` (optional): Magic number
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/sell?symbol=EURUSD&lots=0.5&secret=shri_secret_123
```

**Instant Response:**
```json
{
  "status": "ACCEPTED",
  "request_id": 1737122340456,
  "slot": 8
}
```

**WebSocket Execution Report:**
```
EXEC|1737122340456|FILLED|987655|EURUSD|SELL|0.50|1.08450|0|1737122340
```

---

### 3.3 Close All Positions

**Endpoint:** `GET /close_all`

**Parameters:**
- `symbol` (optional): Close positions for specific symbol only (default: `ALL`)
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/close_all?secret=shri_secret_123
```

**Instant Response:**
```json
{
  "status": "ACCEPTED",
  "request_id": 1737122340789
}
```

**WebSocket Close Reports (for each position):**
```
CLOSE|1737122340789|CLOSED|987654|BTCUSDm|95450.75|216.25|1737122400
CLOSE|1737122340789|CLOSED|987655|EURUSD|1.08500|125.50|1737122400
```

**Format:** `CLOSE|request_id|status|ticket|symbol|exit_price|profit|timestamp`

---

### 3.4 Close Single Position

**Endpoint:** `GET /close_ticket`

**Parameters:**
- `ticket` (required): Position ticket number to close
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/close_ticket?ticket=987654&secret=shri_secret_123
```

**Instant Response:**
```json
{
  "status": "ACCEPTED",
  "request_id": 1737122341000,
  "ticket": 987654
}
```

**WebSocket Close Report:**
```
CLOSE|1737122341000|CLOSED|987654|BTCUSDm|95450.75|216.25|1737122400
```

---

### 3.5 Get Symbol Info

**Endpoint:** `GET /symbol_info` or `GET /info`

**Parameters:**
- `symbol` (required): Symbol name
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/symbol_info?symbol=BTCUSDm&secret=shri_secret_123
```

**Response:**
```json
{
  "status": "ok",
  "msg": "Bid: 95234.50000 Ask: 95236.50000",
  "value": 95234.50000,
  "data": {
    "bid": 95234.50000,
    "ask": 95236.50000
  }
}
```

---

---

### 3.6 Get Position Info (Detailed)

**Endpoint:** `GET /position_info`

**Parameters:**
- `ticket` (required): Position ticket number
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/position_info?ticket=987654&secret=shri_secret_123
```

**Response:**
```json
{
  "status": "ok",
  "data": "987654|BTCUSDm|0|0.01|95234.50|95450.75|216.25|12345|1737122340"
}
```

**Data Format:** `ticket|symbol|type|volume|open_price|current_price|profit|magic|open_time`

**Parsed Example:**
```json
{
  "ticket": 987654,
  "symbol": "BTCUSDm",
  "position_type": 0,  // 0=BUY, 1=SELL
  "volume": 0.01,
  "entry_price": 95234.50,
  "current_price": 95450.75,
  "profit": 216.25,
  "magic": 12345,
  "open_time": 1737122340
}
```

---

### 3.7 List Open Positions (Detailed)

**Endpoint:** `GET /list_positions` or `GET /positions`

**Parameters:**
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/list_positions?secret=shri_secret_123
```

**Response:**
```json
{
  "status": "ok",
  "count": 3,
  "data": "Total: 3|987654,BTCUSDm,0,0.01,95234.50,216.25,12345;987655,EURUSD,1,0.50,1.08450,125.50,0;987656,GBPUSD,0,0.25,1.26500,85.00,12345;"
}
```

**Data Format (per position):** `ticket,symbol,type,volume,open_price,profit,magic;`

**Parsed Example:**
```json
{
  "status": "ok",
  "count": 3,
  "positions": [
    {
      "ticket": 987654,
      "symbol": "BTCUSDm",
      "type": 0,
      "volume": 0.01,
      "open_price": 95234.50,
      "profit": 216.25,
      "magic": 12345
    },
    {
      "ticket": 987655,
      "symbol": "EURUSD",
      "type": 1,
      "volume": 0.50,
      "open_price": 1.08450,
      "profit": 125.50,
      "magic": 0
    },
    {
      "ticket": 987656,
      "symbol": "GBPUSD",
      "type": 0,
      "volume": 0.25,
      "open_price": 1.26500,
      "profit": 85.00,
      "magic": 12345
    }
  ]
}
```

**Note:** Returns up to 5 positions in the response. For more positions, use WebSocket position updates.

---

### 3.8 Get Total P&L

**Endpoint:** `GET /get_pnl` or `GET /pnl`

**Parameters:**
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/get_pnl?secret=shri_secret_123
```

**Response:**
```json
{
  "status": "ok",
  "msg": "PNL: 1250.75",
  "value": 1250.75
}
```

---

### 3.8 Get Account Info

**Endpoint:** `GET /account_info` or `GET /account`

**Parameters:**
- `secret` (required): API secret

**Request Example:**
```
GET http://localhost:8080/account_info?secret=shri_secret_123
```

**Response:**
```json
{
  "status": "ok",
  "msg": "Bal: 10000.00 Eq: 11250.75",
  "value": 10000.00,
  "data": {
    "balance": 10000.00,
    "equity": 11250.75
  }
}
```

---

## 4. WebSocket API

### 4.1 Connection

**URL:** `ws://127.0.0.1:8081`

**Protocol:** Binary WebSocket (see `Binary_Protocol_Spec.md` for details)

**Connection Example (Python):**
```python
import websocket

ws = websocket.WebSocketApp(
    "ws://127.0.0.1:8081",
    on_message=on_message,
    on_error=on_error,
    on_close=on_close
)
ws.run_forever()
```

---

### 4.2 Message Types

#### Type 1: Price Tick (32 bytes, binary)
```
Byte 0: 0x01 (Type identifier)
Bytes 1-7: Symbol (7 chars, zero-padded)
Bytes 8-15: Bid price (double)
Bytes 16-23: Ask price (double)
Bytes 24-31: Timestamp (long long, milliseconds)
```

**Example (Parsed):**
```json
{
  "type": "TICK",
  "symbol": "BTCUSDm",
  "bid": 95234.50,
  "ask": 95236.50,
  "timestamp": 1737122340000
}
```

---

#### Type 2: Stream Message (Variable length, binary)
```
Byte 0: 0x02 (Type identifier)
Bytes 1-2: Message length (unsigned short)
Bytes 3+: UTF-8 text message
```

**Stream Message Formats:**

**1. Execution Report (Order Fill):**
```
EXEC|request_id|status|ticket|symbol|side|volume|price|magic|timestamp
```

**Example:**
```
EXEC|1737122340123|FILLED|987654|BTCUSDm|BUY|0.01|95234.50|12345|1737122340
```

**Parsed:**
```json
{
  "type": "EXECUTION_REPORT",
  "request_id": 1737122340123,
  "status": "FILLED",
  "ticket": 987654,
  "symbol": "BTCUSDm",
  "side": "BUY",
  "volume": 0.01,
  "entry_price": 95234.50,
  "magic": 12345,
  "timestamp": 1737122340
}
```

---

**2. Close Report:**
```
CLOSE|request_id|status|ticket|symbol|exit_price|profit|timestamp
```

**Example:**
```
CLOSE|1737122340789|CLOSED|987654|BTCUSDm|95450.75|216.25|1737122400
```

**Parsed:**
```json
{
  "type": "CLOSE_REPORT",
  "request_id": 1737122340789,
  "status": "CLOSED",
  "ticket": 987654,
  "symbol": "BTCUSDm",
  "exit_price": 95450.75,
  "profit": 216.25,
  "timestamp": 1737122400
}
```

---

**3. Position Update:**
```
POS:ticket,symbol,type,volume,open_price,profit
```

**Example:**
```
POS:987654,BTCUSDm,0,0.01,95234.50,216.25
```

**Parsed:**
```json
{
  "type": "POSITION",
  "ticket": 987654,
  "symbol": "BTCUSDm",
  "position_type": 0,  // 0=BUY, 1=SELL
  "volume": 0.01,
  "open_price": 95234.50,
  "profit": 216.25
}
```

---

## 5. HFT Workflow Example

### Complete Order Flow

**Step 1: Client Places Order**
```python
import requests
import websocket
import json

# Track request IDs
pending_orders = {}

# Place order
response = requests.get(
    "http://localhost:8080/buy",
    params={
        "symbol": "BTCUSDm",
        "lots": 0.01,
        "magic": 12345,
        "secret": "shri_secret_123"
    }
)

data = response.json()
request_id = data["request_id"]
pending_orders[request_id] = {"status": "PENDING", "timestamp": time.time()}

print(f"Order accepted! Request ID: {request_id}")
# Response time: <1ms
```

**Step 2: WebSocket Receives Execution Report**
```python
def on_message(ws, message):
    # Parse binary WebSocket message
    if message[0] == 0x02:  # Stream message
        length = struct.unpack('<H', message[1:3])[0]
        text = message[3:3+length].decode('utf-8')
        
        if text.startswith("EXEC|"):
            parts = text.split('|')
            request_id = int(parts[1])
            
            if request_id in pending_orders:
                pending_orders[request_id] = {
                    "status": parts[2],  # FILLED
                    "ticket": int(parts[3]),
                    "symbol": parts[4],
                    "side": parts[5],
                    "volume": float(parts[6]),
                    "entry_price": float(parts[7]),
                    "magic": int(parts[8]),
                    "timestamp": int(parts[9])
                }
                print(f"Order {request_id} filled at {parts[7]}")

ws = websocket.WebSocketApp("ws://127.0.0.1:8081", on_message=on_message)
ws.run_forever()
```

**Total Latency:**
- HTTP Response: <1ms
- Execution Confirmation: 50-100ms (via WebSocket)

---

## 6. Error Handling

### HTTP Errors

**Authentication Failure:**
```json
{
  "status": "error",
  "msg": "Unauthorized"
}
```

**Invalid Parameters:**
```json
{
  "status": "error",
  "msg": "Invalid symbol"
}
```

**MT5 Execution Errors:**
- Execution reports will show error status via WebSocket
- Check `status` field in execution report

---

## 7. Performance Characteristics

- **HTTP Response Time**: <1ms (instant acknowledgment)
- **Order Execution**: 50-100ms (MT5 processing time)
- **WebSocket Latency**: <1ms (tick streaming)
- **Concurrent Orders**: Up to 20,000 simultaneous requests
- **Thread Pool**: 512 worker threads
- **WebSocket**: Thread-per-client architecture (isolated, no blocking)

---

## 8. Best Practices

1. **Always listen to WebSocket** for execution confirmations
2. **Match request_id** from HTTP response to WebSocket reports
3. **Handle async nature**: Don't block waiting for fills
4. **Use magic numbers** for order tracking across sessions
5. **Monitor WebSocket connection**: Reconnect on disconnect
6. **Parse binary protocol correctly**: See `Binary_Protocol_Spec.md`

---

## 9. Support & Resources

- **Binary Protocol**: See `Binary_Protocol_Spec.md`
- **WebSocket Usage**: See `WebSocket_Protocol_Usage.md`
- **Rebuild Instructions**: See `rebuild_instructions.md`
- **Architecture**: Dual-EA system (OrderEA + DataEA) for true parallelism
