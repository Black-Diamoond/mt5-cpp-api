# MT5 C++ Bridge API Documentation

This documentation covers the usage of the C++ Trading Bridge for MetaTrader 5 (MT5). The bridge provides a high-performance HTTP API for execution and a TCP socket for live price streaming.

---

## 1. Setup & Connection Guide

### Step 1: Build the Bridge
Run `build.bat` to compile the C++ source.
```powershell
.\build.bat
```

### Step 2: Start the C++ Bridge
Run the compiled executable.
```powershell
.\bin\trading_bridge.exe
```
*   **HTTP Server Port**: `8080` (Commands)
*   **TCP Server Port**: `8081` (Price Stream)

### Step 3: Run the MT5 EA
1.  Compile `CppBridgeEA.mq5` in MT5.
2.  Attach the EA to a chart.
3.  Enable **Algo Trading**.

---

## 2. Global API Standards

*   **Base URL**: `http://127.0.0.1:8080`
*   **Authentication**: All requests **MUST** include `X-API-Secret` header or `secret` query parameter.
*   **Default Secret**: `shri_secret_123`

### Common Response Format
```json
// Success
{
  "status": "ok",
  "msg": "Executed: [TicketID] or [Message]",
  "value": 12345678,     // Ticket ID (if applicable)
  "data": { ... }        // Data object (if applicable)
}

// Error
{
  "status": "error",
  "msg": "Detailed error message (e.g. timeout, invalid_price, off_quotes)"
}
```

---

## 3. Order Execution Endpoints

### 3.1 Place Buy Order
Opens a market BUY order.

*   **Endpoint**: `GET /buy`
*   **Query Params**:
    *   `symbol`: Symbol name (e.g. `BTCUSDm`, `EURUSD`)
    *   `lots`: Volume (e.g. `0.01`, `1.0`)
    *   `secret`: API Secret

**Request Example**:
`http://localhost:8080/buy?symbol=BTCUSDm&lots=0.01&secret=shri_secret_123`

**Success Response**:
```json
{
    "status": "ok",
    "msg": "Executed: 3120345720",
    "value": 3120345720
}
```

**Error Response**:
```json
{
    "status": "error",
    "msg": "Market closed" // or "Not enough money"
}
```

### 3.2 Place Sell Order
Opens a market SELL order.

*   **Endpoint**: `GET /sell`
*   **Query Params**:
    *   `symbol`: Symbol name
    *   `lots`: Volume
    *   `secret`: API Secret

**Request Example**:
`http://localhost:8080/sell?symbol=EURUSD&lots=0.5&secret=shri_secret_123`

**Success Response**:
```json
{
    "status": "ok",
    "msg": "Executed: 3120345721",
    "value": 3120345721
}
```

### 3.3 Close Specific Ticket
Closes a single specific position by its Ticket ID.

*   **Endpoint**: `GET /close`
*   **Query Params**:
    *   `ticket`: Ticket ID (long integer)
    *   `secret`: API Secret

**Request Example**:
`http://localhost:8080/close?ticket=3120345721&secret=shri_secret_123`

**Success Response**:
```json
{
    "status": "ok",
    "msg": "Closed Ticket: 3120345721"
}
```

### 3.4 Close All Positions
Closes ALL positions for a specific symbol or ALL symbols.

*   **Endpoint**: `GET /close_all`
*   **Query Params**:
    *   `symbol`: Symbol name or `ALL` to close everything.
    *   `secret`: API Secret

**Request Example** (Close BTCUSDm only):
`http://localhost:8080/close_all?symbol=BTCUSDm&secret=shri_secret_123`

**Request Example** (Close EVERYTHING):
`http://localhost:8080/close_all?symbol=ALL&secret=shri_secret_123`

**Success Response**:
```json
{
    "status": "ok",
    "msg": "Closed All for BTCUSDm"
}
```

---

## 4. Information Endpoints

### 4.1 Get Symbol Info (Price)
Get real-time Bid/Ask and spread for a symbol.

*   **Endpoint**: `GET /symbol_info`
*   **Query Params**: `symbol`, `secret`

**Request**:
`http://localhost:8080/symbol_info?symbol=BTCUSDm&secret=shri_secret_123`

