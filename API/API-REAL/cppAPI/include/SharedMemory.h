#ifndef SHARED_MEMORY_H
#define SHARED_MEMORY_H

#include <windows.h>
#include <string>
#include "TradingProtocol.h"

class SharedMemoryManager {
private:
    HANDLE hMapFile;
    CommandRingBuffer* pSharedData;
    std::wstring mapName;

public:
    SharedMemoryManager(const std::wstring& name);
    ~SharedMemoryManager();

    bool initialize();
    int sendCommand(int cmd, const std::string& symbol, double p1, double p2);
    TradingCommand* getCommandSlot(int index);
};

#endif // SHARED_MEMORY_H
