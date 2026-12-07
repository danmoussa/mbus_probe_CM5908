/*
  mbus_probe.ino  -  ESP32 probe / sniffer / responder for the BMW E30 Alpine CM5908
                     CD-changer bus (Alpine M-Bus style: single wire, ~10 V idle on aftermarket
                     Alpine - may be ~5 V on BMW units, both handled here,
                     pulled low by open collector, 0 = ~0.6 ms low, 1 = ~1.8 ms low,
                     bit period ~3 ms, nibbles, address 1 = radio, 9 = changer,
                     last nibble = XOR of all other nibbles + 1).

  Board: classic ESP32 DevKit (ESP32-WROOM). Serial monitor: 115200 baud.

  ---------------------------------------------------------------------------
  WIRING  (P = the one probe wire you move between socket pins)
  ---------------------------------------------------------------------------
  NEVER connect a radio pin directly to an ESP32 pin.

  Voltage sense (shows the volts on each pin, safe up to ~36 V):
      P ──[100k]──┬── GPIO34
                  └──[10k]── GND

  Receive (Q1 = 2N3904, makes a safe 3.3 V copy of the bus, inverted):
      P ──[22k]──┬── Q1 base
                 └──[10k]── GND
      Q1 emitter ── GND
      Q1 collector ──┬── GPIO27
                     └──[10k]── 3V3

  Transmit (Q2 = 2N3904, pulls the bus low; disabled until the bus is confirmed):
      GPIO25 ──[1k]──┬── Q2 base
                     └──[10k]── GND
      Q2 emitter ── GND
      Q2 collector ──[100R]── P

  Ground:  ESP32 GND ── radio ground (the black ground wire of the radio's
           power harness / chassis - not a guessed socket pin).

  ---------------------------------------------------------------------------
  OPTIONAL: ALL 13 SOCKET PINS AT ONCE (autoscan) - CD74HC4067 16-ch mux board
  ---------------------------------------------------------------------------
  For EACH socket pin n = 1..13:
      socket pin n ──[47k]──┬── mux channel C(n-1)     (pin 1 -> C0 ... pin 13 -> C12)
                            └──[4.7k]── GND
  Mux board:  VCC -> 3V3,  GND -> GND,  EN -> GND,
              S0 -> GPIO16, S1 -> GPIO17, S2 -> GPIO18, S3 -> GPIO19,
              SIG -> GPIO35
  Each divider loads a pin with ~52k only, and 14.4 V becomes ~1.3 V at the mux.
  The mux is measurement only: once autoscan names the bus pin, run the
  single probe wire P (receive/transmit circuit above) to that pin.

  ---------------------------------------------------------------------------
  SERIAL COMMANDS (type and press Enter)
  ---------------------------------------------------------------------------
    autoscan      all 13 pins at once through the mux board: volts + pulses, every second
    scan          print volts + pulse activity twice a second (move P pin to pin)
    sniff         decode and print packets (default)
    auto on/off   auto-reply 982 to every ping (18A)
    send 982      transmit hex digits exactly as typed
    sendc 98      transmit hex digits and append the checksum nibble
    delay 10      reply delay after a ping, in ms (default 10)
    widths on/off print the raw low-pulse widths of each packet
    force         allow transmit even if the bus is not confirmed (careful)
    status        show settings
    help          this list
*/

#include <Arduino.h>
#include "soc/gpio_reg.h"

// ---------------- pins ----------------
const int PIN_RX  = 27;   // Q1 collector (HIGH = bus is pulled low)
const int PIN_TX  = 25;   // Q2 base via 1k (HIGH = pull bus low)
const int PIN_ADC = 34;   // 100k/10k divider
const int PIN_LED = 2;    // on-board LED on most DevKits

const float DIVIDER = 11.0f;  // (100k + 10k) / 10k

