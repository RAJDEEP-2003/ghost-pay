#include "crypto/ServerKeyHolder.h"
#include "crypto/HybridCryptoService.h"
#include "model/Database.h"
#include "service/IdempotencyService.h"
#include "service/SettlementService.h"
#include "service/BridgeIngestionService.h"
#include "json.hpp"
#include <iostream>
#include <thread>
#include <vector>
#include <atomic>
#include <chrono>

using json = nlohmann::json;

int main() {
    std::cout << "=== UPI Mesh C++ Test Suite ===\n\n";

    ServerKeyHolder keys;
    HybridCryptoService crypto(keys);
    Database db;
    IdempotencyService idempotency;
    SettlementService settlement(db);
    BridgeIngestionService bridge(idempotency, settlement, crypto);

    // ── TEST 1: encrypt/decrypt round trip ──
    {
        std::string plain = "{\"sender\":\"alice\",\"receiver\":\"bob\",\"amount\":100.0}";
        std::string enc = crypto.encrypt(plain);
        std::string dec = crypto.decrypt(enc);
        bool ok = (dec == plain);
        std::cout << "[TEST 1] Encrypt/Decrypt round trip: " << (ok ? "PASS" : "FAIL") << "\n";
    }

    // ── TEST 2: tampered ciphertext rejected ──
    {
        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        json payload;
        payload["sender"]   = "alice";
        payload["receiver"] = "bob";
        payload["amount"]   = 100.0;
        payload["nonce"]    = "test-nonce-1";
        payload["signedAt"] = now;
        std::string enc = crypto.encrypt(payload.dump());

        // flip a byte in the middle
        std::string tampered = enc;
        tampered[enc.size()/2] ^= 0xFF;

        auto result = bridge.ingest(tampered);
        bool ok = (result.outcome == IngestOutcome::INVALID);
        std::cout << "[TEST 2] Tampered ciphertext rejected: " << (ok ? "PASS" : "FAIL") << "\n";
    }

    // ── TEST 3: 3 bridges simultaneous, settles exactly once ──
    {
        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        json payload;
        payload["sender"]   = "alice";
        payload["receiver"] = "bob";
        payload["amount"]   = 500.0;
        payload["nonce"]    = "test-nonce-concurrent";
        payload["signedAt"] = now;
        std::string ciphertext = crypto.encrypt(payload.dump());

        std::atomic<int> settled(0);
        std::atomic<int> duplicates(0);
        std::atomic<int> invalid(0);

        std::vector<std::thread> threads;
        for (int i = 0; i < 3; i++) {
            threads.emplace_back([&]() {
                auto r = bridge.ingest(ciphertext);
                if (r.outcome == IngestOutcome::SETTLED)          settled++;
                else if (r.outcome == IngestOutcome::DUPLICATE_DROPPED) duplicates++;
                else                                               invalid++;
            });
        }
        for (auto& t : threads) t.join();

        bool ok = (settled == 1 && duplicates == 2 && invalid == 0);
        std::cout << "[TEST 3] 3 bridges simultaneous settlement: "
                  << (ok ? "PASS" : "FAIL")
                  << " (settled=" << settled
                  << " duplicates=" << duplicates
                  << " invalid=" << invalid << ")\n";

        // verify alice debited exactly once
        auto alice = db.getAccount("alice");
        bool balanceOk = (alice.balance == 9500.0);
        std::cout << "[TEST 3] Alice debited exactly once: "
                  << (balanceOk ? "PASS" : "FAIL")
                  << " (balance=" << alice.balance << ")\n";
    }

    std::cout << "\n=== Tests complete ===\n";
    return 0;
}
