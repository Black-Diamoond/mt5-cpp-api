# Client Integration Guide

Complete guide for integrating with the MT5 C++ Bridge API using Python, Rust, or C++.

---

## Overview

This guide shows how to:
1. Connect to HTTP API for order execution
2. Connect to WebSocket for real-time data
3. Match entry and exit prices using ticket numbers
4. Handle execution reports and position updates

---

## Architecture

```
Client (Python/Rust/C++)
    ↓ HTTP
HTTP API (Port 8080) → OrderEA → MT5
    ↓ WebSocket
WebSocket (Port 8081) → DataEA → MT5
```

**Key Concept:** 
- **HTTP** = Send commands (instant acknowledgment)
- **WebSocket** = Receive data (execution reports, prices, positions)

---

## 1. Python Client Example

### Installation
```bash
pip install requests websocket-client
```

### Complete Implementation

```python
import requests
import websocket
import struct
import json
import threading
import time

class MT5Client:
    def __init__(self, http_url="http://localhost:8080", ws_url="ws://localhost:8081", secret="shri_secret_123"):
        self.http_url = http_url
        self.ws_url = ws_url
        self.secret = secret
        
        # Storage
        self.orders = {}  # {request_id: {ticket, entry_price, exit_price, profit, status}}
        self.positions = {}  # {ticket: {symbol, type, volume, open_price, profit}}
        
        # WebSocket
        self.ws = None
        self.ws_thread = None
    
    def start_websocket(self):
        """Start WebSocket connection in background thread"""
        def run():
            self.ws = websocket.WebSocketApp(
                self.ws_url,
                on_message=self.on_message,
                on_error=self.on_error,
                on_close=self.on_close,
                on_open=self.on_open
            )
            self.ws.run_forever()
        
        self.ws_thread = threading.Thread(target=run, daemon=True)
        self.ws_thread.start()
        time.sleep(1)  # Wait for connection
    
    def on_open(self, ws):
        print("✅ WebSocket Connected")
    
    def on_close(self, ws, close_status_code, close_msg):
        print("❌ WebSocket Disconnected")
    
    def on_error(self, ws, error):
        print(f"⚠️ WebSocket Error: {error}")
    
    def on_message(self, ws, message):
        """Parse binary WebSocket messages"""
        if len(message) == 0:
            return
        
        msg_type = message[0]
        
        # Type 1: Price Tick (32 bytes)
        if msg_type == 0x01 and len(message) == 32:
            symbol_bytes = message[1:8]
            bid = struct.unpack('<d', message[8:16])[0]
            ask = struct.unpack('<d', message[16:24])[0]
            timestamp = struct.unpack('<q', message[24:32])[0]
            symbol = symbol_bytes.decode('ascii').rstrip('\x00')
            
            print(f"📊 {symbol}: Bid={bid:.5f}, Ask={ask:.5f}")
        
        # Type 2: Stream Message (variable length)
        elif msg_type == 0x02 and len(message) >= 3:
            msg_length = struct.unpack('<H', message[1:3])[0]
            text = message[3:3+msg_length].decode('utf-8')
            self.parse_stream_message(text)
    
    def parse_stream_message(self, text):
        """Parse pipe-delimited stream messages"""
        parts = text.split('|')
        
        # EXEC Report (Order Fill)
        if parts[0] == "EXEC":
            request_id = int(parts[1])
            status = parts[2]
            ticket = int(parts[3])
            symbol = parts[4]
            side = parts[5]
            volume = float(parts[6])
            entry_price = float(parts[7])
            magic = int(parts[8])
            timestamp = int(parts[9])
            
            if request_id in self.orders:
                self.orders[request_id].update({
                    "ticket": ticket,
                    "symbol": symbol,
                    "side": side,
                    "volume": volume,
                    "entry_price": entry_price,
                    "magic": magic,
                    "status": "FILLED"
                })
                
                print(f"✅ Order Filled:")
                print(f"   Ticket: {ticket}")
                print(f"   Symbol: {symbol}")
                print(f"   Side: {side}")
                print(f"   Entry Price: {entry_price}")
        
        # CLOSE Report (Position Closed)
        elif parts[0] == "CLOSE":
            request_id = int(parts[1])
            status = parts[2]
            ticket = int(parts[3])
            symbol = parts[4]
            exit_price = float(parts[5])
            profit = float(parts[6])
            timestamp = int(parts[7])
            
            # Find original order by ticket
            for req_id, order in self.orders.items():
                if order.get("ticket") == ticket:
                    order.update({
                        "exit_price": exit_price,
                        "profit": profit,
                        "status": "CLOSED"
                    })
                    
                    print(f"✅ Position Closed:")
                    print(f"   Ticket: {ticket}")
                    print(f"   Entry: {order.get('entry_price', 'N/A')}")
                    print(f"   Exit: {exit_price}")
                    print(f"   Profit: {profit}")
                    break
        
        # POS Update (Live Position)
        elif text.startswith("POS:"):
            data = text[4:].split(',')
            ticket = int(data[0])
            symbol = data[1]
            pos_type = int(data[2])
            volume = float(data[3])
            open_price = float(data[4])
            profit = float(data[5])
            
            self.positions[ticket] = {
                "symbol": symbol,
                "type": "BUY" if pos_type == 0 else "SELL",
                "volume": volume,
                "open_price": open_price,
                "profit": profit
            }
    
    def buy(self, symbol, lots, magic=0):
        """Place BUY order"""
        response = requests.get(
            f"{self.http_url}/buy",
            params={"symbol": symbol, "lots": lots, "magic": magic, "secret": self.secret}
        )
        data = response.json()
        request_id = data["request_id"]
        
        # Track order
        self.orders[request_id] = {
            "symbol": symbol,
            "lots": lots,
            "magic": magic,
            "status": "PENDING"
        }
        
        print(f"📤 BUY Order Sent: Request ID = {request_id}")
        return request_id
    
    def sell(self, symbol, lots, magic=0):
        """Place SELL order"""
        response = requests.get(
            f"{self.http_url}/sell",
            params={"symbol": symbol, "lots": lots, "magic": magic, "secret": self.secret}
        )
        data = response.json()
        request_id = data["request_id"]
        
        self.orders[request_id] = {
            "symbol": symbol,
            "lots": lots,
            "magic": magic,
            "status": "PENDING"
        }
        
        print(f"📤 SELL Order Sent: Request ID = {request_id}")
        return request_id
    
    def close_position(self, ticket):
        """Close specific position"""
        response = requests.get(
            f"{self.http_url}/close_ticket",
            params={"ticket": ticket, "secret": self.secret}
        )
        data = response.json()
        print(f"📤 Close Request Sent: Request ID = {data['request_id']}")
        return data["request_id"]
    
    def close_all(self):
        """Close all positions"""
        response = requests.get(
            f"{self.http_url}/close_all",
            params={"secret": self.secret}
        )
        data = response.json()
        print(f"📤 Close All Request Sent: Request ID = {data['request_id']}")
        return data["request_id"]
    
    def get_position_info(self, ticket):
        """Get detailed position info"""
        response = requests.get(
            f"{self.http_url}/position_info",
            params={"ticket": ticket, "secret": self.secret}
        )
        return response.json()
    
    def get_positions(self):
        """Get all open positions"""
        response = requests.get(
            f"{self.http_url}/list_positions",
            params={"secret": self.secret}
        )
        return response.json()

# Usage Example
if __name__ == "__main__":
    client = MT5Client()
    
    # Start WebSocket
    client.start_websocket()
    
    # Place order
    req_id = client.buy("BTCUSDm", 0.01, magic=12345)
    
    # Wait for fill (WebSocket will print)
    time.sleep(5)
    
    # Check order status
    if req_id in client.orders:
        order = client.orders[req_id]
        if order["status"] == "FILLED":
            print(f"\n📊 Order Status:")
            print(f"   Ticket: {order['ticket']}")
            print(f"   Entry Price: {order['entry_price']}")
            
            # Close position
            time.sleep(10)
            client.close_position(order["ticket"])
            
            # Wait for close confirmation
            time.sleep(5)
            
            # Check final status
            if order["status"] == "CLOSED":
                print(f"\n💰 Final P&L:")
                print(f"   Entry: {order['entry_price']}")
                print(f"   Exit: {order['exit_price']}")
                print(f"   Profit: {order['profit']}")
    
    # Keep running
    input("Press Enter to exit...")
```

