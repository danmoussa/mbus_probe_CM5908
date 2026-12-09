// ESP32 physical layer for M-Bus: edge-timed receive, bit-timed transmit.
#pragma once
#include "mbus_decoder.h"
#include "mbus_packet.h"

namespace phy {

struct RxFrame {
  mbus::Packet packet;
  bool ok;  // false = framing/checksum error (still logged)
};

void begin(int rxPin, int txPin);
// Non-blocking: returns true if a frame was received.
bool receive(RxFrame& out);
// Queue a packet for transmission (waits for an idle bus).
void send(const mbus::Packet& p);
// Bus currently idle (high) for at least the given time.
bool idleFor(uint32_t us);

}  // namespace phy
