#include "mbus_decoder.h"

namespace mbus {

void Decoder::reset() {
  cur_ = Packet();
  nibble_ = 0;
  bitCount_ = 0;
  totalBits_ = 0;
  active_ = false;
  error_ = false;
}

void Decoder::pulse(uint32_t lowUs, uint64_t endTimeUs) {
  if (lowUs < cfg_.minPulseUs) return;  // glitch
  active_ = true;
  lastEndUs_ = endTimeUs;
  if (lowUs > cfg_.maxPulseUs) {
    error_ = true;
    return;
  }
  uint8_t bit = lowUs >= cfg_.oneThresholdUs ? 1 : 0;
  nibble_ = (uint8_t)((nibble_ << 1) | bit);
  ++bitCount_;
  ++totalBits_;
  if (bitCount_ == 4) {
    if (cur_.len < kMaxNibbles) {
      cur_.n[cur_.len++] = nibble_ & 0xF;
    } else {
      error_ = true;
    }
    nibble_ = 0;
    bitCount_ = 0;
  }
}

DecodeResult Decoder::poll(uint64_t nowUs, Packet& out) {
  if (!active_) return DecodeResult::None;
  if (nowUs - lastEndUs_ < cfg_.endGapUs) return DecodeResult::None;
  bool ok = !error_ && bitCount_ == 0 && totalBits_ > 0 && cur_.valid();
  out = cur_;
  reset();
  return ok ? DecodeResult::Packet : DecodeResult::BadPacket;
}

}  // namespace mbus
