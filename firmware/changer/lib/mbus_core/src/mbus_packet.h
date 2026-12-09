// Alpine M-Bus packet: a string of 4-bit nibbles, last nibble = checksum.
// Checksum = (XOR of all preceding nibbles + 1) mod 16.
// First nibble: 1 = from radio, 9 = from changer.
// Sources: picohari protocol_logs.txt / mbus_proto.c description; Olstyle MBus.
// Original implementation (no code copied from either project).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace mbus {

constexpr size_t kMaxNibbles = 32;

struct Packet {
  uint8_t n[kMaxNibbles] = {0};
  size_t len = 0;  // total nibbles, including checksum

  static uint8_t checksum(const uint8_t* nib, size_t count);

  // Parse a hex string exactly as written (checksum included if present).
  static bool fromHex(const char* hex, Packet& out);
  // Build a packet from body nibbles and append the correct checksum.
  static Packet withChecksum(const char* bodyHex);
  static Packet fromBody(const uint8_t* body, size_t count);

  bool valid() const;  // len >= 2 and checksum matches
  bool fromRadio() const { return len > 0 && n[0] == 0x1; }
  bool fromChanger() const { return len > 0 && n[0] == 0x9; }
  size_t bodyLen() const { return len ? len - 1 : 0; }
  // True if body begins with the given hex prefix.
  bool startsWith(const char* hexPrefix) const;
  // Writes uppercase hex into buf (null-terminated). Returns chars written.
  size_t toHex(char* buf, size_t bufLen) const;
};

int hexVal(char c);

}  // namespace mbus