---

## 2. Rust Client Example

### Cargo.toml
```toml
[dependencies]
reqwest = { version = "0.11", features = ["json", "blocking"] }
tokio = { version = "1", features = ["full"] }
tokio-tungstenite = "0.20"
serde = { version = "1.0", features = ["derive"] }
serde_json = "1.0"
```

### Implementation

```rust
use reqwest::blocking::Client as HttpClient;
use serde::{Deserialize, Serialize};
use std::collections::HashMap;
use std::sync::{Arc, Mutex};
use tokio_tungstenite::{connect_async, tungstenite::Message};
use futures_util::StreamExt;

#[derive(Debug, Clone)]
struct Order {
    ticket: Option<u64>,
    symbol: String,
    side: Option<String>,
    volume: f64,
    entry_price: Option<f64>,
    exit_price: Option<f64>,
    profit: Option<f64>,
    status: String,
}

#[derive(Deserialize)]
struct HttpResponse {
    status: String,
    request_id: u64,
}

struct MT5Client {
    http_url: String,
    ws_url: String,
    secret: String,
    orders: Arc<Mutex<HashMap<u64, Order>>>,
}

impl MT5Client {
    fn new(http_url: &str, ws_url: &str, secret: &str) -> Self {
        Self {
            http_url: http_url.to_string(),
            ws_url: ws_url.to_string(),
            secret: secret.to_string(),
            orders: Arc::new(Mutex::new(HashMap::new())),
        }
    }
    
    fn buy(&self, symbol: &str, lots: f64, magic: u32) -> Result<u64, Box<dyn std::error::Error>> {
        let client = HttpClient::new();
        let url = format!(
            "{}/buy?symbol={}&lots={}&magic={}&secret={}",
            self.http_url, symbol, lots, magic, self.secret
        );
        
        let resp: HttpResponse = client.get(&url).send()?.json()?;
        let request_id = resp.request_id;
        
        // Track order
        let mut orders = self.orders.lock().unwrap();
        orders.insert(request_id, Order {
            ticket: None,
            symbol: symbol.to_string(),
            side: Some("BUY".to_string()),
            volume: lots,
            entry_price: None,
            exit_price: None,
            profit: None,
            status: "PENDING".to_string(),
        });
        
        println!("📤 BUY Order Sent: Request ID = {}", request_id);
        Ok(request_id)
    }
    
    fn close_position(&self, ticket: u64) -> Result<u64, Box<dyn std::error::Error>> {
        let client = HttpClient::new();
        let url = format!(
            "{}/close_ticket?ticket={}&secret={}",
            self.http_url, ticket, self.secret
        );
        
        let resp: HttpResponse = client.get(&url).send()?.json()?;
        println!("📤 Close Request Sent: Request ID = {}", resp.request_id);
        Ok(resp.request_id)
    }
    
    async fn start_websocket(&self) {
        let orders = Arc::clone(&self.orders);
        let (ws_stream, _) = connect_async(&self.ws_url).await.expect("Failed to connect");
        println!("✅ WebSocket Connected");
        
        let (_, mut read) = ws_stream.split();
        
        while let Some(msg) = read.next().await {
            if let Ok(Message::Binary(data)) = msg {
                self.parse_websocket_message(&data, &orders);
            }
        }
    }
    
    fn parse_websocket_message(&self, data: &[u8], orders: &Arc<Mutex<HashMap<u64, Order>>>) {
        if data.is_empty() {
            return;
        }
        
        let msg_type = data[0];
        
        // Type 2: Stream Message
        if msg_type == 0x02 && data.len() >= 3 {
            let length = u16::from_le_bytes([data[1], data[2]]) as usize;
            if let Ok(text) = String::from_utf8(data[3..3+length].to_vec()) {
                let parts: Vec<&str> = text.split('|').collect();
                
                // EXEC Report
                if parts[0] == "EXEC" && parts.len() >= 10 {
                    let request_id: u64 = parts[1].parse().unwrap();
                    let ticket: u64 = parts[3].parse().unwrap();
                    let entry_price: f64 = parts[7].parse().unwrap();
                    
                    let mut orders = orders.lock().unwrap();
                    if let Some(order) = orders.get_mut(&request_id) {
                        order.ticket = Some(ticket);
                        order.entry_price = Some(entry_price);
                        order.status = "FILLED".to_string();
                        
                        println!("✅ Order Filled: Ticket={}, Entry={}", ticket, entry_price);
                    }
                }
                
                // CLOSE Report
                else if parts[0] == "CLOSE" && parts.len() >= 8 {
                    let ticket: u64 = parts[3].parse().unwrap();
                    let exit_price: f64 = parts[5].parse().unwrap();
                    let profit: f64 = parts[6].parse().unwrap();
                    
                    let mut orders = orders.lock().unwrap();
                    for order in orders.values_mut() {
                        if order.ticket == Some(ticket) {
                            order.exit_price = Some(exit_price);
                            order.profit = Some(profit);
                            order.status = "CLOSED".to_string();
                            
                            println!("✅ Position Closed: Ticket={}, Exit={}, Profit={}", 
                                ticket, exit_price, profit);
                            break;
                        }
                    }
                }
            }
        }
    }
}

#[tokio::main]
async fn main() {
    let client = MT5Client::new(
        "http://localhost:8080",
        "ws://localhost:8081",
        "shri_secret_123"
    );
    
    // Start WebSocket in background
    let client_clone = client.clone();
    tokio::spawn(async move {
        client_clone.start_websocket().await;
    });
    
    // Place order
    let req_id = client.buy("BTCUSDm", 0.01, 12345).unwrap();
    
    // Wait for fill
    tokio::time::sleep(tokio::time::Duration::from_secs(5)).await;
    
    // Check and close
    let orders = client.orders.lock().unwrap();
    if let Some(order) = orders.get(&req_id) {
        if let Some(ticket) = order.ticket {
            drop(orders);
            client.close_position(ticket).unwrap();
        }
    }
    
    // Keep running
    tokio::time::sleep(tokio::time::Duration::from_secs(60)).await;
}
```

