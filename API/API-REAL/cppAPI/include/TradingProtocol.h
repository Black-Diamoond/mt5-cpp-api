#ifndef TRADING_PROTOCOL_H
#define TRADING_PROTOCOL_H

#include <windows.h>

// --- COMMAND CHANNEL (Bidirectional) ---
// Command IDs
#define CMD_BUY 1
#define CMD_SELL 2
#define CMD_CLOSE_ALL 3
#define CMD_SYMBOL_INFO 5
#define CMD_LIST_POSITIONS 6
#define CMD_CLOSE_TICKET 7
#define CMD_GET_PNL 8
#define CMD_ACCOUNT_INFO 10
#define CMD_EXIT 9

// Status Codes
#define TRADING_STATUS_PENDING 0
#define TRADING_STATUS_OK 1
#define TRADING_STATUS_ERROR 2

struct TradingCommand {
    volatile int commandId;
    volatile int status;
    double param1;
    double param2;
    char symbol[32];
    char message[512];
    double responseValue;
    long long request_id;  // For HFT-style async tracking
};

// --- TICK CHANNEL (Unidirectional: MT5 -> C++) ---

struct TickData {
    char symbol[32];
    double bid;
    double ask;
    long long time_msc; // Origin Timestamp (MT5)
    unsigned long long sequence; 
};

// --- RING BUFFER STRUCTURES ---

#define TICK_BUFFER_SIZE 65536
#define CMD_BUFFER_SIZE 20000  // Increased for extreme hit capacity

struct TickRingBuffer {
    volatile long long head; // Writer (MT5) updates this
    TickData buffer[TICK_BUFFER_SIZE];
};

// --- STREAM CHANNEL (Generic Text: MT5 -> TCP) ---
// Used for Pushing Live Positions / Events

struct StreamData {
    char message[256];
    unsigned long long sequence;
};

#define STREAM_BUFFER_SIZE 1024 

struct StreamRingBuffer {
    volatile long long head;
    StreamData buffer[STREAM_BUFFER_SIZE];
};


// Simplified: We will create a NEW Shared Memory file "Local\MT5_CPP_Stream" 
// and map it to StreamRingBuffer.

struct CommandRingBuffer {
    volatile long long head; // Writer (C++) updates this
    volatile long long tail; // Reader (MT5) updates this
    TradingCommand buffer[CMD_BUFFER_SIZE];
};

#endif
