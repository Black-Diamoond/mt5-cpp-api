# WebSocket Protocol Usage Guide

Complete guide for connecting to and parsing the MT5 C++ Bridge WebSocket stream.

---

## 1. Connection

**WebSocket URL:** `ws://127.0.0.1:8081`

**Protocol:** Binary WebSocket (high-performance, low-latency)

**Connection Example (Python):**
```python
import websocket
import struct

def on_message(ws, message):
    parse_binary_message(message)

def on_error(ws, error):
    print(f"WebSocket Error: {error}")

def on_close(ws, close_status_code, close_msg):
    print("WebSocket Closed")

def on_open(ws):
    print("WebSocket Connected!")

ws = websocket.WebSocketApp(
    "ws://127.0.0.1:8081",
    on_message=on_message,
    on_error=on_error,
    on_close=on_close,
    on_open=on_open
)

ws.run_forever()
```

---

## 2. Message Types

The WebSocket sends **binary messages** with two types:

### Type 1: Price Tick (0x01)
### Type 2: Stream Message (0x02)

---

## 3. Type 1: Price Tick (32 bytes)

**Binary Structure:**
```
Byte 0:      0x01 (Type identifier)
Bytes 1-7:   Symbol (7 chars, zero-padded, ASCII)
Bytes 8-15:  Bid price (double, 8 bytes)
Bytes 16-23: Ask price (double, 8 bytes)
Bytes 24-31: Timestamp (long long, 8 bytes, milliseconds since epoch)
```

**Parsing Example (Python):**
```python
def parse_price_tick(data):
    if len(data) != 32:
        return None
    
    # Extract fields
    msg_type = data[0]
    symbol_bytes = data[1:8]
    bid = struct.unpack('<d', data[8:16])[0]
    ask = struct.unpack('<d', data[16:24])[0]
    timestamp = struct.unpack('<q', data[24:32])[0]
    
    # Decode symbol (remove null padding)
    symbol = symbol_bytes.decode('ascii').rstrip('\x00')
    
    return {
        "type": "TICK",
        "symbol": symbol,
        "bid": bid,
        "ask": ask,
        "timestamp": timestamp
    }

# Example output:
{
    "type": "TICK",
    "symbol": "BTCUSDm",
    "bid": 95234.50,
    "ask": 95236.50,
    "timestamp": 1737122340000
}
```

---

## 4. Type 2: Stream Message (Variable Length)

**Binary Structure:**
```
Byte 0:      0x02 (Type identifier)
Bytes 1-2:   Message length (unsigned short, 2 bytes)
Bytes 3+:    UTF-8 text message (variable length)
```

**Parsing Example (Python):**
```python
def parse_stream_message(data):
    if len(data) < 3:
        return None
    
    msg_type = data[0]
    msg_length = struct.unpack('<H', data[1:3])[0]
    text = data[3:3+msg_length].decode('utf-8')
    
    return parse_text_message(text)
```

---

## 5. Stream Message Formats

Stream messages contain **pipe-delimited text** for different event types:

### 5.1 Execution Report (Order Fill)

**Format:**
```
EXEC|request_id|status|ticket|symbol|side|volume|price|magic|timestamp
```

**Example:**
```
EXEC|1737122340123|FILLED|987654|BTCUSDm|BUY|0.01|95234.50|12345|1737122340
```

**Parsing:**
```python
def parse_execution_report(text):
    parts = text.split('|')
    if parts[0] != 'EXEC':
        return None
    
    return {
        "type": "EXECUTION_REPORT",
        "request_id": int(parts[1]),
        "status": parts[2],           # FILLED
        "ticket": int(parts[3]),
        "symbol": parts[4],
        "side": parts[5],              # BUY or SELL
        "volume": float(parts[6]),
        "entry_price": float(parts[7]),
        "magic": int(parts[8]),
        "timestamp": int(parts[9])
    }
```

**Output:**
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

