// Turns measured bus-LOW pulse widths into M-Bus packets.
// Bit 0 ~ 0.6 ms low, bit 1 ~ 1.8 ms low, bit period ~ 3 ms (picohari README,
// Olstyle MBus). Bits MSB first, 4 bits per nibble. A packet ends when the bus
// stays idle (high) longer than endGapUs after the last low pulse.
#pragma once
#include <stdint.h>
#include "mbus_packet.h"

namespace mbus {

struct DecoderConfig {
  uint32_t minPulseUs = 200;    // shorter = glitch, ignored
  uint32_t oneThresholdUs = 1200;  // < this = 0, >= this = 1
  uint32_t maxPulseUs = 3000;   // longer = bus fault, packet discarded
  uint32_t endGapUs = 3600;     // idle after last pulse end = packet done
};

enum class DecodeResult { None, Packet, BadPacket };

class Decoder {
 public:
  explicit Decoder(const DecoderConfig& cfg = DecoderConfig()) : cfg_(cfg) {}

  // A bus-low pulse of lowUs microseconds ended at endTimeUs.
  void pulse(uint32_t lowUs, uint64_t endTimeUs);
  // Call regularly. Returns Packet/BadPacket once per finished frame.
  DecodeResult poll(uint64_t nowUs, Packet& out);
  void reset();

 private:
  DecoderConfig cfg_;
  Packet cur_;
  uint8_t nibble_ = 0;
  uint8_t bitCount_ = 0;   // bits in current nibble
  uint32_t totalBits_ = 0;
  uint64_t lastEndUs_ = 0;
  bool active_ = false;
  bool error_ = false;
};

}  // namespace mbus
