# 🚀 Binary Protocol Specification (Turbo Mode)

To achieve microsecond-level latency, we are switching from JSON/Text to **Little-Endian Binary**.

## 1. Tick Packet (Fixed Size: 32 Bytes)
Each tick is sent as a specialized binary struct.

| Offset | Field | Type | Size | Description |
|---|---|---|---|---|
| 0 | Message Type | uint8 | 1 | `0x01` = Tick |
| 1 | Symbol | char[7] | 7 | Null-padded Symbol (e.g. "EURUSD") |
| 8 | Bid | double | 8 | Bid Price |
| 16 | Ask | double | 8 | Ask Price |
| 24 | Timestamp | int64 | 8 | Origin MT5 Time (ms) |

**Total:** 32 Bytes per Tick.

## 2. Parsing Example (Python)
```python
import struct
# fmt: 'B 7s d d q' (Byte, 7-char-string, double, double, long long)

data = socket.recv(32)
msg_type = data[0]
if msg_type == 1:
    unpacked = struct.unpack('<B7sddq', data)
    symbol = unpacked[1].decode('utf-8').strip('\x00')
    bid = unpacked[2]
    ask = unpacked[3]
    time_msc = unpacked[4]
```

## 3. Streaming Logic
- The WebSocket Opcode will be **0x02** (Binary Frame) instead of 0x01 (Text).
- Multiple simple ticks can be packed into one WebSocket Frame.
- Clients must simply read chunks of 32 bytes from the playload.

## 4. Why Dual-EA Architecture?
By running `DataEA` on a separate chart:
- This binary stream operates at **100% CPU Priority**.
- Order placement (on `OrderEA`) **CANNOT** interrupt this stream.
- Ensures smooth, jitter-free 32-byte packet flow even during heavy trading.
