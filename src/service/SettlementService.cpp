#include "SettlementService.h"

SettlementService::SettlementService(Database& db) : db_(db) {}

SettlementResult SettlementService::settle(const std::string& sender,
    const std::string& receiver, double amount, const std::string& packetHash) {
    SettlementResult result;
    try {
        int txnId = 0;
        bool ok = db_.debitCredit(sender, receiver, amount, packetHash, txnId);
        if (ok) {
            result.success = true;
            result.transactionId = txnId;
        } else {
            result.success = false;
            result.reason = "Insufficient funds or optimistic lock failure";
        }
    } catch (const std::exception& e) {
        result.success = false;
        result.reason = e.what();
    }
    return result;
}