**Response**:
```json
{
    "status": "ok",
    "data": {
        "bid": 96450.50,
        "ask": 96452.10,
        "spread": 160,
        "digits": 2,
        "point": 0.01,
        "min_lot": 0.01,
        "max_lot": 100.0,
        "step_lot": 0.01,
        "contract_size": 1.0,
        "swap_long": -10.5,
        "swap_short": 5.2,
        "stops_level": 0,
        "description": "Bitcoin vs US Dollar",
        "currency_base": "BTC",
        "currency_profit": "USD"
    }
}
```

### 4.2 List Open Positions
Get a list of all currently open positions.

*   **Endpoint**: `GET /positions`
*   **Query Params**: `secret`

**Request**:
`http://localhost:8080/positions?secret=shri_secret_123`

**Response**:
```json
{
    "status": "ok",
    "positions": [
        {
            "ticket": 3120345720, // Unique Ticket ID
            "symbol": "BTCUSDm",  // Trading Symbol
            "type": "BUY",        // "BUY" or "SELL"
            "volume": 0.01,       // Lot Size
            "price": 96450.00,    // Open Price
            "profit": 5.20        // Floating P/L (Profit/Loss)
        },
        { ... }
    ]
}
```

### 4.3 Get Account P&L
Get just the essential P&L numbers.

*   **Endpoint**: `GET /pnl`
*   **Query Params**: `secret`

**Request**:
`http://localhost:8080/pnl?secret=shri_secret_123`

**Response**:
```json
{
    "status": "ok",
    "data": {
        "profit": 125.50,   // Floating P/L
        "equity": 10125.50, // Balance + Floating P/L
        "balance": 10000.00 // Closed Balance
    }
}
```

### 4.4 Get Account Details
Get full account information including margin and leverage.

*   **Endpoint**: `GET /account`
*   **Query Params**: `secret`

**Request**:
`http://localhost:8080/account?secret=shri_secret_123`

**Response**:
```json
{
    "status": "ok",
    "account": {
        "balance": 10000.00,
        "equity": 10125.50,
        "profit": 125.50,
        "margin": 250.00,
        "free_margin": 9875.50,
        "leverage": 500,
        "currency": "USD",
        "name": "Shri Trader",
        "broker": "MetaQuotes-Demo"
    }
}
```

### 4.5 System Status
Check if the API is online and the secret key is valid.

*   **Endpoint**: `GET /api_status`
*   **Query Params**: `secret`

**Request**:
`http://localhost:8080/api_status?secret=shri_secret_123`

**Response (Online)**:
```json
{
    "status": "ok",
    "msg": "Bridge is Online",
    "version": "1.0",
    "mode": "Stable"
}
```

**Response (Wrong Secret)**:
```json
{
    "status": "error",
    "msg": "Unauthorized: Invalid API Secret"
}
```

---

## 5. TCP Streaming Protocol
Connect to generic TCP client (e.g. Python `socket`, Node.js `net`, Putty).

*   **Port**: `8081`
*   **Protocol**: Plain Text, Newline Delimited (`\n`)
*   **Buffer**: `TCP_NODELAY` enabled (Low Latency)

### 5.1 Message Types

#### A. Price Ticks (High Frequency)
Updates whenever a symbol's price changes.
*   **Format**: `PRICE:SYMBOL,BID,ASK`
*   **Example**: `PRICE:BTCUSDm,96450.50,96452.10`

#### B. Live Positions (Push Updates)
Updates whenever a trade is opened, modified, closed, **OR every 250ms** (for live P&L).
*   **Format**: `POS:TICKET,SYMBOL,TYPE,VOLUME,OPEN_PRICE,PROFIT`
*   **Fields**:
    1.  `TICKET`: Unique Ticket ID (e.g. 123456)
    2.  `SYMBOL`: Symbol Name (e.g. EURUSD)
    3.  `TYPE`: 0 = Buy, 1 = Sell
    4.  `VOLUME`: Lot Size (e.g. 0.01)
    5.  `OPEN_PRICE`: Price the trade opened at
    6.  `PROFIT`: Current Floating P/L
*   **Example**: `POS:3120379925,BTCUSDm,0,0.01,90823.12,5.20`

### 5.2 Python Example (`live_stream_positions.py`)
```python
import socket

def monitor_stream():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.connect(('127.0.0.1', 8081))
    
    buffer = ""
    while True:
        data = s.recv(4096).decode(errors='ignore')
        if not data: break
        buffer += data
        
        while '\n' in buffer:
            line, buffer = buffer.split('\n', 1)
            if line.startswith("POS:"):
                print(f"🔔 Update: {line}")
```
