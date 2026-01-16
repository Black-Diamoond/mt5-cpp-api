# ⚡ Ultra-Fast WebSocket API Documentation

This system uses **Raw WebSockets** for maximum speed (0-1ms latency).
It replaces the old TCP protocol, allowing connectivity from **Browsers**, **Node.js**, **Python**, **C#**, etc.

## 🔌 Connection Details
- **Protocol**: `ws://`
- **Host**: `127.0.0.1` (localhost)
- **Port**: `8081`
- **URL**: `ws://127.0.0.1:8081`

---

## 📊 Data Format (Turbo Binary)
The server now sends **Binary Frames** (Opcode: `0x02`) for maximum speed.
Data is packed into **32-Byte Chunks**.

### 1. Tick Structure (32 Bytes)
| Offset | Type | Description |
|---|---|---|
| 0 | uint8 | Msg Type (`1` = Tick) |
| 1 | char[7] | Symbol (e.g. "EURUSD") |
| 8 | double | Bid Price |
| 16 | double | Ask Price |
| 24 | int64 | Origin Timestamp (ms) |

### 2. Stream Message (Variable)
| Offset | Type | Description |
|---|---|---|
| 0 | uint8 | Msg Type (`2` = Stream) |
| 1 | uint16 | Length of Message |
| 3 | char[] | Message Content |

---

## ⚡ HFT Client Strategy (Extreme Speed)

Since you need **Every Single Tick** processed in Real-Time (0ms), follow this HFT Pattern:

### 1. Process Everything (No Throttling)
- **Do NOT** use timers or sleeps.
- As soon as a tick arrives -> **Execute Order Logic Immediately**.
- **Every Millisecond Matters**: If you get 1000 ticks in 1 second, process all 1000. Do not skip any.

### 2. High Performance Loop
- Keep your WebSocket Thread purely for reading + pushing to a high-speed queue/buffer.
- Have a dedicated **Algo Thread** that pulls from this queue and executes logic instantly.
- For UI: If you want to show it, just update the label directly. It might flicker (human eye limit), but the **Algo will see it instantly**.

### 3. Binary Parsing
- Text parsing is slow. Using the **Binary Protocol** (Struct) saves ~0.5ms per tick.
- This cumulative saving is huge for HFT.

---

### 1. Python (Binary Parsing)
```python
import struct

# In on_message:
# If opcode is binary (2), parse 32-byte chunks
offset = 0
while offset < len(payload):
    msg_type = payload[offset]
    if msg_type == 1: # TICK
        chunk = payload[offset+1 : offset+32]
        # Unpack: 7s (Symbol), d (Bid), d (Ask), q (Time)
        data = struct.unpack('<7sddq', chunk)
        
        symbol = data[0].decode().strip('\x00')
        bid = data[1]
        ask = data[2]
        print(f"{symbol}: {bid} / {ask}")
        offset += 32
```

### 2. JavaScript (Browser)
```javascript
ws.binaryType = "arraybuffer";
ws.onmessage = (event) => {
    const view = new DataView(event.data);
    let offset = 0;
    
    while(offset < view.byteLength) {
        const type = view.getUint8(offset);
        if(type === 1) { // TICK
            // Symbol (7 bytes) -> Need TextDecoder
            const symBytes = new Uint8Array(event.data, offset+1, 7);
            const sym = new TextDecoder().decode(symBytes).replace(/\0/g, '');
            
            const bid = view.getFloat64(offset+8, true); // Little Endian
            const ask = view.getFloat64(offset+16, true);
            
            console.log(sym, bid, ask);
            offset += 32;
        }
    }
};
```

---

## ❓ FAQ
**Q: I see negative latency (e.g., -50ms)?**  
A: Your PC clock is behind the Broker's Server clock. Latency is relative. Use `Capture Time - Previous Capture Time` to measure jitter, or auto-calibrate the offset.

**Q: Connection Failed?**  
A: Ensure `trading_bridge.exe` is running in the background.

**Q: Can I send orders?**  
A: Yes, via HTTP (Port 8080).
- Buy: `http://127.0.0.1:8080/buy?symbol=EURUSDm&lots=0.1`
- Close All: `http://127.0.0.1:8080/close_all`

## 🛠️ Testing with Postman
1. Open **Postman**.
2. Click **New** > **WebSocket Request**.
3. In the URL bar, enter: `ws://127.0.0.1:8081`
4. Click **Connect**.
5. You will see the live price stream appearing in the **Messages** pane instantly! 🚀
