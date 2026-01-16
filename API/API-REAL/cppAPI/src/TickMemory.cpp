#include "../include/TickMemory.h"
#include <iostream>

TickMemoryManager::TickMemoryManager(const std::wstring& name) : mapName(name), hMapFile(NULL), pData(nullptr) {}

TickMemoryManager::~TickMemoryManager() {
    if (pData) UnmapViewOfFile(pData);
    if (hMapFile) CloseHandle(hMapFile);
}

bool TickMemoryManager::initialize() {
    // Try to open existing file first
    hMapFile = OpenFileMappingW(
        FILE_MAP_ALL_ACCESS,   // read/write access
        FALSE,                 // do not inherit the name
        mapName.c_str()        // name of mapping object
    );

    if (hMapFile == NULL) {
        // Create if not exists
        hMapFile = CreateFileMappingW(
            INVALID_HANDLE_VALUE,    // use paging file
            NULL,                    // default security
            PAGE_READWRITE,          // read/write access
            0,                       // maximum object size (high-order DWORD)
            sizeof(TickRingBuffer),  // RING BUFFER SIZE
            mapName.c_str()          // name of mapping object
        );
    }

    if (hMapFile == NULL) {
        std::cerr << "Could not create file mapping object for Ticks (" << GetLastError() << ")." << std::endl;
        return false;
    }

    pData = (TickRingBuffer*)MapViewOfFile(hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(TickRingBuffer));

    if (pData == NULL) {
        std::cerr << "Could not map view of file for Ticks (" << GetLastError() << ")." << std::endl;
        CloseHandle(hMapFile);
        return false;
    }

    // Initialize head if fresh creation (optional, but good practice. MT5 usually does this)
    // if (GetLastError() != ERROR_ALREADY_EXISTS) {
    //    pData->head = 0;
    // }

    return true;
}

TickRingBuffer* TickMemoryManager::getBuffer() {
    return pData;
}
