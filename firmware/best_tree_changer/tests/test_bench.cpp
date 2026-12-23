// What happens on the bench: the test command, wiring mistakes, 12 V in the wrong place,
// the voltage eyes and the recorder.
#include "sim.h"
#include "../best_tree_changer.ino"

static void testResistors(bool in) { for (Wire5& w : wires) w.pullup = in; settle(); }
static std::string runTest() { type("test"); return OUT; }
static bool has(const std::string& s, const std::string& x) { return s.find(x) != std::string::npos; }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  unplug();
  setup();
  run(3000);
  check("quiet with nothing connected\n" + OUT, !said("MBUS TX") && !said("MBUS RX") && !said("FIVE") && !said("NOT GO LOW") && said("pin 12 radio power: 0.0 V"));

  // A good build, with and without its test resistors
  std::string t = runTest();
  check("no test resistors", has(t, "0 of 5 PASS") && has(t, "Is the 470 ohm to 5V in?"));
  testResistors(true); run(2500);
  t = runTest();
  check("good build passes\n" + t, has(t, "5 of 5 PASS. Now take the five 470 ohm out."));
  OUT.clear(); run(1500);
  check("the test leaves no junk messages\n" + OUT, !said("MBUS RX") && !said("FIVE"));

  // Mistakes
  for (int i = 0; i < 5; ++i) {
    wires[i].pullup = false; settle();
    t = runTest();
    check("wire " + std::to_string(i + 1) + " without its resistor", has(t, "4 of 5 PASS") && !has(t, "take the five"));
    wires[i].pullup = true; wires[i].deadMouth = true; settle();
    t = runTest();
    check("wire " + std::to_string(i + 1) + " with a dead mouth", has(t, "4 of 5 PASS") && has(t, "Mouth transistor backwards"));
    wires[i].deadMouth = false; settle();
  }
  for (int i = 0; i < 5; ++i)
    for (int j = i + 1; j < 5; ++j) {
      wires[j].group = i; settle();
      t = runTest();
      check("wires " + std::to_string(i + 1) + " and " + std::to_string(j + 1) + " touching\n" + t,
            has(t, "3 of 5 PASS") && has(t, "TOUCHES wire " + std::to_string(j + 1)) && has(t, "TOUCHES wire " + std::to_string(i + 1)));
      wires[j].group = j; settle();
    }
  for (int pin : {36, 34, 35}) {
    volts[pin] = 4.5;                          // a 5 V test resistor leaks in through a touching wire
    t = runTest();
    check("a voltage eye that touches a bus wire\n" + t, has(t, "touches another wire") && !has(t, "take the five"));
    volts[pin] = 0;
  }

  // Every wire carries 12 V instead of a signal. The box must notice and let go, at once.
  for (int i = 0; i < 5; ++i) {
    unplug(); testResistors(true); wires[i].supply = true; wires[i].radio = DRIVE_HIGH; settle();
    type("tx on"); clashUs = 0; OUT.clear();
    run(20000);
    type("hold " + std::to_string(i + 1)); run(5);
    check("12 V on wire " + std::to_string(i + 1) + ": lets go within " + std::to_string(clashUs) + " us", clashUs < 450 && g_held < 0);  // three tries of 0.1 ms, then never again
    if (i == W_DATA || i == W_SRQ) check("says which wire is wrong", g_fights[i] >= 3);
  }

  // Voltage eyes
  unplug(); type("tx on"); run(1000); phone::linked = true; PHONE_CALLS.clear(); OUT.clear();
  volts[36] = volts[34] = 12.4; run(500);
  check("radio power seen", said("PIN 12 radio power: ON (12.4 V)") && said("PIN 7 constant 12 V: ON"));
  volts[35] = 11.8; run(500);
  check("CD Mode ON plays, got " + PHONE_CALLS, PHONE_CALLS == "play "); PHONE_CALLS.clear();
  volts[35] = 4.5; run(500); check("half way changes nothing", PHONE_CALLS.empty());
  volts[35] = 0; run(500); check("CD Mode OFF pauses, got " + PHONE_CALLS, PHONE_CALLS == "pause "); PHONE_CALLS.clear();
  for (Wire5& w : wires) w.pullup = true;
  wires[0].pullup = false; settle(); run(100);
  type("stats"); check("tells which wire needs the spare resistor\n" + OUT, said("pin 1 CLOCK ear GPIO18 mouth GPIO32 now LOW  changes=") && said("rests LOW: add the spare 10k"));
  g_radioSeen = true; g_lastRadioUs = TIME; volts[35] = 12; run(500);
  check("bus messages win over pin 13", PHONE_CALLS.empty()); g_radioSeen = false;
  volts[34] = 0; run(500); check("radio off pauses, got " + PHONE_CALLS, PHONE_CALLS == "pause ");

  // Recorder: keeps every change with its time.
  unplug(); run(12000); type("tx off"); for (Wire5& w : wires) w.pullup = true; settle(); run(100);
  type("record"); check("recording starts", said("RECORDING for 6 seconds"));
  const uint64_t t0 = TIME;
  std::vector<std::pair<uint64_t, int>> truth;
  for (int i = 0; i < 40; ++i) {
    const int w = i % 5;
    at(t0 + 1000 + i * 700, [w, &truth] { wires[w].radio = wires[w].radio == DRIVE_LOW ? LET_GO : DRIVE_LOW; settle();
      int lv = 0; for (int k = 0; k < 5; ++k) lv |= wires[k].high << k; truth.push_back({TIME, lv}); });
  }
  OUT.clear(); run(6500);
  check("recording ends", said("REC 40 changes") && said("REC END") && !g_rec);
  std::vector<std::pair<uint64_t, int>> got; uint64_t clock = 0;
  for (size_t p = 0; (p = OUT.find('+', p)) != std::string::npos; ++p) { unsigned long d; unsigned lv; if (sscanf(OUT.c_str() + p, "+%lu:%x", &d, &lv) == 2) got.push_back({clock += d, (int)lv}); }
  bool same = got.size() == truth.size();
  for (size_t i = 0; same && i < got.size(); ++i) same = got[i].first == truth[i].first - truth[0].first && got[i].second == truth[i].second;
  check("recording is exact, " + std::to_string(got.size()) + " changes", same);

  // Commands
  type("hold 3"); run(5); check("hold pulls pin 3 low", !wires[2].high); type("free"); run(5); check("free lets go", wires[2].high);
  type("tx off"); OUT.clear(); run(5000); check("tx off is silent", !said("MBUS TX 9") && wires[4].high); type("tx on");
  type("line 4"); check("line", g_hear == 3 && g_talk == 3); type("talk 3"); check("talk", g_hear == 3 && g_talk == 2); type("line 2");
  type("clock box"); check("clock box", g_boxClocks); type("clock radio"); check("clock radio", !g_boxClocks);
  type("gap 300"); check("gap", g_gapUs == 300); type("gap 1000"); type("nonsense"); check("help", said("commands: test"));
  type("line 9"); check("bad number shows help", said("commands: test") && g_hear == 1);

  puts(fails ? "FAILED" : "ALL PASS");
  return fails != 0;
}
