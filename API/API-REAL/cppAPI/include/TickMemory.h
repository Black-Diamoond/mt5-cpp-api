#ifndef TICK_MEMORY_H
#define TICK_MEMORY_H

#include <windows.h>
#include <string>
#include "TradingProtocol.h"

class TickMemoryManager {
private:
    HANDLE hMapFile;
    TickRingBuffer* pData;
    std::wstring mapName;

public:
    TickMemoryManager(const std::wstring& name);
    ~TickMemoryManager();

    bool initialize();
    TickRingBuffer* getBuffer();
};

#endif
