// Plays the radio's half of real Alpine recordings and checks that the radio hears the
// answers the real changer gave.
//   7525R radio + 5960 changer: picohari, M-BUS_Adapter/protocol_logs.txt
//   9294 radio, emulated changer: Hohensohn, hohensohn.info/mbus
#include "sim.h"
#include "../best_tree_changer.ino"

struct AlpineRadio {
  int mouth = 1, ear = 1;                          // wire index. Usually the same wire
  uint32_t bitUs = 3090, zeroUs = 600, oneUs = 1800;  // as measured on the 7525R
  std::vector<std::string> heard;
  std::string bits;
  uint64_t lowAt = 0, talkingUntil = 0;

  void plugIn() {
    for (Wire5& w : wires) w.pullup = true;
    settle();
    bits.clear();
    heard.clear();
    radioHears = [this](int w, bool high) {
      if (w != ear) return;
      if (!high) { if (TIME - lowAt > 4200) flush(); lowAt = TIME; }
      else if (TIME - lowAt > 200) bits += TIME - lowAt >= 1200 ? '1' : '0';
    };
  }
  void pullOut() { radioHears = nullptr; unplug(); }
  void flush() {
    if (bits.empty()) return;
    std::string h;
    int x = 0;
    for (size_t i = 0; i + 4 <= bits.size(); i += 4) h += "0123456789ABCDEF"[std::stoi(bits.substr(i, 4), nullptr, 2)];
    for (size_t i = 0; i + 1 < h.size(); ++i) x ^= std::stoi(h.substr(i, 1), nullptr, 16);
    const bool ok = bits.size() % 4 == 0 && h.size() > 2 && ((x + 1) & 15) == std::stoi(h.substr(h.size() - 1), nullptr, 16);
    if (!ok) heard.push_back(h + "(garbled)");
    else if (h[0] != '1') heard.push_back(h);
    bits.clear();
  }
  uint64_t plan(const std::string& hex, uint64_t t) {
    for (char c : hex) {
      const int n = std::stoi(std::string(1, c), nullptr, 16);
      for (int b = 3; b >= 0; --b, t += bitUs) {
        at(t, [this] { wires[mouth].radio = DRIVE_LOW; settle(); });
        at(t + (n >> b & 1 ? oneUs : zeroUs), [this] { wires[mouth].radio = LET_GO; settle(); });
      }
    }
    return talkingUntil = t;
  }
  void say(const std::string& hex) {               // waits for a quiet wire, like a polite radio
    for (uint64_t since = TIME; TIME - since < 6000;) { step(); if (!wires[mouth].high) since = TIME; }
    plan(hex, TIME);
    while (TIME < talkingUntil) step();
  }
  std::string got() {
    if (TIME - lowAt > 4200) flush();
    std::string s;
    for (auto& h : heard) s += (s.empty() ? "" : " ") + h;
    heard.clear();
    return s;
  }
};
static AlpineRadio radio;

static void expect(const char* when, const std::string& want) {
  const std::string got = radio.got();
  if (got == want) return;
  printf("FAIL %s\n  radio heard: %s\n  expected:    %s\n", when, got.c_str(), want.c_str());
  ++fails;
}
static void ask(const char* when, const char* hex, const std::string& want, double ms = 700) {
  radio.got();
  radio.say(hex);
  run(ms);
  expect(when, want);
}
static void newDisc() { g_changer = mbus::Changer(); g_changer.setPlaying(true); }
static void playUntil(unsigned s) { for (int i = 0; i < 20000 && g_changer.seconds() < s; ++i) run(1); run(300); }
static std::string packet(const std::string& body) {
  char hex[40];
  mbus::Packet::withChecksum(body.c_str()).toHex(hex, sizeof hex);
  return hex;
}

