// A simulated 13-pin port. The radio can drive a wire, or pull it up and let the box pull
// it down. Wires can touch each other. The box's interrupts run a few microseconds late,
// like on the real chip.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "Arduino.h"

uint64_t TIME = 100000;
uint32_t NOW = 100000, GPIOREG = 0xFFFFFFFF;
std::string OUT, PHONE_CALLS;
bool ISR_OFF = false;
S Serial;

enum Drive { LET_GO, DRIVE_LOW, DRIVE_HIGH };
struct Wire5 { Drive radio = LET_GO; bool pullup = false, supply = false, box = false, high = false, deadMouth = false; int group = 0; };
static Wire5 wires[5];
static const int EAR_PIN[5] = {18, 19, 23, 4, 13}, MOUTH_PIN[5] = {32, 27, 33, 16, 17};
static double volts[40];
static void (*isrs[40])();
static bool isrWaiting[5], led;
static uint32_t isrLate = 4;
static uint64_t clashSince = 0, clashUs = 0;     // box pulls low while the radio drives high
static std::multimap<uint64_t, std::function<void()>> todo;
static std::function<void(int, bool)> radioHears;
static uint32_t stepUs = 20;
static bool stalls = false;
static int fails = 0;

static void at(uint64_t t, std::function<void()> f) { todo.emplace(t, std::move(f)); }

static void settle() {
  bool clash = false, changed[5] = {false};
  for (int i = 0; i < 5; ++i) {
    bool low = false, up = false, supply = false;
    for (int j = 0; j < 5; ++j)
      if (wires[j].group == wires[i].group) {
        low |= (wires[j].box && !wires[j].deadMouth) || wires[j].radio == DRIVE_LOW;
        up |= wires[j].pullup || wires[j].radio == DRIVE_HIGH;
        supply |= wires[j].supply;
      }
    clash |= wires[i].box && wires[i].radio == DRIVE_HIGH;
    const bool high = supply || (!low && up);
    changed[i] = high != wires[i].high;
    wires[i].high = high;
    const uint32_t bit = 1u << EAR_PIN[i];
    GPIOREG = high ? GPIOREG & ~bit : GPIOREG | bit;  // the ear inverts
  }
  if (clash && !clashSince) clashSince = TIME;
  if (!clash && clashSince) { clashUs += TIME - clashSince; clashSince = 0; }
  for (int i = 0; i < 5; ++i)
    if (changed[i]) {
      if (isrs[EAR_PIN[i]] && !isrWaiting[i]) {
        isrWaiting[i] = true;
        at(TIME + isrLate, [i] { isrWaiting[i] = false; isrs[EAR_PIN[i]](); });
      }
      if (radioHears) radioHears(i, wires[i].high);
    }
}
void hook(int pin, void (*isr)()) { isrs[pin] = isr; }
uint32_t millivolts(int pin) { return (uint32_t)std::max(142.0, volts[pin] / 5.7 * 1000); }  // the real one never reads 0
void pinWritten(int pin, bool high) {
  for (int i = 0; i < 5; ++i) if (pin == MOUTH_PIN[i]) { wires[i].box = high; settle(); return; }
  if (pin == 2) { led = high; return; }
  if (pin != 21) { printf("FAIL wrote to GPIO%d\n", pin); exit(1); }
}
void advance(uint32_t us) {
  const uint64_t end = TIME + us;
  while (!todo.empty() && todo.begin()->first <= end) {
    auto it = todo.begin();
    TIME = std::max(TIME, it->first);
    NOW = (uint32_t)TIME;
    auto f = std::move(it->second);
    todo.erase(it);
    f();
  }
  TIME = end;
  NOW = (uint32_t)TIME;
}
void loop();
static void step() {
  advance(stalls ? stepUs + (std::rand() % 60 ? std::rand() % 40 : std::rand() % 700) : stepUs);
  loop();
}
static void run(double ms) { for (const uint64_t end = TIME + (uint64_t)(ms * 1000); TIME < end;) step(); }

static void check(const std::string& what, bool ok) { if (!ok) { printf("FAIL %s\n", what.c_str()); ++fails; } }
static bool said(const std::string& s) { return OUT.find(s) != std::string::npos; }
[[maybe_unused]] static void type(const std::string& s) { OUT.clear(); Serial.in += s + "\n"; step(); }
static void unplug() {
  for (int i = 0; i < 5; ++i) {
    Wire5& w = wires[i];
    w.radio = LET_GO;
    w.pullup = w.supply = w.deadMouth = false;
    w.group = i;
  }
  volts[36] = volts[34] = volts[35] = 0;
  settle();
}
