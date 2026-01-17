import socket
import json
import time
import threading
import http.client
import struct

# Configuration
WS_HOST = '127.0.0.1'
WS_PORT = 8081
API_HOST = '127.0.0.1'
API_PORT = 8080
SYMBOL = "EURUSD"

def test_websocket():
    print(f"[WS] Connecting to {WS_HOST}:{WS_PORT}...")
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.settimeout(5)
        s.connect((WS_HOST, WS_PORT))
        
        # Send Handshake (Raw)
        handshake = (
            "GET / HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
            "Sec-WebSocket-Version: 13\r\n"
            "\r\n"
        )
        s.send(handshake.encode())
        resp = s.recv(1024)
        if b"101 Switching Protocols" in resp:
            print("[WS] Handshake Success!")
        else:
            print("[WS] Handshake Failed:", resp)
            return

        # Listen for binary ticks (32 bytes)
        print("[WS] Listening for Data (max 5 seconds)...")
        start = time.time()
        ticks_received = 0
        while time.time() - start < 5:
            try:
                data = s.recv(1024)
                if not data: break
                # Crude check for tick packet size (multiple of 32)
                if len(data) >= 32:
                    ticks_received += 1
                    # Decode first tick to verify
                    if ticks_received == 1:
                       # Simple binary dump check
                       print(f"[WS] First Packet Received ({len(data)} bytes). Binary Data Flowing.")
            except socket.timeout:
                break
        
        print(f"[WS] Total Chunks Received in 5s: {ticks_received}")
        if ticks_received > 0:
            print("[WS] ✅ DATA STREAMING WORKING")
        else:
            print("[WS] ❌ NO DATA RECEIVED (Check DataEA)")
            
        s.close()
    except Exception as e:
        print(f"[WS] Error: {e}")

def test_http_api():
    print(f"\n[HTTP] Testing API connection to {API_HOST}:{API_PORT}...")
    try:
        conn = http.client.HTTPConnection(API_HOST, API_PORT, timeout=2)
        
        # 1. API Status
        conn.request("GET", "/api_status")
        res = conn.getresponse()
        data = res.read().decode()
        print(f"[HTTP] Status Endpoint: {res.status} | Response: {data}")
        if res.status == 200:
            print("[HTTP] ✅ SERVER IS ONLINE")
        else:
            print("[HTTP] ❌ SERVER ERROR")

        # 2. Order Placement (Dry Run with Magic)
        print("[HTTP] Sending Test Order (Buy 0.01)...")
        conn.request("GET", f"/buy?symbol={SYMBOL}&lots=0.01&magic=999999")
        res = conn.getresponse()
        data = res.read().decode()
        print(f"[HTTP] Order Response: {data}")
        
        if "Async Placed" in data or "ok" in data:
            print("[HTTP] ✅ ORDER PLACEMENT WORKING (OrderEA Active)")
        elif "Wait Queue" in data:
            print("[HTTP] ⚠️ SERVER BUSY (But Connected)")
        else:
             print("[HTTP] ❌ ORDER FAILED (Check OrderEA)")

        conn.close()
    except Exception as e:
        print(f"[HTTP] Connection Failed: {e}")

if __name__ == "__main__":
    print("=== STARTING SYSTEM VERIFICATION (Dual EA) ===")
    
    # Run tests
    test_websocket()
    test_http_api()
    
    print("\n=== VERIFICATION COMPLETE ===")
