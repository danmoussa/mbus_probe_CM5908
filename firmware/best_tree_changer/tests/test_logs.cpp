// Plays the radio's half of real Alpine recordings to the sketch and checks that the
// radio hears the answers the real changer gave.
//   7525R radio + 5960 changer: picohari, M-BUS_Adapter/protocol_logs.txt
//   9294 radio, emulated changer: Hohensohn, hohensohn.info/mbus
// One simulated wire: either side can pull it low, both at the same time.
#include <cstdlib>
#include <cstdint>
#include <algorithm>
#include <deque>
#include <string>
#include <vector>
std::string a2dpCalls; uint64_t HI = 0;
#include "Arduino.h"
uint32_t NOW = 100000, GPIOREG = 0xFFFFFFFF; std::string OUT; S Serial;
#include "../best_tree_changer.ino"

static int fails = 0;
static bool radioPower = false;               // the radio's pull-up holds the wire high
static bool radioLow = false, boxLow = false; // who is pulling the wire low
struct Step { uint32_t t; bool low; };
static std::deque<Step> radioPlan;            // what the radio does next
static bool wireHigh = false;
static uint32_t wireAt = 0;                   // when the wire last changed
static mbus::Decoder radioEar;                // the radio's own view of the wire
static std::vector<std::string> heard;        // changer packets the radio got

static void listen() {
  mbus::Packet p;
  const mbus::DecodeResult r = radioEar.poll(NOW, p);
  if (r == mbus::DecodeResult::None || (p.fromRadio() && r == mbus::DecodeResult::Packet)) return;
  char hex[40];
  p.toHex(hex, sizeof hex);
  heard.push_back(r == mbus::DecodeResult::Packet ? hex : std::string(hex) + "(garbled)");
}
static void settle() {
  const bool high = radioPower && !radioLow && !boxLow;
  if (high == wireHigh) return;
  if (high) { if (radioPower) radioEar.pulse(NOW - wireAt, NOW); } else listen();
  wireHigh = high;
  wireAt = NOW;
  GPIOREG = high ? GPIOREG & ~(1u << PIN_DATA) : GPIOREG | (1u << PIN_DATA);  // the ear inverts
  onEdge();
}
void advance(uint32_t us) {
  const uint32_t end = NOW + us;
  while (!radioPlan.empty() && radioPlan.front().t - NOW <= end - NOW) {
    NOW = radioPlan.front().t;
    radioLow = radioPlan.front().low;
    radioPlan.pop_front();
    settle();
  }
  NOW = end;
  if (wireHigh) listen();
}
static uint32_t plan(const char* hex, uint32_t t);
static int cutIn = 0;                         // after this many bits from the box ...
static uint32_t cutGap = 0;                   // ... wait this long, then say this
static const char* cutHex = nullptr;
void txPin(int v) {
  const bool released = boxLow && !v;
  const uint32_t low = NOW - wireAt;
  boxLow = v;
  settle();
  if (released && cutIn && --cutIn == 0) plan(cutHex, NOW + 3000 - low + cutGap);
}

static void run(uint32_t ms) {
  for (const uint32_t start = NOW; NOW - start < ms * 1000;) { advance(200); loop(); }
}
static void power(bool on) { radioPower = on; settle(); radioEar.reset(); }
static uint32_t bitUs = 3090, zeroUs = 600, oneUs = 1800;  // as measured on the 7525R
static uint32_t plan(const char* hex, uint32_t t) {  // one packet as recorded, checksum included
  mbus::Packet p;
  if (!mbus::Packet::fromHex(hex, p) || !p.valid()) { printf("FAIL bad recording %s\n", hex); ++fails; }
  for (size_t i = 0; i < p.len; ++i)
    for (int b = 3; b >= 0; --b, t += bitUs) {
      radioPlan.push_back({t, true});
      radioPlan.push_back({t + ((p.n[i] >> b) & 1 ? oneUs : zeroUs), false});
    }
  return t;                                   // end of the last bit
}
static void finish() { while (!radioPlan.empty()) { advance(200); loop(); } }
static void quiet() { while (!wireHigh || NOW - wireAt < 6000) { advance(200); loop(); } }
static void radio(const char* hex) { quiet(); plan(hex, NOW); finish(); }
static bool got(const char* hex) { return OUT.find(std::string("MBUS RX ") + hex + "\n") != std::string::npos; }
static std::string said() {
  std::string s;
  for (auto& h : heard) s += (s.empty() ? "" : " ") + h;
  heard.clear();
  return s;
}
static void expect(const char* when, const std::string& want) {
  const std::string got = said();
  if (got == want) return;
  printf("FAIL %s\n  radio heard: %s\n  expected:    %s\n", when, got.c_str(), want.c_str());
  ++fails;
}
static void ask(const char* when, const char* hex, const std::string& want, uint32_t ms = 700) {
  said(); radio(hex); run(ms); expect(when, want);
}
static void check(const char* what, bool ok) { if (!ok) { printf("FAIL %s\n", what); ++fails; } }
static void newDisc() { g_changer = mbus::Changer(); g_changer.setPlaying(true); }
static std::string packet(const std::string& body) {  // body + checksum
  char hex[40];
  mbus::Packet::withChecksum(body.c_str()).toHex(hex, sizeof hex);
  return hex;
}
static void playUntil(unsigned s) { while (g_changer.seconds() < s) run(1); run(300); }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
#if !SHORT_BUILD
  phone::linked = phone::streaming = true;    // the short build always counts as playing