// ---------------- timing (microseconds) ----------------
const uint32_t T_ZERO      = 600;
const uint32_t T_ONE       = 1800;
const uint32_t T_BIT       = 3000;
const uint32_t T_THRESHOLD = 1200;   // low pulse shorter than this = 0
const uint32_t T_MIN_PULSE = 200;    // shorter = glitch
const uint32_t T_MAX_PULSE = 3500;   // longer = not a data bit
const uint32_t T_END       = 4000;   // bus idle this long after a pulse = end of packet

// ---------------- receive state (shared with ISR) ----------------
const int MAX_BITS = 128;
volatile uint32_t lowStart    = 0;
volatile uint32_t lastRelease = 0;
volatile bool     inLow       = false;
volatile bool     txActive    = false;
volatile uint8_t  bitBuf[MAX_BITS];
volatile uint16_t widthBuf[MAX_BITS];
volatile uint16_t bitCount    = 0;
volatile uint32_t pulseTotal  = 0;
volatile uint32_t glitchTotal = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// ---------------- settings / status ----------------
enum Mode { MODE_SNIFF, MODE_SCAN, MODE_AUTOSCAN };
Mode     mode          = MODE_SNIFF;
bool     autoReply     = false;
bool     showWidths    = false;
bool     forceTx       = false;
bool     busConfirmed  = false;
uint32_t replyDelayMs  = 10;
float    lastIdleVolts = 0;
uint32_t packetsOk     = 0;
uint32_t packetsBad    = 0;

// ---------------- ISR ----------------
void IRAM_ATTR onEdge() {
  uint32_t now = micros();
  bool busLow = (REG_READ(GPIO_IN_REG) >> PIN_RX) & 1;   // inverted by Q1
  if (busLow) {
    lowStart = now;
    inLow = true;
    return;
  }
  if (!inLow) return;
  inLow = false;
  lastRelease = now;
  if (txActive) return;                     // ignore our own transmission
  uint32_t w = now - lowStart;
  portENTER_CRITICAL_ISR(&mux);
  if (w < T_MIN_PULSE || w > T_MAX_PULSE) {
    glitchTotal++;
  } else {
    pulseTotal++;
    if (bitCount < MAX_BITS) {
      bitBuf[bitCount]   = (w > T_THRESHOLD) ? 1 : 0;
      widthBuf[bitCount] = (uint16_t)w;
      bitCount++;
    }
  }
  portEXIT_CRITICAL_ISR(&mux);
}

// ---------------- helpers ----------------
float readVolts() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_ADC);
  return (sum / 16.0f) * DIVIDER / 1000.0f;
}

uint8_t checksumOf(const uint8_t *nib, int n) {   // XOR of nibbles, +1, wrap
  uint8_t x = 0;
  for (int i = 0; i < n; i++) x ^= nib[i];
  return (x + 1) & 0x0F;
}

String toHex(const uint8_t *nib, int n) {
  String s;
  for (int i = 0; i < n; i++) s += "0123456789ABCDEF"[nib[i] & 0x0F];
  return s;
}

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

void printTime() {
  Serial.printf("[%9.3f s] ", millis() / 1000.0f);
}

// ---------------- transmit ----------------
void sendNibbles(const uint8_t *nib, int n) {
  if (!busConfirmed && !forceTx) {
    Serial.println("TX blocked: bus not confirmed yet (need a valid packet on a 4-13 V line). Type 'force' to override.");
    return;
  }
  txActive = true;
  for (int i = 0; i < n; i++) {
    for (int b = 3; b >= 0; b--) {                 // MSB first
      bool one = (nib[i] >> b) & 1;
      uint32_t t0 = micros();
      digitalWrite(PIN_TX, HIGH);                  // pull bus low
      while (micros() - t0 < (one ? T_ONE : T_ZERO)) {}
      digitalWrite(PIN_TX, LOW);                   // release
      while (micros() - t0 < T_BIT) {}
    }
  }
  delayMicroseconds(500);
  txActive = false;
  portENTER_CRITICAL(&mux);
  bitCount = 0;
  portEXIT_CRITICAL(&mux);
  printTime();
  Serial.printf("TX %s\n", toHex(nib, n).c_str());
}

