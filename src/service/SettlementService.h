#pragma once
#include "model/Database.h"
#include <string>

struct SettlementResult {
    bool success;
    int transactionId;
    std::string reason;
};

class SettlementService {
public:
    explicit SettlementService(Database& db);
    SettlementResult settle(const std::string& sender, const std::string& receiver,
                            double amount, const std::string& packetHash);
private:
    Database& db_;
};
