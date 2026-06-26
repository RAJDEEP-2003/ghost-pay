#pragma once
#include "IdempotencyService.h"
#include "SettlementService.h"
#include "crypto/HybridCryptoService.h"
#include <string>

enum class IngestOutcome { SETTLED, DUPLICATE_DROPPED, INVALID };

struct IngestResult {
    IngestOutcome outcome;
    std::string packetHash;
    std::string reason;
    int transactionId;
};

class BridgeIngestionService {
public:
    BridgeIngestionService(IdempotencyService& idempotency,
                           SettlementService& settlement,
                           HybridCryptoService& crypto);
    IngestResult ingest(const std::string& ciphertextB64);
private:
    IdempotencyService& idempotency_;
    SettlementService& settlement_;
    HybridCryptoService& crypto_;
};
