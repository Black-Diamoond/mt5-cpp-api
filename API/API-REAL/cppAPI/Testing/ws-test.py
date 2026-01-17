import socket
import struct
import threading
import time
import base64
import random
import sys
import requests

# CONFIG
HOST = '127.0.0.1'
WS_PORT = 8081
HTTP_PORT = 8080
SECRET = 'shri_secret_123'
TARGET_SYMBOLS = ["EURUSDm", "GBPUSDm", "EURGBPm", "BTCUSDm"]

print("=========================================")
print("  FULL INTEGRATION TEST (HTTP + WS)     ")
print("=========================================")

class MT5TestClient:
    def __init__(self):
        self.ws_sock = None
        self.connected = False
        self.time_offset = None
        self.orders = {}  # {request_id: order_info}
        
    def place_order(self, symbol, lots, side="buy"):
        """Place order via HTTP"""
        url = f"http://{HOST}:{HTTP_PORT}/{side}"
        params = {
            "symbol": symbol,
            "lots": lots,
            "secret": SECRET
        }
        
        try:
            response = requests.get(url, params=params, timeout=5)
            data = response.json()
            
            if "request_id" in data:
                request_id = data["request_id"]
                self.orders[request_id] = {
                    "symbol": symbol,
                    "lots": lots,
                    "side": side.upper(),
                    "status": "PENDING",
                    "time": time.time()
                }
                print(f"\n✅ {side.upper()} Order Placed:")
                print(f"   Symbol: {symbol}")
                print(f"   Lots: {lots}")
                print(f"   Request ID: {request_id}")
                return request_id
            else:
                print(f"❌ Order failed: {data}")
                return None
        except Exception as e:
            print(f"❌ HTTP Error: {e}")
            return None
    
    def close_position(self, ticket):
        """Close position via HTTP"""
        url = f"http://{HOST}:{HTTP_PORT}/close_ticket"
        params = {
            "ticket": ticket,
            "secret": SECRET
        }
        
        try:
            response = requests.get(url, params=params, timeout=5)
            data = response.json()
            print(f"\n🔴 Close Request Sent:")
            print(f"   Ticket: {ticket}")
            print(f"   Request ID: {data.get('request_id', 'N/A')}")
            return data.get("request_id")
        except Exception as e:
            print(f"❌ Close Error: {e}")
            return None

    def ws_connect(self):
        print(f"\nConnecting to WebSocket {HOST}:{WS_PORT}...")
        try:
            self.ws_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.ws_sock.connect((HOST, WS_PORT))
        except:
            print("❌ Connection Refused. Is trading_bridge.exe running?")
            return False
        
        # WebSocket Handshake
        key = base64.b64encode(random.randbytes(16)).decode('utf-8')
        request = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {HOST}:{WS_PORT}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n"
            f"\r\n"
        )
        self.ws_sock.send(request.encode())
        
        response = self.ws_sock.recv(4096)
        if b"101 Switching Protocols" in response:
            print("✅ WebSocket Connected!\n")
            self.connected = True
            return True
        else:
            print("❌ Handshake Failed")
            return False

    def ws_listen(self):
        while self.connected:
            try:
                # Read WebSocket Frame
                header = self.ws_sock.recv(2)
                if not header: break
                
                b1, b2 = header
                opcode = b1 & 0x0F
                payload_len = b2 & 0x7F
                
                if payload_len == 126:
                    payload_len = struct.unpack(">H", self.ws_sock.recv(2))[0]
                elif payload_len == 127:
                    payload_len = struct.unpack(">Q", self.ws_sock.recv(8))[0]
                
                payload = b""
                remaining = payload_len
                while remaining > 0:
                    chunk = self.ws_sock.recv(min(4096, remaining))
                    if not chunk: break
                    payload += chunk
                    remaining -= len(chunk)
                
                if opcode == 2:  # Binary
                    self.parse_binary(payload)
                elif opcode == 8:  # Close
                    self.connected = False
                    break
                    
            except Exception as e:
                print(f"❌ WebSocket Error: {e}")
                self.connected = False
                break

    def parse_binary(self, payload):
        offset = 0
        total = len(payload)
        
        while offset < total:
            msg_type = payload[offset]
            
            if msg_type == 1:  # Price Tick
                if offset + 32 > total: break
                chunk = payload[offset+1 : offset+32]
                unpacked = struct.unpack('<7sddq', chunk)
                
                sym = unpacked[0].decode('utf-8', errors='ignore').strip('\x00')
                bid = unpacked[1]
                ask = unpacked[2]
                
                offset += 32
                
                # Only print target symbols
                if sym in TARGET_SYMBOLS:
                    print(f"📊 [{sym}] Bid: {bid:.5f} | Ask: {ask:.5f}")
                
            elif msg_type == 2:  # Stream Message
                if offset + 3 > total: break
                msg_len = struct.unpack('<H', payload[offset+1:offset+3])[0]
                
                if offset + 3 + msg_len > total: break
                
                msg_content = payload[offset+3 : offset+3+msg_len].decode('utf-8')
                self.parse_stream_message(msg_content)
                
                offset += (3 + msg_len)
            else:
                break

    def parse_stream_message(self, text):
        """Parse EXEC, CLOSE, POS messages"""
        parts = text.split('|')
        
        # EXEC Report
        if parts[0] == "EXEC" and len(parts) >= 10:
            request_id = int(parts[1])
            status = parts[2]
            ticket = int(parts[3])
            symbol = parts[4]
            side = parts[5]
            volume = float(parts[6])
            entry_price = float(parts[7])
            magic = int(parts[8])
            timestamp = int(parts[9])
            
            print(f"\n🎯 EXECUTION REPORT:")
            print(f"   Request ID: {request_id}")
            print(f"   Status: {status}")
            print(f"   Ticket: {ticket}")
            print(f"   Symbol: {symbol}")
            print(f"   Side: {side}")
            print(f"   Volume: {volume}")
            print(f"   Entry Price: {entry_price}")
            print(f"   Magic: {magic}")
            
            if request_id in self.orders:
                self.orders[request_id]["ticket"] = ticket
                self.orders[request_id]["entry_price"] = entry_price
                self.orders[request_id]["status"] = "FILLED"
        
        # CLOSE Report
        elif parts[0] == "CLOSE" and len(parts) >= 8:
            request_id = int(parts[1])
            status = parts[2]
            ticket = int(parts[3])
            symbol = parts[4]
            exit_price = float(parts[5])
            profit = float(parts[6])
            timestamp = int(parts[7])
            
            print(f"\n🔴 CLOSE REPORT:")
            print(f"   Request ID: {request_id}")
            print(f"   Ticket: {ticket}")
            print(f"   Symbol: {symbol}")
            print(f"   Exit Price: {exit_price}")
            print(f"   Profit: {profit}")
        
        # Position Update (suppress to reduce spam)
        elif text.startswith("POS:"):
            pass  # Silently ignore position updates