bool sendHexString(String hex, bool addChecksum) {
  hex.trim();
  uint8_t nib[34];
  int n = 0;
  for (unsigned i = 0; i < hex.length() && n < 32; i++) {
    int v = hexVal(hex[i]);
    if (v < 0) { Serial.printf("Bad hex digit '%c'\n", hex[i]); return false; }
    nib[n++] = v;
  }
  if (n == 0) { Serial.println("Nothing to send."); return false; }
  if (addChecksum) { nib[n] = checksumOf(nib, n); n++; }
  sendNibbles(nib, n);
  return true;
}

// ---------------- packet handling ----------------
void handlePacket(const uint8_t *bits, const uint16_t *widths, int nbits) {
  digitalWrite(PIN_LED, HIGH);
  printTime();

  if (nbits % 4 != 0) {
    Serial.printf("RX %d bits (not a multiple of 4): ", nbits);
    for (int i = 0; i < nbits; i++) Serial.print(bits[i]);
    Serial.println();
    packetsBad++;
  } else {
    int n = nbits / 4;
    uint8_t msb[32], lsb[32];
    for (int i = 0; i < n && i < 32; i++) {
      uint8_t m = 0, l = 0;
      for (int b = 0; b < 4; b++) {
        m = (m << 1) | bits[i * 4 + b];
        l |= bits[i * 4 + b] << b;
      }
      msb[i] = m; lsb[i] = l;
    }
    bool okMsb = n >= 2 && checksumOf(msb, n - 1) == msb[n - 1];
    bool okLsb = n >= 2 && checksumOf(lsb, n - 1) == lsb[n - 1];
    String hex = toHex(msb, n);

    if (okMsb) {
      const char *who = msb[0] == 1 ? "radio" : (msb[0] == 9 ? "changer" : "unknown");
      Serial.printf("RX %-16s checksum OK   from %s", hex.c_str(), who);
      if (hex == "18A") Serial.print("   <- PING");
      Serial.println();
      packetsOk++;
      if (lastIdleVolts > 4.0f && lastIdleVolts < 13.0f && !busConfirmed) {
        busConfirmed = true;
        Serial.println(">>> Bus confirmed on this pin. Transmit is now allowed.");
      }
    } else if (okLsb) {
      Serial.printf("RX %-16s checksum OK only with LSB-first bit order (raw MSB view: %s)\n",
                    toHex(lsb, n).c_str(), hex.c_str());
      packetsOk++;
    } else {
      Serial.printf("RX %-16s checksum FAIL (%d bits)\n", hex.c_str(), nbits);
      packetsBad++;
    }

    if (autoReply && okMsb && hex == "18A") {
      delay(replyDelayMs);
      sendHexString("982", false);
    }
  }

  if (showWidths) {
    Serial.print("    widths us:");
    for (int i = 0; i < nbits; i++) Serial.printf(" %u", widths[i]);
    Serial.println();
  }
  digitalWrite(PIN_LED, LOW);
}

void checkForPacket() {
  uint8_t  bits[MAX_BITS];
  uint16_t widths[MAX_BITS];
  int n = 0;
  portENTER_CRITICAL(&mux);
  if (bitCount > 0 && !inLow && (micros() - lastRelease) > T_END) {
    n = bitCount;
    for (int i = 0; i < n; i++) { bits[i] = bitBuf[i]; widths[i] = widthBuf[i]; }
    bitCount = 0;
  }
  portEXIT_CRITICAL(&mux);
  if (n > 0) handlePacket(bits, widths, n);
}


// ---------------- 13-pin autoscan through CD74HC4067 ----------------
const int   MUX_S[4]     = {16, 17, 18, 19};
const int   PIN_MUX_SIG  = 35;
const int   SOCKET_PINS  = 13;
const float MUX_DIVIDER  = (47.0f + 4.7f) / 4.7f;   // = 11.0

