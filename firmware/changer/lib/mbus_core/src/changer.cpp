#include "changer.h"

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
