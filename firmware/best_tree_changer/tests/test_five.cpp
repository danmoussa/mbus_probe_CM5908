// The five-wire bus against radios of every plausible kind: either clock rest level, either
// data edge, the radio or the changer clocking the answer, slow and fast, hard-driven or
// pulled-up wires. The box is told nothing and has to work it out.
#include "sim.h"
#include "../best_tree_changer.ino"

struct FiveRadio {
  bool idleHigh = true, onRise = true, radioClocks = true, enableLow = false, hard = false;
  uint32_t half = 25, byteGap = 100, wait = 1500, everyMs = 100;
  int phase = 0, good = 0, bad = 0;           // phase: 0 hello 1, 1 hello 2, 2 polling
  uint32_t jitter = 0;                        // some pauses inside a message are this much longer
  int jammed = 0;                             // somebody pulled the data wire while we were talking
  uint64_t lastBeat = 0;
  uint8_t button = 0;
  bool alive = false, listening = false;
  std::vector<uint8_t> status;
  std::vector<bool> bits;
  std::vector<uint8_t> asked;

  void clock(bool high) { wires[0].radio = !high ? DRIVE_LOW : hard || !idleHigh ? DRIVE_HIGH : LET_GO; settle(); }
  void data(int v) { wires[1].radio = v == 0 ? DRIVE_LOW : v == 1 && hard ? DRIVE_HIGH : LET_GO; settle(); }
  void plugIn() {
    for (int i : {1, 2, 3, 4}) wires[i].pullup = true;
    wires[0].pullup = idleHigh;
    alive = true;
    clock(idleHigh);
    if (!radioClocks) wires[0].radio = LET_GO;
    data(-1);
    radioHears = [this](int w, bool high) {
      if (!listening || w != 0) return;
      if (enableLow && wires[2].high) return;  // this radio only listens while BRXEN is low
      if (TIME - lastBeat < half * 7 / 10) bits.push_back(false);  // too fast for this radio: a false bit
      lastBeat = TIME;
      if (high == onRise) bits.push_back(wires[1].high);
    };
    at(TIME + 5000, [this] { turn(); });
  }
  void pullOut() { alive = listening = false; radioHears = nullptr; unplug(); }

  // second = data changes on the first edge of a bit and is read on the second
  bool second() const { return onRise == idleHigh; }
  uint64_t beat(uint64_t t, std::function<void()> put, std::function<void()> read) {
    if (second()) {
      at(t, [=] { clock(!idleHigh); put(); });
      at(t + half, [=] { read(); clock(idleHigh); });
    } else {
      at(t, [=] { put(); });
      at(t + half, [=] { read(); clock(!idleHigh); });
      at(t + 2 * half, [=] { clock(idleHigh); });
    }
    return t + 2 * half;
  }
  void turn() {
    if (!alive) return;
    asked = phase == 0 ? std::vector<uint8_t>{6, 0} : phase == 1 ? std::vector<uint8_t>{6, 0, 0xF6} : std::vector<uint8_t>{6, 1, button};
    if (enableLow) { wires[2].radio = DRIVE_LOW; settle(); }
    uint64_t t = TIME + 60;
    for (size_t i = 0; i < asked.size(); ++i) {
      for (int k = 7; k >= 0; --k) { const int v = asked[i] >> k & 1; t = beat(t, [=] { data(v); }, [=] { if (v && !wires[1].high && g_fiveSeen) ++jammed; }); }
      if (i + 1 < asked.size()) t += byteGap + (jitter ? std::rand() % jitter : 0);
    }
    bits.clear();
    at(t + 3, [this] { data(-1); if (enableLow) { wires[2].radio = LET_GO; settle(); } if (!radioClocks) { wires[0].radio = LET_GO; settle(); listening = true; } });
    const int want = phase == 0 ? 3 : phase == 1 ? 4 : 11;
    if (radioClocks) {
      t += wait;
      for (int i = 0; i < want; ++i) { for (int k = 0; k < 8; ++k) t = beat(t, [] {}, [this] { bits.push_back(wires[1].high); }); t += byteGap; }
      at(t, [this] { finish(); });
    } else {
      at(t + 60000, [this] { listening = false; finish(); });
    }
    at(TIME + everyMs * 1000, [this] { turn(); });
  }
  void finish() {
    if (!alive) return;
    std::vector<uint8_t> got(bits.size() / 8);
    for (size_t i = 0; i < got.size() * 8; ++i) got[i / 8] = (uint8_t)(got[i / 8] << 1 | bits[i]);
    const bool ok = bits.size() % 8 == 0 &&
                    (phase == 0 ? got == std::vector<uint8_t>{0x60, 1, 0x18}
                     : phase == 1 ? got == std::vector<uint8_t>{0x60, 2, 0x18, 0}
                     : got.size() == 11 && (got[0] & 0xFE) == 0x60 && got[1] == 9 && got[2] == 8 && got[3] == 4 && got[8] == 0xFF && got[9] == 0x3F);
    if (ok) { ++good; if (phase < 2) ++phase; else status = got; }
    else if (++bad, phase == 2) phase = 0;
  }
};