### 5.2 Close Report

**Format:**
```
CLOSE|request_id|status|ticket|symbol|exit_price|profit|timestamp
```

**Example:**
```
CLOSE|1737122340789|CLOSED|987654|BTCUSDm|95450.75|216.25|1737122400
```

**Parsing:**
```python
def parse_close_report(text):
    parts = text.split('|')
    if parts[0] != 'CLOSE':
        return None
    
    return {
        "type": "CLOSE_REPORT",
        "request_id": int(parts[1]),
        "status": parts[2],           # CLOSED
        "ticket": int(parts[3]),
        "symbol": parts[4],
        "exit_price": float(parts[5]),
        "profit": float(parts[6]),
        "timestamp": int(parts[7])
    }
```

**Output:**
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

### 5.3 Position Update

**Format:**
```
POS:ticket,symbol,type,volume,open_price,profit
```

**Example:**
```
POS:987654,BTCUSDm,0,0.01,95234.50,216.25
```

**Parsing:**
```python
def parse_position_update(text):
    if not text.startswith('POS:'):
        return None
    
    parts = text[4:].split(',')
    
    return {
        "type": "POSITION",
        "ticket": int(parts[0]),
        "symbol": parts[1],
        "position_type": int(parts[2]),  # 0=BUY, 1=SELL
        "volume": float(parts[3]),
        "open_price": float(parts[4]),
        "profit": float(parts[5])
    }
```

**Output:**
```json
{
  "type": "POSITION",
  "ticket": 987654,
  "symbol": "BTCUSDm",
  "position_type": 0,
  "volume": 0.01,
  "open_price": 95234.50,
  "profit": 216.25
}
```

---

## 6. Complete Parser Implementation

**Full Python Example:**
```python
import websocket
import struct
import json

def parse_binary_message(data):
    """Parse incoming binary WebSocket message"""
    if len(data) == 0:
        return None
    
    msg_type = data[0]
    
    if msg_type == 0x01:
        # Price Tick (32 bytes)
        return parse_price_tick(data)
    
    elif msg_type == 0x02:
        # Stream Message (variable length)
        if len(data) < 3:
            return None
        
        msg_length = struct.unpack('<H', data[1:3])[0]
        text = data[3:3+msg_length].decode('utf-8')
        return parse_text_message(text)
    
    return None

def parse_text_message(text):
    """Parse text stream message"""
    if text.startswith('EXEC|'):
        return parse_execution_report(text)
    elif text.startswith('CLOSE|'):
        return parse_close_report(text)
    elif text.startswith('POS:'):
        return parse_position_update(text)
    else:
        return {"type": "UNKNOWN", "raw": text}

def parse_price_tick(data):
    """Parse Type 1: Price Tick"""
    if len(data) != 32:
        return None
    
    symbol_bytes = data[1:8]
    bid = struct.unpack('<d', data[8:16])[0]
    ask = struct.unpack('<d', data[16:24])[0]
    timestamp = struct.unpack('<q', data[24:32])[0]
    symbol = symbol_bytes.decode('ascii').rstrip('\x00')
    
    return {
        "type": "TICK",
        "symbol": symbol,
        "bid": bid,
        "ask": ask,
        "timestamp": timestamp
    }

def parse_execution_report(text):
    """Parse EXEC| message"""
    parts = text.split('|')
    return {
        "type": "EXECUTION_REPORT",
        "request_id": int(parts[1]),
        "status": parts[2],
        "ticket": int(parts[3]),
        "symbol": parts[4],
        "side": parts[5],
        "volume": float(parts[6]),
        "entry_price": float(parts[7]),
        "magic": int(parts[8]),
        "timestamp": int(parts[9])
    }

def parse_close_report(text):
    """Parse CLOSE| message"""
    parts = text.split('|')
    return {
        "type": "CLOSE_REPORT",
        "request_id": int(parts[1]),
        "status": parts[2],
        "ticket": int(parts[3]),
        "symbol": parts[4],
        "exit_price": float(parts[5]),
        "profit": float(parts[6]),
        "timestamp": int(parts[7])
    }

def parse_position_update(text):
    """Parse POS: message"""
    parts = text[4:].split(',')
    return {
        "type": "POSITION",
        "ticket": int(parts[0]),
        "symbol": parts[1],
        "position_type": int(parts[2]),
        "volume": float(parts[3]),
        "open_price": float(parts[4]),
        "profit": float(parts[5])
    }

# WebSocket handlers
def on_message(ws, message):
    parsed = parse_binary_message(message)
    if parsed:
        print(json.dumps(parsed, indent=2))

def on_error(ws, error):
    print(f"Error: {error}")

def on_close(ws, close_status_code, close_msg):
    print("Connection closed")

def on_open(ws):
    print("Connected to MT5 WebSocket!")

# Connect
ws = websocket.WebSocketApp(
    "ws://127.0.0.1:8081",
    on_message=on_message,
    on_error=on_error,
    on_close=on_close,
    on_open=on_open
)

ws.run_forever()
```

