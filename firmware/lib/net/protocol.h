// Binäre Pakete vom Handy und die Frage, wer steuern darf. Reines C++.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

#include "brain.h"

namespace net {

constexpr uint8_t kPacketDrive = 1;  // u8 typ, u8 seq, i8 vor, i8 drehen (links +), i8 roll, i8 nick, u8 höhe, u8 tasten (Bit 0: roll dreht den Körper)
constexpr uint8_t kPacketPing = 2;   // u8 typ, beliebige Daten, kommt unverändert zurück
constexpr size_t kDrivePacketBytes = 8;
constexpr uint8_t kButtonYaw = 1;
constexpr size_t kMaxPingBytes = 8;
constexpr int kMaxClients = 4;

bool parseDrive(const uint8_t* data, size_t length, brain::Drive& out);

// Genau ein Handy steuert, die anderen schauen zu und können anfragen.
class ControlOwner {
 public:
  void connected(uint32_t client);
  void disconnected(uint32_t client);
  bool mayControl(uint32_t client) const { return client != 0 && client == owner_; }
  uint32_t owner() const { return owner_; }
  uint32_t request(uint32_t client);           // Rückgabe: wer gefragt werden muss, 0 = keiner
  bool grant(uint32_t from, uint32_t to);      // nur der Steuernde kann abgeben
  const std::array<uint32_t, kMaxClients>& clients() const { return clients_; }
  int count() const;

 private:
  std::array<uint32_t, kMaxClients> clients_{};
  uint32_t owner_ = 0;
};

}  // namespace net
