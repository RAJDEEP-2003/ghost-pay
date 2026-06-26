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
