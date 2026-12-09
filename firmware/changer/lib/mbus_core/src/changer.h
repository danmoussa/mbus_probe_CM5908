// Virtual CD changer: answers radio M-Bus packets and turns radio button
// presses into Bluetooth (AVRCP) events.
//
// PROTOCOL TABLE STATUS — every entry is from an Alpine 7525R (picohari logs)
// or Olstyle's MBus packet layouts. NONE is verified on the CM5908 yet.
// Capture the CM5908 with the serial bus monitor and update protocol_table.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "mbus_packet.h"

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
