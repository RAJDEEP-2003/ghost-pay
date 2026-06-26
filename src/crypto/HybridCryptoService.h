#pragma once
#include "ServerKeyHolder.h"
#include <string>
#include <vector>

class HybridCryptoService {
public:
    explicit HybridCryptoService(const ServerKeyHolder& keyHolder);
    std::string encrypt(const std::string& plaintext);
    std::string decrypt(const std::string& ciphertextB64);
    std::string sha256hex(const std::string& data);
private:
    const ServerKeyHolder& keyHolder_;
    std::string toBase64(const std::vector<unsigned char>& data);
    std::vector<unsigned char> fromBase64(const std::string& b64);
};
