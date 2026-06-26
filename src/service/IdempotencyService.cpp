#include "IdempotencyService.h"

bool IdempotencyService::claim(const std::string& packetHash) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = seen_.find(packetHash);
    if (it != seen_.end()) return false;
    auto now = std::chrono::system_clock::now().time_since_epoch().count();
    seen_[packetHash] = now;
    return true;
}

void IdempotencyService::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    seen_.clear();
}