---

## 3. C++ Client Example

### CMakeLists.txt
```cmake
find_package(CURL REQUIRED)
find_package(websocketpp REQUIRED)
find_package(Boost REQUIRED COMPONENTS system thread)

add_executable(mt5_client main.cpp)
target_link_libraries(mt5_client CURL::libcurl websocketpp::websocketpp Boost::system Boost::thread)
```

### Implementation

```cpp
#include <iostream>
#include <string>
#include <map>
#include <curl/curl.h>
#include <websocketpp/config/asio_client.hpp>
#include <websocketpp/client.hpp>

typedef websocketpp::client<websocketpp::config::asio_tls_client> client;

struct Order {
    uint64_t ticket = 0;
    std::string symbol;
    std::string side;
    double volume;
    double entry_price = 0.0;
    double exit_price = 0.0;
    double profit = 0.0;
    std::string status;
};

class MT5Client {
private:
    std::string http_url;
    std::string ws_url;
    std::string secret;
    std::map<uint64_t, Order> orders;
    client ws_client;
    
public:
    MT5Client(const std::string& http, const std::string& ws, const std::string& sec)
        : http_url(http), ws_url(ws), secret(sec) {}
    
    uint64_t buy(const std::string& symbol, double lots, uint32_t magic = 0) {
        CURL* curl = curl_easy_init();
        std::string url = http_url + "/buy?symbol=" + symbol + 
                         "&lots=" + std::to_string(lots) + 
                         "&magic=" + std::to_string(magic) + 
                         "&secret=" + secret;
        
        std::string response;
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        
        // Parse JSON response (simplified)
        uint64_t request_id = parse_request_id(response);
        
        orders[request_id] = Order{0, symbol, "BUY", lots, 0.0, 0.0, 0.0, "PENDING"};
        std::cout << "📤 BUY Order Sent: Request ID = " << request_id << std::endl;
        
        return request_id;
    }
    
    void start_websocket() {
        ws_client.set_message_handler([this](auto hdl, auto msg) {
            this->on_message(msg->get_payload());
        });
        
        websocketpp::lib::error_code ec;
        client::connection_ptr con = ws_client.get_connection(ws_url, ec);
        ws_client.connect(con);
        ws_client.run();
    }
    
    void on_message(const std::string& payload) {
        const uint8_t* data = reinterpret_cast<const uint8_t*>(payload.data());
        
        if (payload.empty()) return;
        
        uint8_t msg_type = data[0];
        
        // Type 2: Stream Message
        if (msg_type == 0x02 && payload.size() >= 3) {
            uint16_t length = *reinterpret_cast<const uint16_t*>(&data[1]);
            std::string text(reinterpret_cast<const char*>(&data[3]), length);
            
            parse_stream_message(text);
        }
    }
    
    void parse_stream_message(const std::string& text) {
        std::vector<std::string> parts = split(text, '|');
        
        // EXEC Report
        if (parts[0] == "EXEC") {
            uint64_t request_id = std::stoull(parts[1]);
            uint64_t ticket = std::stoull(parts[3]);
            double entry_price = std::stod(parts[7]);
            
            if (orders.find(request_id) != orders.end()) {
                orders[request_id].ticket = ticket;
                orders[request_id].entry_price = entry_price;
                orders[request_id].status = "FILLED";
                
                std::cout << "✅ Order Filled: Ticket=" << ticket 
                         << ", Entry=" << entry_price << std::endl;
            }
        }
        
        // CLOSE Report
        else if (parts[0] == "CLOSE") {
            uint64_t ticket = std::stoull(parts[3]);
            double exit_price = std::stod(parts[5]);
            double profit = std::stod(parts[6]);
            
            for (auto& [req_id, order] : orders) {
                if (order.ticket == ticket) {
                    order.exit_price = exit_price;
                    order.profit = profit;
                    order.status = "CLOSED";
                    
                    std::cout << "✅ Position Closed: Ticket=" << ticket 
                             << ", Exit=" << exit_price 
                             << ", Profit=" << profit << std::endl;
                    break;
                }
            }
        }
    }
    
private:
    static size_t write_callback(void* contents, size_t size, size_t nmemb, void* userp) {
        ((std::string*)userp)->append((char*)contents, size * nmemb);
        return size * nmemb;
    }
    
    std::vector<std::string> split(const std::string& s, char delimiter) {
        std::vector<std::string> tokens;
        std::string token;
        std::istringstream tokenStream(s);
        while (std::getline(tokenStream, token, delimiter)) {
            tokens.push_back(token);
        }
        return tokens;
    }
    
    uint64_t parse_request_id(const std::string& json) {
        // Simplified JSON parsing
        size_t pos = json.find("\"request_id\":");
        if (pos != std::string::npos) {
            return std::stoull(json.substr(pos + 13));
        }
        return 0;
    }
};

int main() {
    MT5Client client("http://localhost:8080", "ws://localhost:8081", "shri_secret_123");
    
    // Start WebSocket in thread
    std::thread ws_thread([&client]() {
        client.start_websocket();
    });
    
    // Place order
    uint64_t req_id = client.buy("BTCUSDm", 0.01, 12345);
    
    // Keep running
    ws_thread.join();
    
    return 0;
}
```

