#include "VirtualDevice.h"
#include <algorithm>

VirtualDevice::VirtualDevice(const std::string& id, bool hasInternet)
    : id_(id), hasInternet_(hasInternet) {}

void VirtualDevice::addPacket(const MeshPacket& p) {
    if (!hasPacket(p.packetId))
        packets_.push_back(p);
}

bool VirtualDevice::hasPacket(const std::string& packetId) const {
    return std::any_of(packets_.begin(), packets_.end(),
        [&](const MeshPacket& p){ return p.packetId == packetId; });
}

const std::vector<MeshPacket>& VirtualDevice::getPackets() const { return packets_; }
void VirtualDevice::clearPackets() { packets_.clear(); }
std::string VirtualDevice::getId() const { return id_; }
bool VirtualDevice::isInternet() const { return hasInternet_; }
