
    svr.Get("/api/transactions", [this](const httplib::Request&, httplib::Response& res) {
        auto txns = db_.getRecentTransactions(20);
        json arr = json::array();
        for (auto& t : txns) {
            json o;
            o["id"]           = t.id;
            o["senderVpa"]    = t.sender + "@demo";
            o["receiverVpa"]  = t.receiver + "@demo";
            o["amount"]       = t.amount;
            o["status"]       = "SETTLED";
            o["bridgeNodeId"] = "phone-bridge";
            o["hopCount"]     = 1;
            o["settledAt"]    = t.settledAt;
            o["packetHash"]   = t.packetHash;
            arr.push_back(o);
        }
        res.set_content(arr.dump(), "application/json");
    });

    svr.Get("/api/mesh/state", [this](const httplib::Request&, httplib::Response& res) {
        auto state = mesh_.getState();
        json arr = json::array();
        for (auto& s : state) {
            json o;
            o["deviceId"]    = s.deviceId;
            o["hasInternet"] = s.hasInternet;
            o["packetCount"] = s.packetCount;
            o["packetIds"]   = s.packetIds;
            arr.push_back(o);
        }
        json root;
        root["devices"]              = arr;
        root["idempotencyCacheSize"] = 0;
        res.set_content(root.dump(), "application/json");
    });

clear
cd ~/upi-mesh-cpp
cat > src/controller/ApiController.cpp << 'EOF'
#include "ApiController.h"
#include "json.hpp"
#include <chrono>
#include <sstream>

using json = nlohmann::json;

ApiController::ApiController(Database& db, ServerKeyHolder& keys,
    HybridCryptoService& crypto, IdempotencyService& idempotency,
    SettlementService& settlement, BridgeIngestionService& bridge,
    MeshSimulatorService& mesh)
    : db_(db), keys_(keys), crypto_(crypto), idempotency_(idempotency),
      settlement_(settlement), bridge_(bridge), mesh_(mesh) {}

