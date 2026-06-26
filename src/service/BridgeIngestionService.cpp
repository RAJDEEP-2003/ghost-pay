#include "BridgeIngestionService.h"
#include "json.hpp"
#include <chrono>
#include <stdexcept>

using json = nlohmann::json;

BridgeIngestionService::BridgeIngestionService(IdempotencyService& i,
    SettlementService& s, HybridCryptoService& c)
    : idempotency_(i), settlement_(s), crypto_(c) {}

IngestResult BridgeIngestionService::ingest(const std::string& ciphertextB64) {
    IngestResult result;
    result.transactionId = -1;

    // Step 1: hash
    result.packetHash = crypto_.sha256hex(ciphertextB64);

    // Step 2: claim idempotency
    if (!idempotency_.claim(result.packetHash)) {
        result.outcome = IngestOutcome::DUPLICATE_DROPPED;
        return result;
    }

    // Step 3: decrypt
    std::string plaintext;
    try {
        plaintext = crypto_.decrypt(ciphertextB64);
    } catch (const std::exception& e) {
        result.outcome = IngestOutcome::INVALID;
        result.reason = e.what();
        return result;
    }

    // Step 4: parse JSON
    json payload;
    try {
        payload = json::parse(plaintext);
    } catch (...) {
        result.outcome = IngestOutcome::INVALID;
        result.reason = "Invalid JSON payload";
        return result;
    }

    // Step 5: freshness check (24 hours)
    long long signedAt = payload.value("signedAt", 0LL);
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    if (now - signedAt > 86400000LL) {
        result.outcome = IngestOutcome::INVALID;
        result.reason = "Packet expired (older than 24 hours)";
        return result;
    }

    // Step 6: settle
    std::string sender   = payload.value("sender", "");
    std::string receiver = payload.value("receiver", "");
    double amount        = payload.value("amount", 0.0);

    auto sr = settlement_.settle(sender, receiver, amount, result.packetHash);
    if (sr.success) {
        result.outcome = IngestOutcome::SETTLED;
        result.transactionId = sr.transactionId;
    } else {
        result.outcome = IngestOutcome::INVALID;
        result.reason = sr.reason;
    }
    return result;
}