---

## 7. Usage Workflow

### Step 1: Place Order via HTTP
```python
import requests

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
print(f"Order sent! Request ID: {request_id}")
```

### Step 2: Listen for Execution Report on WebSocket
```python
# WebSocket will receive:
{
  "type": "EXECUTION_REPORT",
  "request_id": 1737122340123,  # Matches HTTP response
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

### Step 3: Monitor Position Updates
```python
# Continuous position updates:
{
  "type": "POSITION",
  "ticket": 987654,
  "symbol": "BTCUSDm",
  "position_type": 0,
  "volume": 0.01,
  "open_price": 95234.50,
  "profit": 216.25  # Real-time P&L
}
```

### Step 4: Close Position
```python
response = requests.get(
    "http://localhost:8080/close_ticket",
    params={
        "ticket": 987654,
        "secret": "shri_secret_123"
    }
)

close_request_id = response.json()["request_id"]
```

### Step 5: Receive Close Confirmation
```python
# WebSocket will receive:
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

## 8. Real-Time Price Streaming

**Continuous Tick Updates:**
```python
# Every tick update:
{
  "type": "TICK",
  "symbol": "BTCUSDm",
  "bid": 95234.50,
  "ask": 95236.50,
  "timestamp": 1737122340000
}

{
  "type": "TICK",
  "symbol": "BTCUSDm",
  "bid": 95235.00,
  "ask": 95237.00,
  "timestamp": 1737122340100
}
```

**Latency:** <1ms from MT5 tick to WebSocket delivery

---

## 9. Error Handling

**Reconnection Logic:**
```python
import time

def connect_with_retry():
    while True:
        try:
            ws = websocket.WebSocketApp(
                "ws://127.0.0.1:8081",
                on_message=on_message,
                on_error=on_error,
                on_close=on_close
            )
            ws.run_forever()
        except Exception as e:
            print(f"Connection failed: {e}")
            print("Retrying in 5 seconds...")
            time.sleep(5)

connect_with_retry()
```

---

## 10. Performance Tips

1. **Use binary parsing libraries** (struct, numpy) for speed
2. **Process messages asynchronously** (don't block on_message)
3. **Maintain local order book** for request_id matching
4. **Buffer position updates** to avoid processing duplicates
5. **Monitor WebSocket ping/pong** for connection health

---

## 11. Summary

**Data You Receive:**
- ✅ Real-time price ticks (all symbols)
- ✅ Order execution reports (with request_id matching)
- ✅ Position close confirmations (with P&L)
- ✅ Live position updates (real-time profit tracking)

**Latency:**
- Price ticks: <1ms
- Execution reports: 50-100ms (MT5 processing)
- Position updates: Real-time

**Protocol:** Binary WebSocket for maximum performance