void muxSelect(int ch) {
  for (int i = 0; i < 4; i++) digitalWrite(MUX_S[i], (ch >> i) & 1);
}

const char *classify(float v, uint32_t dips) {
  if (dips >= 2 && v > 4.0f && v < 13.0f) return "DATA PULSES  <== BUS";
  if (v < 0.5f)                           return "~0 V: ground or unused (check continuity, radio OFF)";
  if (v >= 11.5f)                         return "12-14 V steady: power / ACC";
  if (v > 7.0f)                           return "~10 V idle: bus candidate (cycle power / press CD)";
  if (v > 4.3f && v < 5.7f)               return "~5 V steady: power-on / control line or 5 V bus";
  return "low steady: audio bias or logic";
}

void autoScanWindow(uint32_t windowMs) {
  uint32_t sum[SOCKET_PINS] = {0}, n[SOCKET_PINS] = {0};
  uint32_t dips[SOCKET_PINS] = {0}, lowSamples[SOCKET_PINS] = {0};
  uint16_t hi[SOCKET_PINS] = {0};
  bool     low[SOCKET_PINS] = {false};

  uint32_t t0 = millis();
  while (millis() - t0 < windowMs) {
    for (int ch = 0; ch < SOCKET_PINS; ch++) {
      muxSelect(ch);
      delayMicroseconds(4);
      analogRead(PIN_MUX_SIG);                       // throw away first read (settling)
      uint16_t v = analogRead(PIN_MUX_SIG);
      sum[ch] += v; n[ch]++;
      if (v > hi[ch]) hi[ch] = v;
      if (hi[ch] > 300) {                            // line sits above ~2.5 V: watch for dips
        bool isLow = v < hi[ch] / 2;
        if (isLow && !low[ch]) dips[ch]++;
        if (isLow) lowSamples[ch]++;
        low[ch] = isLow;
      }
    }
  }

  Serial.println("\npin   volts   pulses  ~low ms   verdict");
  for (int ch = 0; ch < SOCKET_PINS; ch++) {
    muxSelect(ch);
    delayMicroseconds(20);
    analogReadMilliVolts(PIN_MUX_SIG);
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_MUX_SIG);
    float volts = (mv / 8.0f) * MUX_DIVIDER / 1000.0f;
    float samplePeriodMs = n[ch] ? (float)windowMs / n[ch] : 0;
    float lowMs = dips[ch] ? (lowSamples[ch] * samplePeriodMs) / dips[ch] : 0;
    Serial.printf("%2d   %6.2f   %5lu   %6.2f    %s\n", ch + 1, volts,
                  (unsigned long)dips[ch], lowMs, classify(volts, dips[ch]));
  }
  Serial.printf("(each pin sampled every ~%.0f us; 'volts' is the average)\n",
                n[0] ? windowMs * 1000.0f / n[0] : 0.0f);
}

// ---------------- scan mode ----------------
void scanTick() {
  static uint32_t lastTick = 0, lastPulses = 0, lastGlitches = 0;
  if (millis() - lastTick < 500) return;
  lastTick = millis();

  float v = readVolts();
  uint32_t p = pulseTotal, g = glitchTotal;
  uint32_t dp = p - lastPulses, dg = g - lastGlitches;
  lastPulses = p; lastGlitches = g;

  const char *verdict;
  if (v < 0.5f)                      verdict = "~0 V: ground, unused, or line off";
  else if (dp > 0 && v > 4.0f && v < 13.0f) verdict = "DATA PULSES ON THIS PIN  <== THIS IS THE BUS";
  else if (v > 7.0f && v < 11.5f)    verdict = "~10 V idle: bus candidate - cycle radio power / press CD";
  else if (v >= 11.5f)               verdict = "12-14 V steady: battery / ACC power line";
  else if (v > 4.3f && v < 5.7f)     verdict = "~5 V steady: changer power-on / control line, or a 5 V bus - press CD / cycle power to check";
  else                               verdict = "low/medium voltage: audio, bias or logic line";

  Serial.printf("V=%5.2f  pulses=%3lu  glitches=%3lu   %s\n", v, (unsigned long)dp, (unsigned long)dg, verdict);
}

