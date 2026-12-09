#include "changer.h"

namespace mbus {

uint8_t toBcdTens(uint8_t v) { return (uint8_t)((v / 10) % 10); }
uint8_t toBcdUnits(uint8_t v) { return (uint8_t)(v % 10); }

Packet pingReply() { return Packet::withChecksum("98"); }

Packet changingReply(uint8_t disc, uint8_t track) {
  const uint8_t b[] = {9, 0xB, 9, (uint8_t)(disc & 0xF), toBcdTens(track),
                       toBcdUnits(track), 0, 0, 0, 0, 1};
  return Packet::fromBody(b, sizeof(b));
}

Packet playingReply(uint8_t track, uint16_t seconds) {
  uint8_t mm = (uint8_t)((seconds / 60) % 100);
  uint8_t ss = (uint8_t)(seconds % 60);
  const uint8_t b[] = {9, 9, 4, toBcdTens(track), toBcdUnits(track), 0, 1,
                       toBcdTens(mm), toBcdUnits(mm), toBcdTens(ss),
                       toBcdUnits(ss), 0, 0, 0, 1};
  return Packet::fromBody(b, sizeof(b));
}

// ---------------------------------------------------------------------------
// protocol_table: radio packet -> changer behaviour.
// Power-up replies are replayed from picohari protocol_logs.txt (7525R).
// ---------------------------------------------------------------------------
void Changer::onRadioPacket(const Packet& p, Output& out) {
  if (!p.valid() || !p.fromRadio()) return;

  // Ping: radio 18A -> changer 982. (picohari README, 85%)
  if (p.bodyLen() == 2 && p.startsWith("18")) {
    out.add(pingReply());
    return;
  }
  // Wake/identify: radio 199 -> changer 9F000061. (7525R log, unverified)
  if (p.bodyLen() == 2 && p.startsWith("19")) {
    out.add(Packet::withChecksum("9F00006"));
    return;
  }
  // 11182 -> 9C3019900000. (7525R log, meaning unknown, unverified)
  if (p.startsWith("1118")) {
    out.add(Packet::withChecksum("9C3019900000"));
    return;
  }
  // 11140: power-up status request -> full status burst (7525R log).
  if (p.bodyLen() == 5 && p.startsWith("11140")) {
    out.add(Packet::withChecksum("9A0000000000"));
    out.add(Packet::withChecksum("9D00000000"));
    out.add(changingReply(disc_, track_));
    out.add(playingReply(track_, seconds_));
    return;
  }
  // Off / shutdown: 11142 (Olstyle "OFF", unverified).
  if (p.startsWith("11142")) {
    active_ = false;
    out.event = Event::Pause;
    return;
  }
  // Play: 11101 (Olstyle "Play", unverified).
  if (p.startsWith("11101")) {
    active_ = true;
    out.event = Event::Play;
    out.add(changingReply(disc_, track_));
    out.add(playingReply(track_, seconds_));
    return;
  }
  // Pause: 11102 (assumed from Play pattern, unverified).
  if (p.startsWith("11102")) {
    out.event = Event::Pause;
    return;
  }
  // Select disc/track: 113 d t t ... (ASSUMED layout, verify on capture).
  if (p.startsWith("113") && p.bodyLen() >= 6) {
    active_ = true;
    uint8_t d = p.n[3];
    uint8_t t = (uint8_t)(p.n[4] * 10 + p.n[5]);
    if (d >= 1 && d <= 9) disc_ = d;
    if (t >= 1 && t <= 99) selectTrack(t, out);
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
