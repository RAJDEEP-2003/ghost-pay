#pragma once
#include <string>
#include <vector>

struct MeshPacket {
    std::string packetId;
    int ttl;
    long long createdAt;
    std::string ciphertext;
};

class VirtualDevice {
public:
    VirtualDevice(const std::string& id, bool hasInternet);
    void addPacket(const MeshPacket& p);
    bool hasPacket(const std::string& packetId) const;
    const std::vector<MeshPacket>& getPackets() const;
    void clearPackets();
    std::string getId() const;
    bool isInternet() const;
private:
    std::string id_;
    bool hasInternet_;
    std::vector<MeshPacket> packets_;
};
