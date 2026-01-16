import socket
import struct
import threading
import time
import base64
import random
import sys

# CONFIG
HOST = '127.0.0.1'
PORT = 8081
TARGET_SYMBOLS = ["EURUSDm", "GBPUSDm", "EURGBPm"]

print("=========================================")
print("  TURBO BINARY MODE (ZERO LATENCY)       ")
print("=========================================")

class WebSocketClient:
    def __init__(self, url):
        self.sock = None
        self.url = url
        self.connected = False
        self.lock = threading.Lock()
        self.time_offset = None

    def connect(self):
        print(f"Connecting to {HOST}:{PORT}...")
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.connect((HOST, PORT))
        except:
            print("Connection Refused. Is trading_bridge.exe running?")
            return False
        
        # Handshake
        key = base64.b64encode(random.randbytes(16)).decode('utf-8')
        request = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {HOST}:{PORT}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n"
            f"\r\n"
        )
        self.sock.send(request.encode())
        
        response = self.sock.recv(4096)
        if b"101 Switching Protocols" in response:
            print("WebSocket Handshake Successful! 🚀")
            self.connected = True
            return True
        else:
            print("Handshake Failed")
            return False

    def listen(self):
        while self.connected:
            try:
                # Read Frame Header
                header = self.sock.recv(2)
                if not header: break
                
                b1, b2 = header
                fin = b1 & 0x80
                opcode = b1 & 0x0F
                payload_len = b2 & 0x7F
                
                if payload_len == 126:
                    payload_len = struct.unpack(">H", self.sock.recv(2))[0]
                elif payload_len == 127:
                    payload_len = struct.unpack(">Q", self.sock.recv(8))[0]
                
                payload = b""
                remaining = payload_len
                while remaining > 0:
                    chunk = self.sock.recv(min(4096, remaining))
                    if not chunk: break
                    payload += chunk
                    remaining -= len(chunk)
                
                if opcode == 2: # Binary (Turbo Mode)
                     # We expect chunks of 32 bytes or Variable Length Type 2
                     offset = 0
                     total = len(payload)
                     
                     while offset < total:
                         msg_type = payload[offset]
                         
                         if msg_type == 1: # TICK (32 Bytes total)
                             if offset + 32 > total: break
                             
                             # unpack('<B7sddq') -> 1 + 7 + 8 + 8 + 8 = 32
                             # But we read type already, so unpack 31 bytes
                             chunk = payload[offset+1 : offset+32]
                             unpacked = struct.unpack('<7sddq', chunk)
                             
                             sym = unpacked[0].decode('utf-8', errors='ignore').strip('\x00')
                             bid = unpacked[1]
                             ask = unpacked[2]
                             origin_time = unpacked[3]
                             
                             offset += 32
                             
                             # --- DISPLAY LOGIC ---
                             if sym in TARGET_SYMBOLS:
                                 now = int(time.time() * 1000)
                                 raw_diff = now - origin_time
                                 
                                 if self.time_offset is None:
                                     self.time_offset = raw_diff
                                     print(f"[System] Calibrating Base Offset: {self.time_offset}ms")
                                 if raw_diff < self.time_offset:
                                     self.time_offset = raw_diff
                                 
                                 latency = raw_diff - self.time_offset
                                 if latency < 0: latency = 0
                                 
                                 color = "\033[92m" if latency < 10 else "\033[93m" if latency < 50 else "\033[91m"
                                 reset = "\033[0m"
                                 print(f"[{sym}] {bid:.5f} / {ask:.5f} | {color}⚡ Latency: {latency} ms{reset}")
                             
                         elif msg_type == 2: # STREAM TEXT
                             if offset + 3 > total: break
                             len_chunk = payload[offset+1 : offset+3]
                             msg_len = struct.unpack('<H', len_chunk)[0]
                             
                             if offset + 3 + msg_len > total: break
                             
                             msg_content = payload[offset+3 : offset+3+msg_len]
                             print(f"[STREAM] {msg_content.decode('utf-8')}")
                             
                             offset += (3 + msg_len)
                         else:
                             break

                elif opcode == 8: # Close
                    self.connected = False
                    break
                    
            except Exception as e:
                self.connected = False
                break

if __name__ == "__main__":
    ws = WebSocketClient(f"ws://{HOST}:{PORT}")
    while True:
        try:
            if ws.connect():
                ws.listen()
            time.sleep(1)
        except KeyboardInterrupt:
            break
        except:
            time.sleep(1)
