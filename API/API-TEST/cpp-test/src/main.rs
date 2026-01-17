use eframe::egui;
use std::collections::BTreeMap;
use std::thread;
use std::time::Duration;
use crossbeam_channel::{unbounded, Receiver};
use futures_util::{StreamExt, future::join_all};

fn main() -> eframe::Result {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([500.0, 600.0])
            .with_icon(egui::IconData::default()), // Optional: fix icon crash on some vsync setups
        vsync: false, // CRITICAL: Disable VSync for Maximum FPS (>60 FPS)
        ..Default::default()
    };
    
    // Create a channel for passing updates
    let (tx, rx) = unbounded();

    // Spawn the WebSocket client thread
    thread::spawn(move || {
        println!("WebSocket Background Thread Started...");
        // Create a Tokio Runtime
        let rt = tokio::runtime::Builder::new_current_thread()
            .enable_all()
            .build()
            .unwrap();

        rt.block_on(async {
            println!("Tokio Runtime Started...");
            let url = "ws://127.0.0.1:8081";
            loop {
                println!("Connecting to {}...", url);
                match tokio_tungstenite::connect_async(url).await {
                    Ok((ws_stream, _)) => {
                        println!("Successfully connected to WebSocket Server!");
                        
                        let (_, mut read) = ws_stream.split();

                        // Process incoming WebSocket messages
                        while let Some(message) = futures_util::StreamExt::next(&mut read).await {
                            match message {
                                Ok(tokio_tungstenite::tungstenite::Message::Binary(bin)) => {
                                    // Process Binary "Turbo Mode" Data
                                    let mut offset = 0;
                                    while offset < bin.len() {
                                        let msg_type = bin[offset];
                                        
                                        if msg_type == 1 {
                                            // 1. TICK (Fixed 32 Bytes)
                                            if offset + 32 <= bin.len() {
                                                let chunk = &bin[offset..offset+32];
                                                
                                                // Symbol (Offset 1, 7 bytes)
                                                let symbol_bytes = &chunk[1..8];
                                                let symbol = String::from_utf8_lossy(symbol_bytes)
                                                    .trim_end_matches('\0')
                                                    .to_string();

                                                // Bid (Offset 8, 8 bytes)
                                                let bid = f64::from_le_bytes(chunk[8..16].try_into().unwrap());

                                                // Ask (Offset 16, 8 bytes)
                                                let ask = f64::from_le_bytes(chunk[16..24].try_into().unwrap());
                                                
                                                // 4. Timestamp (Offset 24, 8 bytes)
                                                let ts = i64::from_le_bytes(chunk[24..32].try_into().unwrap());

                                                let _ = tx.send(UpdateMessage::Price(symbol, bid, ask, ts));

                                                offset += 32;
                                            } else {
                                                break; // Incomplete Frame
                                            }
                                        } else if msg_type == 2 {
                                            // 2. STREAM MESSAGE (Variable Length)
                                            // Offset 1: u16 Length
                                            if offset + 3 <= bin.len() {
                                                let len_bytes: [u8; 2] = bin[offset+1..offset+3].try_into().unwrap();
                                                let length = u16::from_le_bytes(len_bytes) as usize;
                                                
                                                if offset + 3 + length <= bin.len() {
                                                    let content_bytes = &bin[offset+3..offset+3+length];
                                                    let content = String::from_utf8_lossy(content_bytes).to_string();
                                                    
                                                    // Parse different message types
                                                    if content.starts_with("EXEC|") {
                                                        // EXEC|request_id|status|ticket|symbol|side|volume|price|magic|timestamp
                                                        let parts: Vec<&str> = content.split('|').collect();
                                                        if parts.len() >= 10 {
                                                            println!("🎯 EXECUTION REPORT:");
                                                            println!("   Request ID: {}", parts[1]);
                                                            println!("   Status: {}", parts[2]);
                                                            println!("   Ticket: {}", parts[3]);
                                                            println!("   Symbol: {}", parts[4]);
                                                            println!("   Side: {}", parts[5]);
                                                            println!("   Volume: {}", parts[6]);
                                                            println!("   Price: {}", parts[7]);
                                                            println!("   Magic: {}", parts[8]);
                                                            println!("   Timestamp: {}", parts[9]);
                                                        }
                                                    } else if content.starts_with("CLOSE|") {
                                                        // CLOSE|request_id|status|ticket|symbol|exit_price|profit|timestamp
                                                        let parts: Vec<&str> = content.split('|').collect();
                                                        if parts.len() >= 8 {
                                                            println!("🔴 CLOSE REPORT:");
                                                            println!("   Request ID: {}", parts[1]);
                                                            println!("   Status: {}", parts[2]);
                                                            println!("   Ticket: {}", parts[3]);
                                                            println!("   Symbol: {}", parts[4]);
                                                            println!("   Exit Price: {}", parts[5]);
                                                            println!("   Profit: {}", parts[6]);
                                                            println!("   Timestamp: {}", parts[7]);
                                                        }
                                                    } else if content.contains("POS:") {
                                                        // Position Update (Legacy)
                                                        if let Some(idx) = content.find("POS:") {
                                                            let valid_content = &content[idx+4..];
                                                            let parts: Vec<&str> = valid_content.split(',').collect();
                                                            if parts.len() >= 6 {
                                                                 if let (Ok(ticket), Ok(op_type), Ok(vol), Ok(price), Ok(profit)) = (
                                                                    parts[0].trim().parse::<u64>(),
                                                                    parts[2].trim().parse::<u8>(),
                                                                    parts[3].trim().parse::<f64>(),
                                                                    parts[4].trim().parse::<f64>(),
                                                                    parts[5].trim().parse::<f64>(),
                                                                ) {
                                                                    let pos = PositionData {
                                                                        ticket,
                                                                        symbol: parts[1].trim().to_string(),
                                                                        op_type: if op_type == 0 { "BUY".to_string() } else { "SELL".to_string() },
                                                                        volume: vol,
                                                                        open_price: price,
                                                                        profit,
                                                                    };
                                                                    let _ = tx.send(UpdateMessage::Position(pos));
                                                                }
                                                            }
                                                        }
                                                    } else {
                                                        let _ = tx.send(UpdateMessage::Debug(content));
                                                    }
                                                    
                                                    offset += 3 + length;
                                                } else {
                                                    break; // Incomplete Payload
                                                }
                                            } else {
                                                break; // Incomplete Header
                                            }
                                        } else {
                                            // Unknown Type - Skip to end to avoid crash, or break
                                            // println!("Unknown Binary Type: {}", msg_type);
                                            offset += 1;
                                        }
                                    }
                                }
                                Ok(tokio_tungstenite::tungstenite::Message::Text(text)) => {
                                    // Handle Text Frames (Legacy/Hybrid + HFT EXEC/CLOSE reports)
                                    for line in text.split('\n') {
                                        let line = line.trim();
                                        if !line.is_empty() {
                                            if line.starts_with("EXEC|") {
                                                // HFT Execution Report
                                                let parts: Vec<&str> = line.split('|').collect();
                                                if parts.len() >= 10 {
                                                    println!("🎯 EXECUTION REPORT:");
                                                    println!("   Request ID: {}", parts[1]);
                                                    println!("   Status: {}", parts[2]);
                                                    println!("   Ticket: {}", parts[3]);
                                                    println!("   Symbol: {}", parts[4]);
                                                    println!("   Side: {}", parts[5]);
                                                    println!("   Volume: {}", parts[6]);
                                                    println!("   Price: {}", parts[7]);
                                                    println!("   Magic: {}", parts[8]);
                                                    println!("   Timestamp: {}", parts[9]);
                                                }
                                            } else if line.starts_with("CLOSE|") {
                                                // HFT Close Report
                                                let parts: Vec<&str> = line.split('|').collect();
                                                if parts.len() >= 8 {
                                                    println!("🔴 CLOSE REPORT:");
                                                    println!("   Request ID: {}", parts[1]);
                                                    println!("   Status: {}", parts[2]);
                                                    println!("   Ticket: {}", parts[3]);
                                                    println!("   Symbol: {}", parts[4]);
                                                    println!("   Exit Price: {}", parts[5]);
                                                    println!("   Profit: {}", parts[6]);
                                                    println!("   Timestamp: {}", parts[7]);
                                                }
                                            } else if line.starts_with("PRICE:") {
                                                // Price Update
                                                let content = &line[6..];
                                                let parts: Vec<&str> = content.split(',').collect();
                                                if parts.len() >= 3 {
                                                    let symbol = parts[0].trim().to_string();
                                                    let ts = if parts.len() >= 4 {
                                                        parts[3].trim().parse::<i64>().unwrap_or(0)
                                                    } else {
                                                        0
                                                    };
                                                    if let (Ok(bid), Ok(ask)) = (parts[1].trim().parse::<f64>(), parts[2].trim().parse::<f64>()) {
                                                        let _ = tx.send(UpdateMessage::Price(symbol, bid, ask, ts));
                                                    }
                                                }
                                            } else if line.contains("POS:") {
                                                // Position Update
                                                let clean_line = if let Some(idx) = line.find("POS:") {
                                                    &line[idx..]
                                                } else {
                                                    line
                                                };
                                                let content = &clean_line[4..];
                                                let parts: Vec<&str> = content.split(',').collect();
                                                if parts.len() >= 6 {
                                                    if let (Ok(ticket), Ok(op_type), Ok(vol), Ok(price), Ok(profit)) = (
                                                        parts[0].trim().parse::<u64>(),
                                                        parts[2].trim().parse::<u8>(),
                                                        parts[3].trim().parse::<f64>(),
                                                        parts[4].trim().parse::<f64>(),
                                                        parts[5].trim().parse::<f64>(),
                                                    ) {
                                                        let pos = PositionData {
                                                            ticket,
                                                            symbol: parts[1].trim().to_string(),
                                                            op_type: if op_type == 0 { "BUY".to_string() } else { "SELL".to_string() },
                                                            volume: vol,
                                                            open_price: price,
                                                            profit,
                                                        };
                                                        let _ = tx.send(UpdateMessage::Position(pos));
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                                Ok(tokio_tungstenite::tungstenite::Message::Close(_)) => {
                                    println!("Server closed connection.");
                                    break;
                                }
                                Err(e) => {
                                    println!("WebSocket Error: {}", e);
                                    break;
                                }
                                _ => {} // Ignore binary, ping, pong
                            }
                        }
                    }
                    Err(e) => {
                        println!("Failed to connect: {}. Retrying in 1s...", e);
                        tokio::time::sleep(Duration::from_secs(1)).await;
                    }
                }
            }
        });
    });

    eframe::run_native(
        "Live Crypto Prices",
        options,
        Box::new(|cc| Ok(Box::new(MyApp::new(cc, rx)))),
    )
}

#[derive(Clone)]
struct PositionData {
    ticket: u64,
    symbol: String,
    op_type: String, // "BUY" or "SELL"
    volume: f64,
    open_price: f64,
    profit: f64,
}

enum UpdateMessage {
    Price(String, f64, f64, i64),
    Position(PositionData),
    Debug(String),
}

struct PriceData {
    bid: f64,
    ask: f64,
    last_bid: f64,
    last_update: std::time::Instant,
    server_time: i64,
}

struct MyApp {
    prices: BTreeMap<String, PriceData>,
    positions: BTreeMap<u64, PositionData>,
    rx: Receiver<UpdateMessage>,
    total_updates: u64,
    last_msg: String,

    // Add counters
    processed_ticks: u64,
    last_ui_update: std::time::Instant,
    fps_counter: u64,
    ticks_this_second: u64,
    last_tick_reset: std::time::Instant,
    ticks_this_ms: u64,
    last_ms_reset: std::time::Instant,
    ticks_this_us: u64,
    last_us_reset: std::time::Instant,
}

impl MyApp {
    fn new(_cc: &eframe::CreationContext<'_>, rx: Receiver<UpdateMessage>) -> Self {
        Self {
            prices: BTreeMap::new(),
            positions: BTreeMap::new(),
            rx,
            total_updates: 0,
            last_msg: String::from("Waiting..."),
            processed_ticks: 0,
            last_ui_update: std::time::Instant::now(),
            fps_counter: 0,
            ticks_this_second: 0,
            last_tick_reset: std::time::Instant::now(),
            ticks_this_ms: 0,
            last_ms_reset: std::time::Instant::now(),
            ticks_this_us: 0,
            last_us_reset: std::time::Instant::now(),
        }
    }
}

impl eframe::App for MyApp {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        ctx.request_repaint();

        let now = std::time::Instant::now();

        while let Ok(msg) = self.rx.try_recv() {
            self.total_updates += 1;
            self.processed_ticks += 1;
            self.ticks_this_second += 1;
            self.ticks_this_ms += 1;
            self.ticks_this_us += 1;
            
            match msg {
                UpdateMessage::Price(symbol, bid, ask, ts) => {
                    self.last_msg = format!("PRICE: {} {}/{}", symbol, bid, ask);
                    self.prices.entry(symbol)
                        .and_modify(|data| {
                            data.last_bid = data.bid;
                            data.bid = bid;
                            data.ask = ask;
                            data.last_update = now;
                            data.server_time = ts;
                        })
                        .or_insert(PriceData {
                            bid,
                            ask,
                            last_bid: bid,
                            last_update: now,
                            server_time: ts,
                        });
                }
                UpdateMessage::Position(pos) => {
                    self.last_msg = format!("POS: {} {} {}", pos.symbol, pos.op_type, pos.profit);
                    self.positions.insert(pos.ticket, pos);
                }
                UpdateMessage::Debug(msg) => {
                    self.last_msg = msg;
                }
            }
        }
        
        // FPS Calc
        self.fps_counter += 1;
        let elapsed = self.last_ui_update.elapsed().as_secs_f64();
        let fps = if elapsed > 0.0 { self.fps_counter as f64 / elapsed } else { 0.0 };
        if elapsed > 1.0 {
            self.last_ui_update = now;
            self.fps_counter = 0;
        }

        // Ticks/Sec Calc
        let tick_elapsed = self.last_tick_reset.elapsed().as_secs_f64();
        let ticks_per_sec = if tick_elapsed > 0.0 { self.ticks_this_second as f64 / tick_elapsed } else { 0.0 };
        if tick_elapsed > 1.0 {
            self.last_tick_reset = now;
            self.ticks_this_second = 0;
        }

        // Ticks/ms Calc (reset every 1ms)
        let ms_elapsed = self.last_ms_reset.elapsed().as_micros();
        let ticks_per_ms = self.ticks_this_ms;
        if ms_elapsed >= 1000 {
            self.last_ms_reset = now;
            self.ticks_this_ms = 0;
        }

        // Ticks/μs Calc (reset every 1μs)
        let us_elapsed = self.last_us_reset.elapsed().as_micros();
        let ticks_per_us = self.ticks_this_us;
        if us_elapsed >= 1 {
            self.last_us_reset = now;
            self.ticks_this_us = 0;
        }

        egui::CentralPanel::default().show(ctx, |ui| {
            ui.heading("Live Feed: Prices & Positions");
            ui.label(format!("Total: {} | Ticks/Sec: {:.0} | Ticks/ms: {} | Ticks/μs: {} | FPS: {:.0}", 
                self.processed_ticks, ticks_per_sec, ticks_per_ms, ticks_per_us, fps));
            ui.label(egui::RichText::new(format!("Last Msg: {}", self.last_msg)).code());
            ui.add_space(10.0);
            
            // Bulk Buy Button
            if ui.button(egui::RichText::new("🚀 BULK BUY 50x BTCUSD (0.01 Lots)").heading().color(egui::Color32::WHITE).background_color(egui::Color32::from_rgb(0, 150, 0))).clicked() {
                std::thread::spawn(|| {
                    // Create a dedicated runtime for high-speed async execution
                    let rt = tokio::runtime::Builder::new_current_thread()
                        .enable_all()
                        .build()
                        .unwrap();
                    
                    rt.block_on(async {
                        // Use ASYNC client (not blocking) for parallel firing
                        let client = reqwest::Client::builder()
                            .pool_max_idle_per_host(100)
                            .build()
                            .unwrap();
                            
                        let url = "http://127.0.0.1:8080/buy?symbol=BTCUSDm&lots=0.01&secret=shri_secret_123";
                        let mut futures = Vec::with_capacity(50);
                        
                        println!("🚀 FIRING 50 ORDERS SIMULTANEOUSLY (ASYNC)...");
                        let start = std::time::Instant::now();
                        
                        for i in 1..=50 {
                           let c = client.clone();
                           // Fire and forget (almost) - we collect futures to wait for completion but they start instantly
                           futures.push(tokio::spawn(async move {
                               let now = chrono::Local::now();
                               println!("[{}] Dispatching Order #{}", now.format("%H:%M:%S.%3f"), i);
                               match c.get(url).send().await {
                                   Ok(resp) => {
                                       let status = resp.status();
                                       match resp.text().await {
                                            Ok(text) => println!("Order #{} | Status: {} | Body: {}", i, status, text),
                                            Err(_) => println!("Order #{} | Status: {}", i, status),
                                       }
                                   },
                                   Err(e) => println!("Order #{} Failed: {}", i, e),
                               }
                           }));
                        }
                        
                        // Wait for all to finish
                        join_all(futures).await;
                        
                        let duration = start.elapsed();
                        println!("✅ 50 Orders Dispatched & Confirmed in {:.2}ms", duration.as_secs_f64() * 1000.0);
                    });
                });
            }
            
            ui.add_space(5.0);
            
            ui.horizontal(|ui| {
                if ui.button(egui::RichText::new("🚨 CLOSE ALL BTCUSDm").heading().color(egui::Color32::WHITE).background_color(egui::Color32::from_rgb(200, 0, 0))).clicked() {
                     std::thread::spawn(|| {
                        let client = reqwest::blocking::Client::new();
                        let url = "http://127.0.0.1:8080/close_all?symbol=BTCUSDm&secret=shri_secret_123";
                        match client.get(url).send() {
                            Ok(resp) => println!("Close All BTCUSDm: {} | Body: {:?}", resp.status(), resp.text().unwrap_or_default()),
                            Err(e) => println!("Failed to Close All: {}", e),
                        }
                    });
                }
                
                if ui.button(egui::RichText::new("☠️ CLOSE EVERYTHING").heading().color(egui::Color32::WHITE).background_color(egui::Color32::from_rgb(100, 0, 0))).clicked() {
                     std::thread::spawn(|| {
                        let client = reqwest::blocking::Client::new();
                        let url = "http://127.0.0.1:8080/close_all?symbol=ALL&secret=shri_secret_123";
                        match client.get(url).send() {
                            Ok(resp) => println!("Close EVERYTHING: {} | Body: {:?}", resp.status(), resp.text().unwrap_or_default()),
                            Err(e) => println!("Failed to Close EVERYTHING: {}", e),
                        }
                    });
                }
            });

            // Split into two sections: Prices and Positions
            ui.columns(2, |columns| {
                // Column 1: Prices
                columns[0].push_id("prices", |ui| {
                    ui.heading("Market Watch");
                    egui::ScrollArea::vertical().id_salt("prices_scroll").show(ui, |ui| {
                        egui::Grid::new("price_grid")
                            .striped(true)
                            .min_col_width(80.0)
                            .spacing([20.0, 10.0])
                            .show(ui, |ui| {
                                ui.label(egui::RichText::new("Symbol").strong());
                                ui.label(egui::RichText::new("Bid").strong());
                                ui.label(egui::RichText::new("Ask").strong());
                                ui.end_row();

                                for (symbol, data) in &self.prices {
                                    ui.label(symbol);
                                    
                                    let bid_color = if data.bid > data.last_bid {
                                        egui::Color32::from_rgb(0, 255, 0)
                                    } else if data.bid < data.last_bid {
                                        egui::Color32::from_rgb(255, 0, 0)
                                    } else {
                                        ui.visuals().text_color()
                                    };

                                    let mut bid_text = egui::RichText::new(format!("{:.5}", data.bid)).color(bid_color);
                                    // Flash effect
                                    if data.last_update.elapsed().as_millis() < 200 {
                                        bid_text = bid_text.background_color(egui::Color32::from_rgba_premultiplied(255, 255, 0, 30));
                                    }
                                    ui.label(bid_text);
                                    ui.label(format!("{:.5}", data.ask));
                                    ui.end_row();
                                }
                            });
                    });
                });

                // Column 2: Positions
                columns[1].push_id("positions", |ui| {
                    ui.heading("Open Positions");
                    egui::ScrollArea::vertical().id_salt("pos_scroll").show(ui, |ui| {
                        egui::Grid::new("pos_grid")
                            .striped(true)
                            .min_col_width(60.0)
                            .spacing([15.0, 10.0])
                            .show(ui, |ui| {
                                ui.label(egui::RichText::new("Symbol").strong());
                                ui.label(egui::RichText::new("Type").strong());
                                ui.label(egui::RichText::new("Vol").strong());
                                ui.label(egui::RichText::new("Price").strong());
                                ui.label(egui::RichText::new("P/L").strong());
                                ui.end_row();

                                for pos in self.positions.values() {
                                    ui.label(&pos.symbol);
                                    
                                    let type_color = if pos.op_type == "BUY" {
                                        egui::Color32::from_rgb(100, 200, 255) // Light Blue
                                    } else {
                                        egui::Color32::from_rgb(255, 100, 100) // Light Red
                                    };
                                    ui.label(egui::RichText::new(&pos.op_type).color(type_color));
                                    
                                    ui.label(format!("{:.2}", pos.volume));
                                    ui.label(format!("{:.5}", pos.open_price));

                                    let pl_color = if pos.profit >= 0.0 {
                                        egui::Color32::from_rgb(0, 255, 0)
                                    } else {
                                        egui::Color32::from_rgb(255, 0, 0)
                                    };
                                    ui.label(egui::RichText::new(format!("{:.2}", pos.profit)).color(pl_color).strong());
                                    ui.end_row();
                                }
                            });
                    });
                });
            });

            if self.prices.is_empty() && self.positions.is_empty() {
                ui.add_space(20.0);
                ui.label("Waiting for data... Ensure MT5 is active.");
            }
        });
    }
}