def run_test():
    client = MT5TestClient()
    
    # Connect WebSocket
    if not client.ws_connect():
        return
    
    # Start WebSocket listener in background
    ws_thread = threading.Thread(target=client.ws_listen, daemon=True)
    ws_thread.start()
    
    print("=" * 50)
    print("WebSocket listening in background...")
    print("Starting order test in 3 seconds...")
    print("=" * 50)
    time.sleep(3)
    
    # Test 1: Place BUY order
    print("\n" + "=" * 50)
    print("TEST 1: Placing BUY Order")
    print("=" * 50)
    req_id = client.place_order("BTCUSDm", 0.01, "buy")
    
    if req_id:
        print("\nWaiting for EXEC report (5 seconds)...")
        time.sleep(5)
        
        # Check if order filled
        if req_id in client.orders and client.orders[req_id]["status"] == "FILLED":
            ticket = client.orders[req_id]["ticket"]
            print(f"\n✅ Order filled successfully! Ticket: {ticket}")
            
            # Test 2: Close position
            print("\n" + "=" * 50)
            print("TEST 2: Closing Position")
            print("=" * 50)
            time.sleep(2)
            client.close_position(ticket)
            
            print("\nWaiting for CLOSE report (5 seconds)...")
            time.sleep(5)
        else:
            print("\n⚠️ Order not filled yet or EXEC report not received")
    
    print("\n" + "=" * 50)
    print("Test complete! Continuing to listen for messages...")
    print("Press Ctrl+C to exit")
    print("=" * 50)
    
    # Keep listening
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        print("\n\nExiting...")

if __name__ == "__main__":
    run_test()
