#pragma once
#include <string>
#include <unordered_map>
#include <mutex>
#include <chrono>

class IdempotencyService {
public:
    bool claim(const std::string& packetHash);
    void reset();
private:
    std::unordered_map<std::string, long long> seen_;
    std::mutex mutex_;
};