void ApiController::registerRoutes(httplib::Server& svr) {

    svr.Get("/api/server-key", [this](const httplib::Request&, httplib::Response& res) {
        json j;
        j["publicKey"] = keys_.getPublicKeyBase64();
        res.set_content(j.dump(), "application/json");
    });

    svr.Get("/api/accounts", [this](const httplib::Request&, httplib::Response& res) {
        auto accounts = db_.getAllAccounts();
        json arr = json::array();
        for (auto& a : accounts) {
            json o;
            o["vpa"]        = a.id + "@demo";
            o["holderName"] = a.name;
            o["id"]         = a.id;
            o["balance"]    = a.balance;
            o["version"]    = a.version;
            arr.push_back(o);
        }
        res.set_content(arr.dump(), "application/json");
    });

    svr.Get("/api/transactions", [this](const httplib::Request&, httplib::Response& res) {
        auto txns = db_.getRecentTransactions(20);
        json arr = json::array();
        for (auto& t : txns) {
            json o;
            o["id"]           = t.id;
            o["senderVpa"]    = t.sender + "@demo";
            o["receiverVpa"]  = t.receiver + "@demo";
            o["amount"]       = t.amount;
            o["status"]       = "SETTLED";
            o["bridgeNodeId"] = "phone-bridge";
            o["hopCount"]     = 1;
            o["settledAt"]    = t.settledAt;
            o["packetHash"]   = t.packetHash;
            arr.push_back(o);
        }
        res.set_content(arr.dump(), "application/json");
    });

    svr.Get("/api/mesh/state", [this](const httplib::Request&, httplib::Response& res) {
        auto state = mesh_.getState();
        json arr = json::array();
        for (auto& s : state) {
            json o;
            o["deviceId"]    = s.deviceId;
            o["hasInternet"] = s.hasInternet;
            o["packetCount"] = s.packetCount;
            o["packetIds"]   = s.packetIds;
            arr.push_back(o);
        }
        json root;
        root["devices"]              = arr;
        root["idempotencyCacheSize"] = 0;
        res.set_content(root.dump(), "application/json");
    });

    svr.Post("/api/demo/send", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            std::string senderVpa   = body.value("senderVpa", "alice@demo");
            std::string receiverVpa = body.value("receiverVpa", "bob@demo");
            double amount           = body.value("amount", 100.0);
            std::string pin         = body.value("pin", "0000");

            auto strip = [](const std::string& vpa) {
                auto pos = vpa.find('@');
                return pos != std::string::npos ? vpa.substr(0, pos) : vpa;
            };
            std::string sender   = strip(senderVpa);
            std::string receiver = strip(receiverVpa);

            auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            std::string packetId = "pkt-" + std::to_string(now);

            mesh_.injectPacket(sender, receiver, amount, pin);

            json j;
            j["packetId"]          = packetId;
            j["injectedAt"]        = senderVpa;
            j["ttl"]               = 5;
            j["ciphertextPreview"] = "encrypted...";
            j["status"]            = "injected";
            res.set_content(j.dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            json j; j["error"] = e.what();
            res.set_content(j.dump(), "application/json");
        }
    });

    svr.Post("/api/mesh/gossip", [this](const httplib::Request&, httplib::Response& res) {
        mesh_.runGossipRound();
        auto after = mesh_.getState();
        int transfers = 0;
        json deviceCounts;
        for (auto& s : after) {
            deviceCounts[s.deviceId] = s.packetCount;
            transfers += s.packetCount;
        }
        json j;
        j["status"]       = "gossip round complete";
        j["transfers"]    = transfers;
        j["deviceCounts"] = deviceCounts;
        res.set_content(j.dump(), "application/json");
    });

    svr.Post("/api/mesh/flush", [this](const httplib::Request&, httplib::Response& res) {
        auto results = mesh_.flushBridges();
        json arr = json::array();
        for (auto& r : results) {
            json o;
            std::string outcome =
                r.outcome == IngestOutcome::SETTLED            ? "SETTLED" :
                r.outcome == IngestOutcome::DUPLICATE_DROPPED  ? "DUPLICATE_DROPPED" : "INVALID";
            o["outcome"]       = outcome;
            o["packetId"]      = r.packetHash.size() >= 8 ? r.packetHash.substr(0, 8) : r.packetHash;
            o["bridgeNode"]    = "phone-bridge";
            o["reason"]        = r.reason;
            o["transactionId"] = r.transactionId;
            arr.push_back(o);
        }
        json root;
        root["uploadsAttempted"] = (int)results.size();
        root["results"]          = arr;
        res.set_content(root.dump(), "application/json");
    });

    svr.Post("/api/mesh/reset", [this](const httplib::Request&, httplib::Response& res) {
        mesh_.reset();
        idempotency_.reset();
        json j; j["status"] = "reset complete";
        res.set_content(j.dump(), "application/json");
    });

    svr.Post("/api/bridge/ingest", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            std::string ciphertext = body.value("ciphertext", "");
            auto r = bridge_.ingest(ciphertext);
            json j;
            j["outcome"] =
                r.outcome == IngestOutcome::SETTLED            ? "SETTLED" :
                r.outcome == IngestOutcome::DUPLICATE_DROPPED  ? "DUPLICATE_DROPPED" : "INVALID";
            j["packetHash"]    = r.packetHash;
            j["transactionId"] = r.transactionId;
            j["reason"]        = r.reason;
            res.set_content(j.dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            json j; j["error"] = e.what();
            res.set_content(j.dump(), "application/json");
        }
    });
}
EOF

clear
cd build && mingw32-make -j4
exec /ucrt64/bin/bash
cd ~/upi-mesh-cpp/build
rm -rf *
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
mingw32-make -j4
cd ~/upi-mesh-cpp
./build/upi_mesh.exe
clear
cd ~/upi-mesh-cpp
grep -c "url-safe\|c == '-'\|c == '_'" src/crypto/HybridCryptoService.cpp
clear
cd ~/upi-mesh-cpp
grep -c "url-safe\|c == '-'\|c == '_'" src/crypto/HybridCryptoService.cpp
clear
cat > /tmp/test_crypto.cpp << 'EOF'
#include "crypto/ServerKeyHolder.h"
#include "crypto/HybridCryptoService.h"
#include <iostream>