#endif
  run(5000); expect("no radio connected", "");

  // Every different radio message in the 7525R recordings must be heard.
  const char* const recorded[] = {"199", "18A", "11182C", "111406", "111011", "111024", "113100104", "113002101",
                                  "113003102", "113004107", "113500205", "113300203", "114020007", "11408000D",
                                  "114400001", "11480000D", "114000005"};
  auto hearsAll = [&](const char* what) {
    int missed = 0;
    for (const char* m : recorded) { OUT.clear(); radio(m); run(900); if (!got(m)) ++missed; }
    if (missed) { printf("FAIL %s: missed %d messages\n", what, missed); ++fails; }
  };
  power(true); run(300);
  hearsAll("recorded messages");
  for (uint32_t period : {2900, 3000, 3330})  // other Alpine radios: 3.0 and 3.33 ms per bit
    for (int percent : {85, 115}) {
      bitUs = period; zeroUs = 600 * percent / 100; oneUs = 1800 * percent / 100;
      hearsAll("slower or faster radio");
    }
  bitUs = 3090; zeroUs = 600; oneUs = 1800;

  // Two messages close together: the second starts this long after the first one's last bit.
  for (uint32_t gap : {1200, 1500, 2000, 3000}) {
    run(900); quiet(); OUT.clear();
    plan("18A", plan("111011", NOW) + gap); finish(); run(900);
    if (!got("111011") || !got("18A")) { printf("FAIL messages %u us apart\n", gap); ++fails; }
  }
  // The radio answers right after our own last bit, as Play does after our disc status in
  // Hohensohn's log.
  for (uint32_t gap : {1200, 2000, 4000}) {
    radio("111024"); run(900); OUT.clear(); radio("111819");
    cutIn = (12 + 13) * 4; cutGap = gap; cutHex = "111011";  // after 9B9... and 9C1...
    run(900);
    if (!got("111011")) { printf("FAIL radio speaks %u us after us\n", gap); ++fails; }
  }
  newDisc(); power(false); run(5000); said(); OUT.clear();

  // Power-up, 7525R log. The box speaks first, then answers.
  power(true); run(300); expect("radio plugged in", "9F000061 982");
  ask("info request", "199", "9F000061");
  ask("resume, paused", "11182C", "9C10199000006");         // log, disc 3: 9C30199000008
  ask("stop at power-up", "111406", "99201010000000A9");    // log, no track yet: 99200010000000AA
  ask("ping", "18A", "982");
  run(5000); expect("quiet between pings", "");

  // Play, pause, stop: "PRESSED PAUSE WAS PLAYING" in the log.
  newDisc(); said(); radio("111011"); playUntil(5);
  expect("play", "9B910100001B 9C101999999FB 9940101000000016 9940101000100015 9940101000200018 "
                 "9940101000300017 9940101000400012 9940101000500011");
  ask("pause", "111024", "9930101000500025");
  run(5000); expect("quiet while paused", "");
  ask("ping while paused", "18A", "982");
  ask("stop after pause", "111406", packet("99201010005000A"));  // same form as the log's 99201010002000AB
  ask("the radio repeats stop", "111406", packet("99201010005000A"));
  run(8000); expect("quiet after stop", "");
  ask("ping after stop", "18A", "982");

  // "PRESSED PLAY WAS PAUSED": a changer that is already running answers at once.
  newDisc(); radio("111011"); playUntil(5); radio("111024"); run(900);
  ask("play after pause", "111011", "9940101000500011", 250);
  newDisc(); radio("111011"); playUntil(1);
  ask("play while playing", "111011", "9940101000100015", 250);

  // A stubborn radio repeats a command until it hears the answer, talking over the box if
  // it must. It has to get the answer within a few tries, whatever its rhythm.
  auto tries = [&](const char* hex, const char* answer, uint32_t everyMs) {
    int n = 0;
    said();
    for (bool ok = false; !ok && n < 20; ++n) {
      const uint32_t start = NOW;
      plan(hex, NOW);
      while (NOW - start < everyMs * 1000 && !ok) { advance(200); loop(); for (auto& h : heard) ok |= h.rfind(answer, 0) == 0 && h.back() != ')'; }
      finish();
    }
    run(900);
    return n;
  };
  int worst = 0;
  for (uint32_t every = 300; every <= 1000; every += 10) {  // Hohensohn's log: 500 ms
    newDisc(); quiet(); worst = std::max(worst, tries("111011", "994", every));
    quiet(); worst = std::max(worst, tries("111024", "993", every));
    quiet(); worst = std::max(worst, tries("111406", "992", every));
  }
  printf("stubborn radio: answered within %d tries\n", worst);
  check("a stubborn radio gets its answer", worst <= 3);

  // "POWER OFF WAS PLAYING": track 5 at 3 s.
  newDisc(); radio("113005108"); playUntil(3); said();
  ask("stop while playing", "111406", "992050100030009D");
  ask("the radio repeats it", "111406", "992050100030009D");

  // Skip and disc change.
  newDisc(); ask("skip to track 2", "113002101", "9B910200001A 9940201000000017", 450);
  ask("disc 5 while paused", "113500205", "9B950100001F 9930101000000022");
  run(5000); expect("a disc change while paused stays paused", "");

  // Which way did a skip go? Track 99 wraps to 1.
  mbus::Output out;
  auto event = [&](const char* hex) {
    mbus::Packet p = mbus::Packet::withChecksum(hex);
    out = mbus::Output();
    g_changer.onRadioPacket(p, out);
    return out.event;
  };
  newDisc();
  check("1 to 99 is previous", event("11309910") == mbus::Event::Prev);
  check("99 to 1 is next", event("11300110") == mbus::Event::Next);
  check("1 to 2 is next", event("11300210") == mbus::Event::Next);
  check("2 to 1 is previous", event("11300110") == mbus::Event::Prev);
  check("same track is neither", event("11300110") == mbus::Event::Play || out.event == mbus::Event::None);

  // Radio off and on again.
  radio("111011"); run(2000);
  power(false); run(3000); said(); OUT.clear(); run(5000); expect("radio unplugged", "");
  check("no messages piling up while unplugged", OUT.empty());
  check("light off when the radio is gone", !g_radioSeen);
  power(true); run(300); expect("radio plugged in again", "9F000061 982");
  ask("answers again", "18A", "982");

  // A radio that goes silent without dropping the wire. Pings keep the box quiet.
  for (int i = 0; i < 10; ++i) { radio("18A"); run(2000); }
  check("pings keep the radio known", g_radioSeen);
  said(); run(7000); expect("silent for 9 s", "");
  run(4000); check("announces again after 10 s of silence", said().rfind("9F000061 982", 0) == 0);

  // While playing, the radio may say nothing for a long time. That is normal.
  radio("111011"); said(); run(60000);
  const std::string minute = said();
  check("one minute of playing never announces", minute.find("9F000061") == std::string::npos);
  check("nothing garbled", minute.find("garbled") == std::string::npos);
  check("still playing", g_radioSeen && g_changer.mode() == mbus::Mode::Playing);

  // Talking over each other: commands at every possible moment of the once-a-second time update.
  int lost = 0;
  for (int i = 0; i < 100; ++i) {
    radio("111011"); run(1200 + i * 10); said();
    radio("111024"); run(700);
    const std::string s = said();
    if (s.find("993") == std::string::npos || s.find("garbled") != std::string::npos) ++lost;
  }
  check("pause is understood at any moment", lost == 0);

  puts(fails ? "FAILED" : "ALL PASS");
  return fails;
}
