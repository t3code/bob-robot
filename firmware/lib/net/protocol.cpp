#include "protocol.h"

#include <algorithm>

namespace net {

bool parseDrive(const uint8_t* data, size_t length, brain::Drive& out) {
  if (length != kDrivePacketBytes || data[0] != kPacketDrive) return false;
  auto axis = [&](int i) { return std::max(-1.0f, static_cast<int8_t>(data[i]) / 127.0f); };
  out.forward = axis(2);
  out.turnLeft = axis(3);
  // Stick nach rechts: als Neigen geht die rechte Seite tiefer, als Schauen dreht der Körper nach rechts.
  const bool yaw = data[7] & kButtonYaw;
  out.roll = yaw ? 0 : axis(4);
  out.yaw = yaw ? -axis(4) : 0;
  out.pitch = axis(5);
  out.height = std::clamp((data[6] - 128) / 127.0f, -1.0f, 1.0f);
  return true;
}

void ControlOwner::connected(uint32_t client) {
  for (auto& slot : clients_) {
    if (slot == 0) {
      slot = client;
      if (owner_ == 0) owner_ = client;
      return;
    }
  }
}

void ControlOwner::disconnected(uint32_t client) {
  for (auto& slot : clients_)
    if (slot == client) slot = 0;
  if (owner_ == client) owner_ = 0;  // bewusst niemand: der Nächste übernimmt per Tippen
}

uint32_t ControlOwner::request(uint32_t client) {
  if (std::find(clients_.begin(), clients_.end(), client) == clients_.end() || client == 0) return 0;
  if (owner_ == 0) owner_ = client;
  return owner_ == client ? 0 : owner_;
}

bool ControlOwner::grant(uint32_t from, uint32_t to) {
  if (!mayControl(from) || to == 0 || std::find(clients_.begin(), clients_.end(), to) == clients_.end()) return false;
  owner_ = to;
  return true;
}

int ControlOwner::count() const {
  return static_cast<int>(kMaxClients - std::count(clients_.begin(), clients_.end(), 0u));
}

}  // namespace net
