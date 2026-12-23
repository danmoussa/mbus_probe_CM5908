#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define IRAM_ATTR
#define INPUT 1
#define OUTPUT 2
#define INPUT_PULLUP 5
#define CHANGE 3
#define LOW 0
#define HIGH 1
extern uint32_t NOW, GPIOREG;
extern std::string OUT, PHONE_CALLS;
void advance(uint32_t us);            // the test moves time, so the radio can act meanwhile
void pinWritten(int pin, bool high);  // the test sees every output
uint32_t millivolts(int pin);
void hook(int pin, void (*isr)());
inline uint32_t micros() { return NOW; }
inline void delayMicroseconds(uint32_t us) { advance(us); }
inline void pinMode(int p, int m) {
  const bool ear = p == 18 || p == 19 || p == 23 || p == 4 || p == 13;
  if (ear && m == OUTPUT) { puts("FAIL an ear pin was made an output"); exit(1); }
}
inline void digitalWrite(int p, int v) { pinWritten(p, v); }
inline uint32_t analogReadMilliVolts(uint8_t p) { return millivolts(p); }
inline int digitalPinToInterrupt(int p) { return p; }
inline void attachInterrupt(int p, void (*isr)(), int) { hook(p, isr); }
extern bool ISR_OFF;
inline void noInterrupts() { ISR_OFF = true; }
inline void interrupts() { ISR_OFF = false; }
struct S {
  std::string in;
  void begin(int) {}
  void setTxBufferSize(int) {}
  int availableForWrite() { return 2048; }
  int available() { return (int)in.size(); }
  int read() { char c = in[0]; in.erase(0, 1); return c; }
  void println(const char* s) { OUT += s; OUT += "\n"; }
  void printf(const char* f, ...) {
    char b[400];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    OUT += b;
  }
};
extern S Serial;
