#ifndef STREAM_MEMORY_H
#define STREAM_MEMORY_H

#include <windows.h>
#include <string>
#include "TradingProtocol.h"

class StreamMemoryManager {
private:
    HANDLE hMapFile;
    StreamRingBuffer* pData;
    std::wstring mapName;

public:
    StreamMemoryManager(const std::wstring& name) : mapName(name), hMapFile(NULL), pData(NULL) {}

    ~StreamMemoryManager() {
        if (pData) UnmapViewOfFile(pData);
        if (hMapFile) CloseHandle(hMapFile);
    }

    bool initialize() {
        // Create/Open File Mapping
        hMapFile = CreateFileMappingW(
            INVALID_HANDLE_VALUE,   
            NULL,                   
            PAGE_READWRITE,         
            0,                      
            sizeof(StreamRingBuffer),   
            mapName.c_str()         
        );

        if (hMapFile == NULL) return false;

        pData = (StreamRingBuffer*)MapViewOfFile(
            hMapFile,               
            FILE_MAP_ALL_ACCESS,    
            0,                      
            0,                      
            sizeof(StreamRingBuffer)
        );

        if (pData == NULL) {
            CloseHandle(hMapFile);
            return false;
        }

        return true;
    }

    StreamRingBuffer* getBuffer() {
        return pData;
    }
};

#endif
