// M-Bus core: packets, pulse decoder and virtual changer, merged unchanged in
// behaviour from firmware/changer/lib/mbus_core so the sketch is self-contained.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Alpine M-Bus packet: a string of 4-bit nibbles, last nibble = checksum.
// Checksum = (XOR of all preceding nibbles + 1) mod 16.
// First nibble: 1 = from radio, 9 = from changer.
// Sources: picohari protocol_logs.txt / mbus_proto.c description; Olstyle MBus.
// Original implementation (no code copied from either project).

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

// Turns measured bus-LOW pulse widths into M-Bus packets.
// Bit 0 ~ 0.6 ms low, bit 1 ~ 1.8 ms low, bit period ~ 3 ms (picohari README,
// Olstyle MBus). Bits MSB first, 4 bits per nibble. A packet ends when the bus
// stays idle (high) longer than endGapUs after the last low pulse.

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

// Virtual CD changer: answers radio M-Bus packets and turns radio button
// presses into Bluetooth (AVRCP) events.
//
// PROTOCOL TABLE STATUS — every entry is from an Alpine 7525R (picohari logs)
// or Olstyle's MBus packet layouts. NONE is verified on the CM5908 yet.
// Update the replies here once the CM5908 has been captured.

namespace mbus {

enum class Event : uint8_t { None, Play, Pause, Stop, Next, Prev };

struct Output {
  static constexpr size_t kMaxReplies = 6;
  Packet replies[kMaxReplies];
  size_t replyCount = 0;
  Event event = Event::None;
  bool unknown = false;  // radio packet not in the table (log it!)

  void add(const Packet& p) {
    if (replyCount < kMaxReplies) replies[replyCount++] = p;
  }
};

// Packet builders (layouts from Olstyle MBus; unverified on CM5908).
Packet pingReply();                                   // 98 + chk
Packet discStatusReply(uint8_t disc);                 // 9C d 01 999999 F
Packet changingReply(uint8_t disc, uint8_t track);    // 9B9 d tt 0000 1
Packet playingReply(uint8_t track, uint16_t seconds); // 994 tt 00 mm ss 0001
Packet statusReply(uint8_t state, uint8_t track, uint16_t seconds); // 99s ...
uint8_t toBcdTens(uint8_t v);
uint8_t toBcdUnits(uint8_t v);

class Changer {
 public:
  void onRadioPacket(const Packet& p, Output& out);
  // Call once per second; sends playing/time status while playing.
  void tick1s(Output& out);
  // Phone-side state (from AVRCP / A2DP callbacks).
  void setPlaying(bool playing);

  uint8_t disc() const { return disc_; }
  uint8_t track() const { return track_; }
  uint16_t seconds() const { return seconds_; }
  bool playing() const { return playing_; }
  bool active() const { return active_; }

 private:
  void selectTrack(uint8_t track, Output& out);
  uint8_t disc_ = 1;
  uint8_t track_ = 1;
  uint16_t seconds_ = 0;
  bool playing_ = false;
  bool active_ = false;  // radio has put us in CD mode
};

}  // namespace mbus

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