static void conversation() {
  // Power-up, 7525R log. The box speaks first, then answers.
  radio.pullOut(); run(5000); newDisc(); OUT.clear();
  radio.plugIn(); g_lastCallUs = 0; run(1300); expect("radio plugged in", "9F000061 982");
  ask("info request", "199", "9F000061");
  ask("resume, paused", "11182C", "9C10199000006");         // log, disc 3: 9C30199000008
  ask("stop at power-up", "111406", "99201010000000A9");    // log, no track yet: 99200010000000AA
  ask("ping", "18A", "982");
  check("light on", led);
  run(5000); expect("quiet between pings", "");

  // Play, pause, stop: "PRESSED PAUSE WAS PLAYING" in the log.
  newDisc(); radio.got(); PHONE_CALLS.clear(); radio.say("111011"); playUntil(5);
  expect("play", "9B910100001B 9C101999999FB 9940101000000016 9940101000100015 9940101000200018 "
                 "9940101000300017 9940101000400012 9940101000500011");
  ask("pause", "111024", "9930101000500025");
  check("phone played and paused, got " + PHONE_CALLS, PHONE_CALLS == "play pause ");
  run(5000); expect("quiet while paused", "");
  ask("ping while paused", "18A", "982");
  ask("stop after pause", "111406", packet("99201010005000A"));  // same form as the log's 99201010002000AB
  ask("the radio repeats stop", "111406", packet("99201010005000A"));
  run(8000); expect("quiet after stop", "");
  ask("ping after stop", "18A", "982");

  // "PRESSED PLAY WAS PAUSED": a changer that is already running answers at once.
  newDisc(); radio.say("111011"); playUntil(5); radio.say("111024"); run(900);
  ask("play after pause", "111011", "9940101000500011", 250);

  // "POWER OFF WAS PLAYING": track 5 at 3 s (select built to match, the log has 2 to 4).
  newDisc(); radio.say("113005108"); playUntil(3);
  ask("stop while playing", "111406", "992050100030009D");
  ask("the radio repeats it", "111406", "992050100030009D");

  // Skip and disc change.
  newDisc(); PHONE_CALLS.clear();
  ask("skip to track 2", "113002101", "9B910200001A 9940201000000017", 450);
  check("phone skipped, got " + PHONE_CALLS, PHONE_CALLS == "next ");
  ask("disc 5 while paused", "113500205", "9B950100001F 9930101000000022");
  run(5000); expect("a disc change while paused stays paused", "");
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  stepUs = 100;
  unplug();
  setup();
  phone::linked = phone::streaming = true;
  run(5000);
  check("no radio: silent", !said("MBUS TX"));

  // Every different radio message in the 7525R recordings must be heard.
  const char* const recorded[] = {"199", "18A", "11182C", "111406", "111011", "111024", "113100104", "113002101",
                                  "113003102", "113004107", "113500205", "113300203", "114020007", "11408000D",
                                  "114400001", "11480000D", "114000005"};
  auto hearsAll = [&](const std::string& what) {
    int missed = 0;
    for (const char* m : recorded) { OUT.clear(); radio.say(m); run(900); if (!said(std::string("MBUS RX ") + m + "\n")) ++missed; }
    check(what + ": missed " + std::to_string(missed), missed == 0);
  };
  radio.plugIn(); run(300);
  hearsAll("recorded messages");
  for (uint32_t period : {2900, 3000, 3330})
    for (int percent : {85, 115}) {
      radio.bitUs = period; radio.zeroUs = 600 * percent / 100; radio.oneUs = 1800 * percent / 100;
      hearsAll("slower or faster radio");
    }
  radio.bitUs = 3090; radio.zeroUs = 600; radio.oneUs = 1800;

  // Two messages close together: the second starts this long after the first one's last bit.
  for (uint32_t gap : {1200, 1500, 2000, 3000}) {
    run(900); OUT.clear(); while (!wires[1].high) step();
    run(8); radio.plan("18A", radio.plan("111011", TIME) + gap); run(1100);
    check("messages " + std::to_string(gap) + " us apart", said("MBUS RX 111011") && said("MBUS RX 18A"));
  }
  conversation();

  // Which way did a skip go? Track 99 wraps to 1.
  auto event = [&](const char* hex) { mbus::Output o; g_changer.onRadioPacket(mbus::Packet::withChecksum(hex), o); return o.event; };
  newDisc();
  check("1 to 99 is previous", event("11309910") == mbus::Event::Prev);
  check("99 to 1 is next", event("11300110") == mbus::Event::Next);
  check("1 to 2 is next", event("11300210") == mbus::Event::Next);
  check("2 to 1 is previous", event("11300110") == mbus::Event::Prev);

  // A stubborn radio repeats a command until it hears the answer, talking over the box if
  // it must. It has to get the answer within a few tries, whatever its rhythm.
  auto tries = [&](const char* hex, const std::string& answer, uint32_t everyMs) {
    int n = 0;
    bool ok = false;
    radio.got();
    std::function<void()> again = [&] {          // on the radio's own clock, whatever the box does
      if (ok || n >= 20) return;
      ++n;
      radio.plan(hex, TIME);
      at(TIME + everyMs * 1000, again);
    };
    at(TIME + 1, again);
    while (!ok && (n < 20 || TIME < radio.talkingUntil + 500000)) {
      step();
      if (TIME - radio.lowAt > 4200) radio.flush();
      for (auto& h : radio.heard) ok |= h.rfind(answer, 0) == 0 && h.back() != ')';
    }
    run(everyMs + 900);
    return ok ? n : 99;
  };
  int worst = 0;
  for (uint32_t every = 300; every <= 1000; every += 10) {  // Hohensohn's log: 500 ms
    newDisc(); run(10); worst = std::max(worst, tries("111011", "994", every));
    worst = std::max(worst, tries("111024", "993", every));
    worst = std::max(worst, tries("111406", "992", every));
  }
  printf("stubborn radio: answered within %d tries\n", worst);
  check("a stubborn radio gets its answer", worst <= 3);

  // Radio off and on again.
  radio.say("111011"); run(2000);
  radio.pullOut(); run(3000); radio.got(); OUT.clear(); run(5000);
  check("no messages piling up while unplugged", OUT.empty());
  check("radio known to be gone", !g_radioSeen);
  radio.plugIn(); g_lastCallUs = 0; run(1300); expect("radio plugged in again", "9F000061 982");
  ask("answers again", "18A", "982");

  // A radio that goes silent without dropping the wire. Pings keep the box quiet.
  for (int i = 0; i < 10; ++i) { radio.say("18A"); run(2000); }
  check("pings keep the radio known", g_radioSeen);
  radio.got(); run(7000); expect("silent for 9 s", "");
  run(4000); check("announces again after 10 s of silence", radio.got().rfind("9F000061 982", 0) == 0);

  // While playing, the radio may say nothing for a long time. That is normal.
  radio.say("111011"); radio.got(); run(60000);
  const std::string minute = radio.got();
  check("one minute of playing never announces", minute.find("9F000061") == std::string::npos);
  check("nothing garbled", minute.find("garbled") == std::string::npos);
  check("still playing", g_radioSeen && g_changer.mode() == mbus::Mode::Playing);

  // M-Bus on every other wire: the box finds it by itself and holds the same conversation.
  for (int w : {0, 2, 3, 4, 1}) {
    radio.pullOut(); run(12000);
    radio.mouth = radio.ear = w; radio.plugIn(); run(300); OUT.clear();
    radio.say("18A"); run(700); radio.say("18A"); run(700);
    check("moves to pin " + std::to_string(w + 1), said("M-BUS IS ON PIN " + std::to_string(w + 1)));
    conversation();
  }
  // The radio talks on one wire and listens on another: "talk 3" is all it takes.
  radio.pullOut(); run(12000); radio.mouth = 3; radio.ear = 2; radio.plugIn(); run(300);
  radio.say("18A"); run(700); radio.say("18A"); run(700); type("talk 3");
  ask("separate wires for talking and listening", "18A", "982");

  puts(fails ? "FAILED" : "ALL PASS");
  return fails != 0;
}
