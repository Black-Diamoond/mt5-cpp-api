#include "../include/SharedMemory.h"
#include <iostream>
#include <cstring>

SharedMemoryManager::SharedMemoryManager(const std::wstring& name) : mapName(name), hMapFile(NULL), pSharedData(NULL) {}

SharedMemoryManager::~SharedMemoryManager() {
    if (pSharedData) {
        UnmapViewOfFile(pSharedData);
    }
    if (hMapFile) {
        CloseHandle(hMapFile);
    }
}

bool SharedMemoryManager::initialize() {
    // Try to open existing first (if EA created it)
    hMapFile = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, mapName.c_str());
    
    if (hMapFile == NULL) {
        // Create new if not exists
        hMapFile = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(CommandRingBuffer), mapName.c_str());
        if (hMapFile == NULL) {
            std::cerr << "Could not create file mapping object (" << GetLastError() << ")." << std::endl;
            return false;
        }
    }

    pSharedData = (CommandRingBuffer*)MapViewOfFile(hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(CommandRingBuffer));
    if (pSharedData == NULL) {
        std::cerr << "Could not map view of file (" << GetLastError() << ")." << std::endl;
        CloseHandle(hMapFile);
        return false;
    }

    return true;
}

int SharedMemoryManager::sendCommand(int cmd, const std::string& symbol, double p1, double p2) {
    if (!pSharedData) return -1;

    // Get next slot atomically
    long long currentHead = InterlockedIncrement64(&pSharedData->head) - 1;
    int index = (int)(currentHead % CMD_BUFFER_SIZE);

    TradingCommand* slot = &pSharedData->buffer[index];

    // Prepare command locally
    TradingCommand localCmd;
    std::memset(&localCmd, 0, sizeof(TradingCommand));
    localCmd.status = TRADING_STATUS_PENDING;
    localCmd.param1 = p1;
    localCmd.param2 = p2;
    std::strncpy((char*)localCmd.symbol, symbol.c_str(), 31);
    
    // 1. Write everything EXCEPT commandId (ensure it's 0 first)
    slot->commandId = 0; 
    std::memcpy(slot, &localCmd, sizeof(TradingCommand));
    
    // 2. Finally set commandId to trigger MQL5 processing
    slot->commandId = cmd;

    // Get high-res timestamp
    SYSTEMTIME st;
    GetLocalTime(&st);
    
    printf("[%02d:%02d:%02d.%03d] [CPP] Sent command: %d for %s (Index: %d)\n", 
           st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
           cmd, symbol.c_str(), index);

    return index;
}

TradingCommand* SharedMemoryManager::getCommandSlot(int index) {
    if (!pSharedData || index < 0 || index >= CMD_BUFFER_SIZE) return nullptr;
    return &pSharedData->buffer[index];
}