namespace mbus {

uint8_t toBcdTens(uint8_t v) { return (uint8_t)((v / 10) % 10); }
uint8_t toBcdUnits(uint8_t v) { return (uint8_t)(v % 10); }

Packet pingReply() { return Packet::withChecksum("98"); }

// Disc status 9C d 01 99 99 99 F — real changer sends this between Changing
// and Playing (Hohensohn log: "9C101999999FB" = disc 1).
Packet discStatusReply(uint8_t disc) {
  const uint8_t b[] = {9, 0xC, (uint8_t)(disc & 0xF), 0, 1, 9, 9, 9, 9, 9, 9, 0xF};
  return Packet::fromBody(b, sizeof(b));
}

Packet changingReply(uint8_t disc, uint8_t track) {
  const uint8_t b[] = {9, 0xB, 9, (uint8_t)(disc & 0xF), toBcdTens(track),
                       toBcdUnits(track), 0, 0, 0, 0, 1};
  return Packet::fromBody(b, sizeof(b));
}

Packet playingReply(uint8_t track, uint16_t seconds) {
  return statusReply(4, track, seconds);
}

// 99 s tt ii mm ss fff f  (s: 1 preparing, 2 stopped, 3 paused, 4 playing,
// 5 spin-up, 6 FF, 7 REW). Index 00, flags 0001. The LAST nibble tells the
// radio whether to mute its changer input (kiora: 0-3 = amp on, 4-15 = muted),
// so it must stay 1 while playing — matches a real Alpine 5952
// changer in Hohensohn's labelled log ("9940100000000015" = track 01, 00:00).
Packet statusReply(uint8_t state, uint8_t track, uint16_t seconds) {
  uint8_t mm = (uint8_t)((seconds / 60) % 100);
  uint8_t ss = (uint8_t)(seconds % 60);
  const uint8_t b[] = {9, 9, (uint8_t)(state & 0xF), toBcdTens(track), toBcdUnits(track), 0, 0,
                       toBcdTens(mm), toBcdUnits(mm), toBcdTens(ss),
                       toBcdUnits(ss), 0, 0, 0, 1};
  return Packet::fromBody(b, sizeof(b));
}

// ---------------------------------------------------------------------------
// protocol_table: radio packet -> changer behaviour.
// Patterns: picohari message table (include/mbus.h, Alpine 7525R) — facts only,
// implementation is original. Power-up replies replayed from picohari logs.
// NONE verified on the CM5908 yet.
// ---------------------------------------------------------------------------
void Changer::onRadioPacket(const Packet& p, Output& out) {
  if (!p.valid() || !p.fromRadio()) return;
  const size_t len = p.bodyLen();

  // Ping 18 -> Ping OK 98.
  if (len == 2 && p.startsWith("18")) {
    out.add(pingReply());
    return;
  }
  // Info request 19 -> Ack/Wait 9F0000f (log shows f = 6).
  if (len == 2 && p.startsWith("19")) {
    out.add(Packet::withChecksum("9F00006"));
    return;
  }
  // Play 11101.
  if (len == 5 && p.startsWith("11101")) {
    active_ = true;
    out.event = Event::Play;
    out.add(changingReply(disc_, track_));
    out.add(discStatusReply(disc_));
    out.add(playingReply(track_, seconds_));
    return;
  }
  // Pause 11102 -> Paused status (993).
  if (len == 5 && p.startsWith("11102")) {
    out.event = Event::Pause;
    out.add(statusReply(3, track_, seconds_));
    return;
  }
  // Stop 11140 -> power-up/stop status burst from the 7525R log.
  if (len == 5 && p.startsWith("11140")) {
    out.event = Event::Stop;
    out.add(Packet::withChecksum("9A0000000000"));
    out.add(Packet::withChecksum("9D00000000"));
    out.add(changingReply(disc_, track_));
    out.add(statusReply(2, track_, seconds_));
    return;
  }
  // Resume playing 11181.
  if (len == 5 && p.startsWith("11181")) {
    active_ = true;
    out.event = Event::Play;
    out.add(changingReply(disc_, track_));
    out.add(discStatusReply(disc_));
    out.add(playingReply(track_, seconds_));
    return;
  }
  // Resume paused 11182 -> disc status (reply from the 7525R log).
  if (len == 5 && p.startsWith("11182")) {
    active_ = true;
    out.add(Packet::withChecksum("9C3019900000"));
    return;
  }
  // Off 11142 (Olstyle "OFF"; not in picohari's table).
  if (p.startsWith("11142")) {
    active_ = false;
    out.event = Event::Pause;
    return;
  }
  // FF/REW direction CONFLICT: picohari's table says 11105 = FF, 11109 = REW;
  // kiora's bit decode (111gh, h bit3 = FF, bit2 = REW) says the opposite.
  // Following picohari. If the CM5908 skips the wrong way, swap these two.
  // FF start (11105 playing, 11106 paused) -> Next track on the phone.
  if (len == 5 && (p.startsWith("11105") || p.startsWith("11106"))) {
    active_ = true;
    selectTrack(track_ < 99 ? (uint8_t)(track_ + 1) : 1, out);
    out.event = Event::Next;
    return;
  }
  // REW start (11109 playing, 1110A paused) -> Previous track on the phone.
  if (len == 5 && (p.startsWith("11109") || p.startsWith("1110A"))) {
    active_ = true;
    selectTrack(track_ > 1 ? (uint8_t)(track_ - 1) : 1, out);
    out.event = Event::Prev;
    return;
  }
  // Scan stop 11150: recognised, ignored.
  if (len == 5 && p.startsWith("11150")) return;
  // Repeat off/one/all, scan, mix: 114xxxxx. Recognised, no reply
  // (picohari's emulator doesn't reply to these either).
  if (len == 8 && p.startsWith("114")) {
    return;
  }
  // Select 113 d tt ff (layout confirmed by picohari's table).
  if (len >= 6 && p.startsWith("113")) {
    active_ = true;
    uint8_t d = p.n[3];
    uint8_t t = (uint8_t)(p.n[4] * 10 + p.n[5]);
    if (d >= 1 && d <= 9) disc_ = d;
    if (t >= 1 && t <= 99) {
      selectTrack(t, out);
    } else {
      // Disc button: track 00. Real changer answers Changing -> Playing
      // (Hohensohn log). No phone action.
      out.add(changingReply(disc_, track_));
      out.add(playingReply(track_, seconds_));
    }
    return;
  }
  out.unknown = true;
}

void Changer::selectTrack(uint8_t t, Output& out) {
  if (t > track_ || (track_ == 99 && t == 1)) {
    out.event = Event::Next;
  } else if (t < track_) {
    out.event = Event::Prev;
  }
  track_ = t;
  seconds_ = 0;
  out.add(changingReply(disc_, track_));
  out.add(playingReply(track_, seconds_));
}

void Changer::tick1s(Output& out) {
  if (!active_ || !playing_) return;
  ++seconds_;
  out.add(playingReply(track_, seconds_));
}

void Changer::setPlaying(bool playing) { playing_ = playing; }

}  // namespace mbus