---

## Key Concepts Summary

### 1. Ticket Number = Unique Identifier
- Every order gets a unique **ticket number** from MT5
- This ticket number is the **same** for entry and exit
- Use ticket number to match entry price with exit price

### 2. Request ID = Tracking
- HTTP response gives you a **request_id**
- WebSocket execution report includes the **same request_id**
- Use request_id to confirm "this is my order"

### 3. Matching Flow
```
HTTP: Place Order → Get request_id (123)
WebSocket: EXEC|123|...|ticket=987654|...|entry=95234.50
           (Save: ticket 987654 has entry 95234.50)

HTTP: Close Order → Get request_id (456)
WebSocket: CLOSE|456|...|ticket=987654|...|exit=95450.75
           (Match: ticket 987654, entry=95234.50, exit=95450.75)
```

### 4. Data Sources
- **HTTP** = Commands only (instant acknowledgment)
- **WebSocket** = All data (prices, execution reports, positions)
- **Client must listen to WebSocket** to get entry/exit prices

---

## Troubleshooting

**Q: Exit price not received?**
- Check WebSocket connection is active
- Verify CLOSE report is being parsed correctly
- Ensure ticket number matching logic is correct

**Q: Entry price missing?**
- Wait for EXEC report on WebSocket (50-100ms after HTTP)
- Check request_id matching

**Q: Multiple orders confused?**
- Use ticket number as unique key
- Store all orders in a map/dictionary with ticket as key

---

## Complete Workflow

1. **Connect WebSocket** (background thread)
2. **Place Order** via HTTP → Get `request_id`
3. **Listen for EXEC** on WebSocket → Get `ticket` and `entry_price`
4. **Save mapping:** `ticket → entry_price`
5. **Close Position** via HTTP → Get `close_request_id`
6. **Listen for CLOSE** on WebSocket → Get `ticket` and `exit_price`
7. **Match:** Find entry_price using ticket number
8. **Calculate:** Profit = (exit_price - entry_price) × volume

**Done!** 🎯