// ---------------- serial commands ----------------
void printHelp() {
  Serial.println(
    "Commands: autoscan | scan | sniff | auto on | auto off | send <hex> | sendc <hex> |\n"
    "          delay <ms> | widths on | widths off | force | status | help");
}

void printStatus() {
  Serial.printf("mode=%s auto=%s delay=%lums widths=%s busConfirmed=%s force=%s idleV=%.2f ok=%lu bad=%lu\n",
                mode == MODE_SCAN ? "scan" : (mode == MODE_AUTOSCAN ? "autoscan" : "sniff"), autoReply ? "on" : "off",
                (unsigned long)replyDelayMs, showWidths ? "on" : "off",
                busConfirmed ? "yes" : "no", forceTx ? "yes" : "no", lastIdleVolts,
                (unsigned long)packetsOk, (unsigned long)packetsBad);
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;
  String lc = cmd; lc.toLowerCase();

  if (lc == "autoscan")        { mode = MODE_AUTOSCAN; Serial.println("Autoscan: all 13 pins via mux, once per second. Cycle radio power / press CD."); }
  else if (lc == "scan")       { mode = MODE_SCAN;  Serial.println("Scan mode: move the probe pin to pin."); }
  else if (lc == "sniff")      { mode = MODE_SNIFF; Serial.println("Sniff mode."); }
  else if (lc == "auto on")    { autoReply = true;  Serial.println("Auto-reply 982 to pings: ON"); }
  else if (lc == "auto off")   { autoReply = false; Serial.println("Auto-reply: OFF"); }
  else if (lc == "widths on")  { showWidths = true;  Serial.println("Pulse widths: ON"); }
  else if (lc == "widths off") { showWidths = false; Serial.println("Pulse widths: OFF"); }
  else if (lc == "force")      { forceTx = true; Serial.println("Transmit forced ON. Only do this with the probe on the bus pin!"); }
  else if (lc == "status")     printStatus();
  else if (lc == "help")       printHelp();
  else if (lc.startsWith("delay "))  { replyDelayMs = cmd.substring(6).toInt(); Serial.printf("Reply delay = %lu ms\n", (unsigned long)replyDelayMs); }
  else if (lc.startsWith("sendc "))  sendHexString(cmd.substring(6), true);
  else if (lc.startsWith("send "))   sendHexString(cmd.substring(5), false);
  else { Serial.printf("Unknown command: %s\n", cmd.c_str()); printHelp(); }
}

void pollSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') { handleCommand(line); line = ""; }
    else if (line.length() < 64) line += c;
  }
}

// ---------------- idle voltage tracking ----------------
void trackIdleVolts() {
  static uint32_t last = 0;
  if (millis() - last < 200) return;
  last = millis();
  if (!inLow && (micros() - lastRelease) > 50000) lastIdleVolts = readVolts();   // only when quiet
}

// ---------------- setup / loop ----------------
void setup() {
  pinMode(PIN_TX, OUTPUT);
  digitalWrite(PIN_TX, LOW);          // never pull the bus at boot
  pinMode(PIN_LED, OUTPUT);
  for (int i = 0; i < 4; i++) pinMode(MUX_S[i], OUTPUT);
  pinMode(PIN_RX, INPUT_PULLUP);      // external 10k to 3V3 does the real work
  analogReadResolution(12);

  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== CM5908 M-Bus probe ===");
  printHelp();
  Serial.println("Starting in sniff mode. Type 'autoscan' (mux board) or 'scan' (single probe) to find the bus pin.");

  attachInterrupt(digitalPinToInterrupt(PIN_RX), onEdge, CHANGE);
}

void loop() {
  pollSerial();
  trackIdleVolts();
  checkForPacket();
  if (mode == MODE_SCAN) scanTick();
  if (mode == MODE_AUTOSCAN) autoScanWindow(1000);
}
