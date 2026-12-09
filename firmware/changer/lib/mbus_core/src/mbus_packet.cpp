#include "mbus_packet.h"

namespace mbus {

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

uint8_t Packet::checksum(const uint8_t* nib, size_t count) {
  uint8_t x = 0;
  for (size_t i = 0; i < count; ++i) x ^= (nib[i] & 0xF);
  return (uint8_t)((x + 1) & 0xF);
}

bool Packet::fromHex(const char* hex, Packet& out) {
  out.len = 0;
  for (const char* p = hex; *p; ++p) {
    if (*p == ' ') continue;
    int v = hexVal(*p);
    if (v < 0 || out.len >= kMaxNibbles) return false;
    out.n[out.len++] = (uint8_t)v;
  }
  return out.len > 0;
}

Packet Packet::fromBody(const uint8_t* body, size_t count) {
  Packet p;
  if (count > kMaxNibbles - 1) count = kMaxNibbles - 1;
  for (size_t i = 0; i < count; ++i) p.n[i] = body[i] & 0xF;
  p.n[count] = checksum(p.n, count);
  p.len = count + 1;
  return p;
}

Packet Packet::withChecksum(const char* bodyHex) {
  Packet body;
  if (!fromHex(bodyHex, body)) return Packet();
  return fromBody(body.n, body.len);
}

bool Packet::valid() const {
  return len >= 2 && n[len - 1] == checksum(n, len - 1);
}

bool Packet::startsWith(const char* hexPrefix) const {
  size_t i = 0;
  for (const char* p = hexPrefix; *p; ++p, ++i) {
    if (i >= bodyLen()) return false;
    if (n[i] != hexVal(*p)) return false;
  }
  return true;
}

size_t Packet::toHex(char* buf, size_t bufLen) const {
  static const char* kHex = "0123456789ABCDEF";
  size_t i = 0;
  for (; i < len && i + 1 < bufLen; ++i) buf[i] = kHex[n[i] & 0xF];
  if (bufLen) buf[i] = '\0';
  return i;
}

}  // namespace mbus