int main() {
    ServerKeyHolder keys;
    HybridCryptoService crypto(keys);
    
    std::string plain = "{\"sender\":\"alice\",\"receiver\":\"bob\",\"amount\":500}";
    std::string encrypted = crypto.encrypt(plain);
    std::cout << "Encrypted length: " << encrypted.size() << std::endl;
    
    // simulate JSON round-trip
    nlohmann::json j;
    j["ciphertext"] = encrypted;
    std::string jsonStr = j.dump();
    auto j2 = nlohmann::json::parse(jsonStr);
    std::string recovered = j2["ciphertext"].get<std::string>();
    
    std::cout << "Same after JSON: " << (encrypted == recovered ? "YES" : "NO") << std::endl;
    
    try {
        std::string decrypted = crypto.decrypt(recovered);
        std::cout << "Decrypted: " << decrypted << std::endl;
    } catch(const std::exception& e) {
        std::cout << "FAILED: " << e.what() << std::endl;
    }
    return 0;
}
EOF

clear
cd ~/upi-mesh-cpp/build && mingw32-make -j4
cd ~/upi-mesh-cpp && ./build/upi_mesh.exe
clear
cd ~/upi-mesh-cpp
cat > /tmp/test.cpp << 'EOF'
#include "src/crypto/ServerKeyHolder.h"
#include "src/crypto/HybridCryptoService.h"
#include <iostream>

int main() {
    ServerKeyHolder keys;
    HybridCryptoService crypto(keys);
    std::string plain = "{\"sender\":\"alice\",\"receiver\":\"bob\",\"amount\":500.0,\"signedAt\":9999999999999}";
    std::string enc = crypto.encrypt(plain);
    std::cout << "enc length: " << enc.size() << std::endl;
    try {
        std::string dec = crypto.decrypt(enc);
        std::cout << "SUCCESS: " << dec << std::endl;
    } catch(std::exception& e) {
        std::cout << "FAIL: " << e.what() << std::endl;
    }
    return 0;
}
EOF

/c/msys64/ucrt64/bin/g++.exe -std=c++17 -Ivendor -Isrc   /tmp/test.cpp src/crypto/ServerKeyHolder.cpp src/crypto/HybridCryptoService.cpp   -lssl -lcrypto -L/c/msys64/ucrt64/lib   -o /tmp/test_crypto.exe 2>&1 && /tmp/test_crypto.exe
clear
cat > /tmp/test.cpp << 'EOF'
#include "crypto/ServerKeyHolder.h"
#include "crypto/HybridCryptoService.h"
#include <iostream>

int main() {
    ServerKeyHolder keys;
    HybridCryptoService crypto(keys);
    std::string plain = "hello world";
    std::string enc = crypto.encrypt(plain);
    std::cout << "enc length: " << enc.size() << std::endl;
    try {
        std::string dec = crypto.decrypt(enc);
        std::cout << "SUCCESS: " << dec << std::endl;
    } catch(std::exception& e) {
        std::cout << "FAIL: " << e.what() << std::endl;
    }
    return 0;
}
EOF

/c/msys64/ucrt64/bin/g++.exe -std=c++17 -Ivendor -Isrc /tmp/test.cpp src/crypto/ServerKeyHolder.cpp src/crypto/HybridCryptoService.cpp -lssl -lcrypto -L/c/msys64/ucrt64/lib -o /tmp/test_crypto.exe 2>&1 && /tmp/test_crypto.exe
clear
/c/msys64/ucrt64/bin/g++.exe -std=c++17 -Ivendor -Isrc /tmp/test.cpp src/crypto/ServerKeyHolder.cpp src/crypto/HybridCryptoService.cpp -lssl -lcrypto -L/c/msys64/ucrt64/lib -o /tmp/test_crypto.exe 2>&1 && /tmp/test_crypto.exe
clear
cat > /tmp/test2.cpp << 'EOF'
#include "crypto/ServerKeyHolder.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <iostream>
#include <vector>
#include <cstring>

