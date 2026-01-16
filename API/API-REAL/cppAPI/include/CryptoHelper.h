#ifndef CRYPTO_HELPER_H
#define CRYPTO_HELPER_H

#include <windows.h>
#include <wincrypt.h>
#include <string>
#include <vector>

#pragma comment(lib, "crypt32.lib")

class CryptoHelper {
public:
    static std::string ComputeWebSocketAccept(const std::string& key) {
        std::string magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        std::string input = key + magic;
        
        HCRYPTPROV hProv = 0;
        HCRYPTHASH hHash = 0;
        
        if (!CryptAcquireContext(&hProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
            return "";
        }
        
        if (!CryptCreateHash(hProv, CALG_SHA1, 0, 0, &hHash)) {
            CryptReleaseContext(hProv, 0);
            return "";
        }
        
        if (!CryptHashData(hHash, (BYTE*)input.c_str(), (DWORD)input.length(), 0)) {
            CryptDestroyHash(hHash);
            CryptReleaseContext(hProv, 0);
            return "";
        }
        
        // Get Hash Size
        DWORD dwHashLen = 20; // SHA1 is 20 bytes
        BYTE result[20];
        
        if (!CryptGetHashParam(hHash, HP_HASHVAL, result, &dwHashLen, 0)) {
            CryptDestroyHash(hHash);
            CryptReleaseContext(hProv, 0);
            return "";
        }
        
        CryptDestroyHash(hHash);
        CryptReleaseContext(hProv, 0);
        
        // Base64 Encode
        DWORD dwTextLen = 0;
        CryptBinaryToStringA(result, dwHashLen, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, NULL, &dwTextLen);
        
        if (dwTextLen == 0) return "";
        
        std::vector<char> base64(dwTextLen);
        CryptBinaryToStringA(result, dwHashLen, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, base64.data(), &dwTextLen);
        
        return std::string(base64.data());
    }
};

#endif