static std::string name(const FiveRadio& r) {
  char b[200];
  snprintf(b, sizeof b, "clock rests %s, read on %s, %s clocks, half=%u gap=%u wait=%u%s%s", r.idleHigh ? "high" : "low",
           r.onRise ? "rise" : "fall", r.radioClocks ? "radio" : "changer", r.half, r.byteGap, r.wait,
           r.enableLow ? ", enable low" : "", r.hard ? ", hard-driven" : "");
  return b;
}

static void press(FiveRadio& r, uint8_t b, double ms = 320) { r.button = b; run(ms); r.button = 0; run(250); }

static bool talksTo(FiveRadio& r, bool buttons) {
  const int before = fails;
  const std::string n = name(r);
  g_five = five::Changer(); g_boxClocks = false; g_style = Style(); g_noClock = g_sameHello = 0;
  g_radioSeen = false; memset(g_fights, 0, sizeof g_fights); g_gapUs = GAP_MAX; g_slowestByteUs = 0;
  clashUs = 0; OUT.clear(); PHONE_CALLS.clear();
  r.plugIn();
  for (int i = 0; i < 60 && r.phase < 2; ++i) run(100);
  check(n + ": handshake", r.phase == 2);
  if (r.phase == 2) {
    run(1200);
    check(n + ": radio light", led);
    const int bad = r.bad;
    if (buttons) {
      press(r, 0x06); check(n + ": CD mode plays, got " + PHONE_CALLS, PHONE_CALLS == "play "); PHONE_CALLS.clear();
      check(n + ": status says playing", r.status[0] == 0x61);
      run(3100); check(n + ": clock runs", (r.status[6] & 0x0F) >= 3);
      press(r, 0x26); check(n + ": next, got " + PHONE_CALLS, PHONE_CALLS == "next "); PHONE_CALLS.clear();
      check(n + ": track 2", r.status[7] == 0x02);
      press(r, 0x26); press(r, 0x26); check(n + ": next twice, got " + PHONE_CALLS, PHONE_CALLS == "next next "); PHONE_CALLS.clear();
      press(r, 0x27); check(n + ": previous, got " + PHONE_CALLS, PHONE_CALLS == "previous "); PHONE_CALLS.clear();
      check(n + ": track 3", r.status[7] == 0x03);
      press(r, 0x34); check(n + ": disc 4", r.status[4] == 0xF4 && r.status[7] == 0x01 && PHONE_CALLS.empty());
      press(r, 0x16); check(n + ": CD off pauses, got " + PHONE_CALLS, PHONE_CALLS == "pause "); PHONE_CALLS.clear();
      check(n + ": status says stopped", r.status[0] == 0x60);
    } else {
      run(1500);
    }
    check(n + ": every answer good, " + std::to_string(r.bad - bad) + " bad", r.bad == bad);
    check(n + ": never pulls against the radio, " + std::to_string(clashUs) + " us", clashUs < 200);
    check(n + ": never talks over the radio, " + std::to_string(r.jammed) + " times", r.jammed == 0);
  }
  r.pullOut();
  run(11500);
  check(n + ": light off after unplugging", !led || phone::ready());
  return fails == before;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  unplug();
  setup();
  phone::streaming = true;
  phone::linked = true;
  int kinds = 0, fine = 0;
  for (bool idleHigh : {true, false}) for (bool onRise : {true, false}) for (bool radioClocks : {true, false})
    for (uint32_t half : {10u, 25u, 60u, 200u}) for (bool hard : {false, true}) {
      if (!idleHigh && !radioClocks) continue;  // a clock that rests low cannot be pulled down
      if (hard && !radioClocks) continue;       // a radio that waits for our clock must let go of it
      FiveRadio r;
      r.idleHigh = idleHigh; r.onRise = onRise; r.radioClocks = radioClocks; r.half = half; r.hard = hard;
      r.byteGap = half == 25 ? 0 : half * 4; r.enableLow = half == 60;
      if (half == 200) r.everyMs = 180;
      ++kinds; fine += talksTo(r, half == 25 || half == 60);
    }
  for (uint32_t wait : {1300u, 3000u, 8000u}) for (uint32_t gap : {0u, 300u, 800u}) {
    FiveRadio r; r.wait = wait; r.byteGap = gap; ++kinds; fine += talksTo(r, false);
  }
  for (uint32_t jitter : {150u, 400u}) {        // must settle down, a lost poll now and then is fine
    FiveRadio r; r.jitter = jitter; r.wait = 3000; ++kinds;
    g_five = five::Changer(); g_boxClocks = false; g_gapUs = GAP_MAX; g_slowestByteUs = 0; r.plugIn(); run(5000);
    const int good = r.good, bad = r.bad; run(10000);
    const bool ok = r.phase == 2 && r.good - good >= 95 && r.bad - bad <= 2;
    check("irregular radio, jitter " + std::to_string(jitter) + ": " + std::to_string(r.good - good) + " good, " + std::to_string(r.bad - bad) + " bad", ok);
    fine += ok; r.pullOut(); run(11500);
  }
  stalls = true;
  for (bool radioClocks : {true, false}) { FiveRadio r; r.radioClocks = radioClocks; r.wait = 3000; ++kinds; fine += talksTo(r, true); }
  stalls = false;
  printf("five-wire: %d of %d kinds of radio work\n", fine, kinds);

  { FiveRadio r; r.idleHigh = false; r.radioClocks = false; r.plugIn(); run(6000);
    check("hopeless radio: box stays calm", r.phase == 0 && clashUs < 200 && !said("NOT GO LOW")); r.pullOut(); run(11500); }

  { // Recording a real conversation: exact, and the radio never misses an answer.
    FiveRadio r; g_five = five::Changer(); g_boxClocks = false; g_gapUs = GAP_MAX; g_slowestByteUs = 0;
    r.plugIn(); run(3000); press(r, 0x06);
    const int bad = r.bad; type("record"); press(r, 0x26); run(7000);
    check("a recording does not cost a single answer", r.bad == bad && r.phase == 2);
    check("recording printed", said("REC ") && said("REC END") && !g_rec);
    // Read the recording back like a person would: data at every rising clock edge.
    std::vector<uint8_t> bytes; unsigned acc = 0; int nbits = 0, last = -1; uint64_t clock = 0, prev = 0;
    for (size_t p = OUT.find("REC +"); p != std::string::npos; p = OUT.find('+', p + 1)) {
      unsigned long d; unsigned lv;
      if (sscanf(OUT.c_str() + p + (OUT[p] == 'R' ? 4 : 0), "+%lu:%x", &d, &lv) != 2) continue;
      clock += d;
      if ((lv & 1) && last == 0) { if (clock - prev > 1000) nbits = 0; prev = clock; acc = acc << 1 | (lv >> 1 & 1); if (++nbits == 8) { bytes.push_back((uint8_t)acc); nbits = 0; } }
      last = lv & 1;
    }
    const std::vector<uint8_t> want = {0x06, 0x01, 0x26, 0x61, 0x09, 0x08, 0x04};
    check("the NEXT button can be read from the recording", std::search(bytes.begin(), bytes.end(), want.begin(), want.end()) != bytes.end());
    r.pullOut();
  }

  puts(fails ? "FAILED" : "ALL PASS");
  return fails != 0;
}
