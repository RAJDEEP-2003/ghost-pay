#include "MeshSimulatorService.h"
#include "json.hpp"
#include <chrono>
#include <sstream>

using json = nlohmann::json;

MeshSimulatorService::MeshSimulatorService(BridgeIngestionService& b, HybridCryptoService& c)
    : bridge_(b), crypto_(c) {
    devices_.emplace_back("phone-alice",   false);
    devices_.emplace_back("phone-stranger1", false);
    devices_.emplace_back("phone-stranger2", false);
    devices_.emplace_back("phone-stranger3", false);
    devices_.emplace_back("phone-bridge",  true);
}

void MeshSimulatorService::injectPacket(const std::string& sender,
    const std::string& receiver, double amount, const std::string& pinHash) {

    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // Build a UUID-like packetId
    std::ostringstream oss;
    oss << "pkt-" << now;
    std::string packetId = oss.str();

    json payload;
    payload["sender"]   = sender;
    payload["receiver"] = receiver;
    payload["amount"]   = amount;
    payload["pinHash"]  = pinHash;
    payload["nonce"]    = packetId;
    payload["signedAt"] = now;

    std::string ciphertext = crypto_.encrypt(payload.dump());

    MeshPacket pkt;
    pkt.packetId   = packetId;
    pkt.ttl        = 5;
    pkt.createdAt  = now;
    pkt.ciphertext = ciphertext;

    devices_[0].addPacket(pkt); // inject into phone-alice
}

void MeshSimulatorService::runGossipRound() {
    // Collect all packets currently in any device
    std::vector<MeshPacket> all;
    for (auto& d : devices_)
        for (auto& p : d.getPackets())
            all.push_back(p);

    // Broadcast to all devices, decrement TTL
    for (auto& pkt : all) {
        if (pkt.ttl <= 0) continue;
        MeshPacket hopped = pkt;
        hopped.ttl--;
        for (auto& d : devices_)
            d.addPacket(hopped);
    }
}

std::vector<IngestResult> MeshSimulatorService::flushBridges() {
    std::vector<IngestResult> results;
    for (auto& d : devices_) {
        if (!d.isInternet()) continue;
        for (auto& pkt : d.getPackets()) {
            auto r = bridge_.ingest(pkt.ciphertext);
            results.push_back(r);
        }
    }
    return results;
}

void MeshSimulatorService::reset() {
    for (auto& d : devices_) d.clearPackets();
}

std::vector<MeshState> MeshSimulatorService::getState() const {
    std::vector<MeshState> state;
    for (auto& d : devices_) {
        MeshState ms;
        ms.deviceId    = d.getId();
        ms.hasInternet = d.isInternet();
        ms.packetCount = d.getPackets().size();
        for (auto& p : d.getPackets())
            ms.packetIds.push_back(p.packetId);
        state.push_back(ms);
    }
    return state;
}
