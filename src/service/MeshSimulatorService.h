#pragma once
#include "VirtualDevice.h"
#include "BridgeIngestionService.h"
#include "crypto/HybridCryptoService.h"
#include <vector>
#include <string>

struct MeshState {
    std::string deviceId;
    bool hasInternet;
    int packetCount;
    std::vector<std::string> packetIds;
};

class MeshSimulatorService {
public:
    MeshSimulatorService(BridgeIngestionService& bridge, HybridCryptoService& crypto);
    void injectPacket(const std::string& sender, const std::string& receiver,
                      double amount, const std::string& pinHash);
    void runGossipRound();
    std::vector<IngestResult> flushBridges();
    void reset();
    std::vector<MeshState> getState() const;
private:
    std::vector<VirtualDevice> devices_;
    BridgeIngestionService& bridge_;
    HybridCryptoService& crypto_;
};