int main() {
    ServerKeyHolder keys;

    // test RSA encrypt/decrypt of AES key
    unsigned char aesKey[32];
    RAND_bytes(aesKey, 32);

    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new(keys.getPublicKey(), nullptr);
    EVP_PKEY_encrypt_init(pctx);
    EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_OAEP_PADDING);
    size_t encKeyLen = 0;
    EVP_PKEY_encrypt(pctx, nullptr, &encKeyLen, aesKey, 32);
    std::vector<unsigned char> encKey(encKeyLen);
    EVP_PKEY_encrypt(pctx, encKey.data(), &encKeyLen, aesKey, 32);
    EVP_PKEY_CTX_free(pctx);
    std::cout << "RSA encKeyLen: " << encKeyLen << std::endl;

    // decrypt
    EVP_PKEY_CTX* dctx = EVP_PKEY_CTX_new(keys.getPrivateKey(), nullptr);
    EVP_PKEY_decrypt_init(dctx);
    EVP_PKEY_CTX_set_rsa_padding(dctx, RSA_PKCS1_OAEP_PADDING);
    size_t decKeyLen = 32;
    unsigned char decKey[32];
    int r = EVP_PKEY_decrypt(dctx, decKey, &decKeyLen, encKey.data(), encKey.size());
    EVP_PKEY_CTX_free(dctx);
    std::cout << "RSA decrypt result: " << r << " decKeyLen: " << decKeyLen << std::endl;
    std::cout << "Keys match: " << (memcmp(aesKey, decKey, 32) == 0 ? "YES" : "NO") << std::endl;
    return 0;
}
EOF

/c/msys64/ucrt64/bin/g++.exe -std=c++17 -Ivendor -Isrc /tmp/test2.cpp src/crypto/ServerKeyHolder.cpp -lssl -lcrypto -L/c/msys64/ucrt64/lib -o /tmp/test2.exe 2>&1 && /tmp/test2.exe
CLEAR
/c/msys64/ucrt64/bin/g++.exe -std=c++17 -Ivendor -Isrc /tmp/test.cpp src/crypto/ServerKeyHolder.cpp src/crypto/HybridCryptoService.cpp -lssl -lcrypto -L/c/msys64/ucrt64/lib -o /tmp/test_crypto.exe 2>&1 && /tmp/test_crypto.exe
cd ~/upi-mesh-cpp/build && mingw32-make -j4
cd ~/upi-mesh-cpp && ./build/upi_mesh.exe
clear
cat > ~/upi-mesh-cpp/src/test_concurrency.cpp << 'EOF'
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
EOF

clear
cd ~/upi-mesh-cpp
cat >> CMakeLists.txt << 'EOF'

add_executable(upi_mesh_test
    vendor/sqlite3.c
    src/crypto/ServerKeyHolder.cpp
    src/crypto/HybridCryptoService.cpp
    src/model/Database.cpp
    src/service/IdempotencyService.cpp
    src/service/SettlementService.cpp
    src/service/BridgeIngestionService.cpp
    src/test_concurrency.cpp
)
target_include_directories(upi_mesh_test PRIVATE vendor src)
target_link_libraries(upi_mesh_test OpenSSL::SSL OpenSSL::Crypto ws2_32 crypt32)
EOF

clear
cd build && mingw32-make -j4 && ./upi_mesh_test.exe
cd ~/upi-mesh-cpp && ./build/upi_mesh.exe
clear
cp /c/msys64/ucrt64/bin/libssl-3-x64.dll ~/upi-mesh-cpp/build/
cp /c/msys64/ucrt64/bin/libcrypto-3-x64.dll ~/upi-mesh-cpp/build/
cp /c/msys64/ucrt64/bin/libgcc_s_seh-1.dll ~/upi-mesh-cpp/build/
cp /c/msys64/ucrt64/bin/libstdc++-6.dll ~/upi-mesh-cpp/build/
cp /c/msys64/ucrt64/bin/libwinpthread-1.dll ~/upi-mesh-cpp/build/
cd ~/upi-mesh-cpp && ./build/upi_mesh.exe
cd ~/upi-mesh-cpp
cp /c/msys64/ucrt64/bin/libssl-3-x64.dll build/
cp /c/msys64/ucrt64/bin/libcrypto-3-x64.dll build/
cp /c/msys64/ucrt64/bin/libgcc_s_seh-1.dll build/
cp /c/msys64/ucrt64/bin/libstdc++-6.dll build/
cp /c/msys64/ucrt64/bin/libwinpthread-1.dll build/
./build/upi_mesh.exe
ls
ls
