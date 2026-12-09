// Native (PC) tests for the M-Bus core. No ESP32 needed.
// Build and run:  ./tests/run_tests.sh
#include <cstdio>
#include <cstring>
#include <string>
#include "changer.h"
#include "mbus_decoder.h"
#include "mbus_packet.h"

using namespace mbus;

static int failures = 0;
#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                \
    }                                                            \
  } while (0)

static std::string hex(const Packet& p) {
  char b[40];
  p.toHex(b, sizeof(b));
  return b;
}

// Every packet in picohari's 7525R power-up log must pass our checksum.
static void testLogFixtures() {
  const char* log[] = {"199",           "9F000061",     "11182C",
                       "9C30199000008", "111406",       "9A00000000004",
                       "9D000000005",   "9B93000000A3", "99200010000000AA",
                       "18A",           "982",
                       // Hohensohn labelled log (9294 radio + 5952 changer)
                       "111406", "992000000000009C", "111819", "9B910000001C",
                       "9C101999999FB", "111011", "994000000000009E",
                       "9940000000000016", "9940100000000015", "9B910100001B",
                       "9940200000000018", "113200101", "9B920010001A",
                       "9B9200000019", "113300102"};
  for (const char* s : log) {
    Packet p;
    CHECK(Packet::fromHex(s, p));
    if (!p.valid()) std::printf("  checksum mismatch on %s\n", s);
    CHECK(p.valid());
  }
  Packet bad;
  Packet::fromHex("18B", bad);
  CHECK(!bad.valid());
}

static void testBuilders() {
  CHECK(hex(pingReply()) == "982");
  CHECK(hex(Packet::withChecksum("18")) == "18A");
  Packet c = changingReply(1, 1);
  CHECK(c.valid());
  CHECK(c.startsWith("9B9101"));
  Packet pl = playingReply(12, 125);  // track 12, 2:05
  CHECK(pl.valid());
  CHECK(pl.startsWith("99412000205"));
  // Exact matches with a real Alpine 5952 changer (Hohensohn labelled log).
  CHECK(hex(changingReply(1, 1)) == "9B910100001B");
  CHECK(hex(changingReply(1, 0)) == "9B910000001C");
  CHECK(hex(playingReply(1, 0)) == "9940100000000015");
  CHECK(hex(playingReply(2, 0)) == "9940200000000018");
  CHECK(hex(discStatusReply(1)) == "9C101999999FB");
}

// Feed ideal and jittered pulses for "18A" into the decoder.
static void feed(Decoder& d, const Packet& p, uint64_t& t, int jitter) {
  for (size_t i = 0; i < p.len; ++i) {
    for (int b = 3; b >= 0; --b) {
      bool one = (p.n[i] >> b) & 1;
      uint32_t low = (one ? 1800 : 600) + jitter;
      t += low;
      d.pulse(low, t);
      t += 3000 - low;
      jitter = -jitter;
    }
  }
}

static void testDecoder() {
  Decoder d;
  Packet in = Packet::withChecksum("18"), out;
  uint64_t t = 1000;
  feed(d, in, t, 150);
  CHECK(d.poll(t, out) == DecodeResult::None);  // gap not long enough yet
  t += 4000;
  CHECK(d.poll(t, out) == DecodeResult::Packet);
  CHECK(hex(out) == "18A");

  // Long packet survives too.
  Packet longp;
  Packet::fromHex("99200010000000AA", longp);
  feed(d, longp, t, 200);
  t += 5000;
  CHECK(d.poll(t, out) == DecodeResult::Packet);
  CHECK(hex(out) == "99200010000000AA");

  // Corrupted checksum is reported as bad.
  Packet corrupt;
  Packet::fromHex("18B", corrupt);
  feed(d, corrupt, t, 0);
  t += 5000;
  CHECK(d.poll(t, out) == DecodeResult::BadPacket);
}

static void testChanger() {
  Changer ch;
  Output o;
  Packet ping = Packet::withChecksum("18");
  ch.onRadioPacket(ping, o);
  CHECK(o.replyCount == 1 && hex(o.replies[0]) == "982");

  Output o2;
  ch.onRadioPacket(Packet::withChecksum("11101"), o2);
  CHECK(o2.event == Event::Play);
  CHECK(ch.active());

  Output o3;  // select disc 1 track 2 -> Next
  ch.onRadioPacket(Packet::withChecksum("113102"), o3);
  CHECK(o3.event == Event::Next);
  CHECK(ch.track() == 2);

  Output o4;  // back to track 1 -> Prev
  ch.onRadioPacket(Packet::withChecksum("113101"), o4);
  CHECK(o4.event == Event::Prev);

  Output o5;
  ch.setPlaying(true);
  ch.tick1s(o5);
  CHECK(o5.replyCount == 1 && ch.seconds() == 1);

  Output o6;
  ch.onRadioPacket(Packet::withChecksum("1F0"), o6);
  CHECK(o6.unknown);

  Output o7;  // Stop 11140
  ch.onRadioPacket(Packet::withChecksum("11140"), o7);
  CHECK(o7.event == Event::Stop && !o7.unknown);

  Output o8;  // FF -> Next
  uint8_t before = ch.track();
  ch.onRadioPacket(Packet::withChecksum("11105"), o8);
  CHECK(o8.event == Event::Next && ch.track() == before + 1);

  Output o8b;  // REW -> Prev
  ch.onRadioPacket(Packet::withChecksum("11109"), o8b);
  CHECK(o8b.event == Event::Prev && ch.track() == before);

  Output o9;  // Repeat all: recognised, ignored
  ch.onRadioPacket(Packet::withChecksum("11480000"), o9);
  CHECK(!o9.unknown && o9.replyCount == 0);

  Output o11;  // Disc 2 button (track 00): replies, no phone action
  ch.onRadioPacket(Packet::withChecksum("11320010"), o11);
  CHECK(o11.event == Event::None && o11.replyCount == 2 && ch.disc() == 2);

  Output o10;  // Pause -> paused status 993
  ch.onRadioPacket(Packet::withChecksum("11102"), o10);
  CHECK(o10.event == Event::Pause && o10.replyCount == 1);
  CHECK(o10.replies[0].startsWith("993"));
}

int main() {
  testLogFixtures();
  testBuilders();
  testDecoder();
  testChanger();
  if (failures == 0) std::printf("All tests passed\n");
  return failures ? 1 : 0;
}
