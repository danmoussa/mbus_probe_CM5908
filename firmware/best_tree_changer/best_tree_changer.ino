// best_tree_changer - an "I am a CD changer" signal for the 13-pin changer port.
// Board: classic ESP32 DevKit (WROOM).
//
// Two builds, chosen by SHORT_BUILD below:
//   1  short: a DROK Bluetooth board plays the music, the ESP32 only talks to the
//      radio on pin 2. No extra library. Wiring: BUILD.md
//   0  full: the ESP32 receives Bluetooth itself, plays it through a PCM5102A and
//      listens on all five bus wires. Wiring: BUILD_FULL.md
//
// Alpine M-Bus uses one data wire, which this puts on pin 2 (BDATA):
//   - until the radio speaks, announce ourselves every 2 s (9F000061, then 982)
//   - then answer it like a changer: ping 18A -> 982, play -> playing status, ...
//   - when the radio goes away, go quiet and start announcing again
// The ESP32 only ever pulls pin 2 low through a transistor, never high.
// Pins 1, 3, 4 and 5 are listen only. Wiring and reasons are in README.md.
//
// Full build wiring. The short build uses only pin 2, pin 6 and the audio pins.
//   Best tree pin   Wire                  Signal          ESP32
//   1               5-wire green          Clock (BSCK)    GPIO18  via transistor
//   2               5-wire yellow         BDATA           GPIO19  via transistor (listen)
//                                                         GPIO27  via transistor (talk)
//   3               5-wire brown          BRXEN           GPIO23  via transistor
//   4               5-wire white          BRST            GPIO4   via transistor
//   5               5-wire gray           BSRQ            GPIO13  via transistor
//   6               5-wire braid          Data ground     GND
//   12              blue green            Switched +12 V  GPIO34  via 47k/10k divider
//   13              blue yellow           CD Mode ON      GPIO35  via 47k/10k divider
//   10, 11, 8       gray 2-wire           Audio R, L, gnd from the DAC, via transformers
//
// Each transistor stage inverts, so this code reads GPIO LOW as bus HIGH.
//
// Serial, 115200 baud. Commands: test, tx on|off, announce, line <1-5>,
//                       gap <us>, lines on|off, stats, help
//
// Clocked message names come from https://maakbaas.com/logs/from-idea-to-prototype/
// (a different BMW radio, Philips PH7850). They are hints until a capture from
// this radio confirms them. M-Bus replies follow recordings of a 7525R radio with a
// 5960 changer (see mbus_core.h), not this radio.

#ifndef SHORT_BUILD
#define SHORT_BUILD 1
#endif

#include <Arduino.h>
#if !SHORT_BUILD
#include "BluetoothA2DPSink.h"
#include "ESP_I2S.h"
#endif
#include "esp_timer.h"
#include "mbus_core.h"
#include "soc/gpio_reg.h"

constexpr int PIN_CLK = 18, PIN_DATA = 19, PIN_RXEN = 23, PIN_RST = 4, PIN_SRQ = 13;
constexpr int BUS_PINS[5] = {PIN_CLK, PIN_DATA, PIN_RXEN, PIN_RST, PIN_SRQ};
const char* const BUS_NAMES[5] = {"CLOCK", "BDATA", "BRXEN", "BRST", "BSRQ"};
enum : uint8_t { B_CLK = 1, B_DATA = 2, B_RXEN = 4, B_RST = 8, B_SRQ = 16 };

constexpr int PIN_BUS_TX = 27;                        // HIGH = pull the bus wire low
constexpr int PIN_LED = 2;                            // short: radio heard. full: phone connected
#if !SHORT_BUILD
constexpr int PIN_SW12 = 34, PIN_CDMODE = 35;         // 0-15 V through 47k/10k
constexpr int PIN_I2S_BCK = 26, PIN_I2S_WS = 25, PIN_I2S_DIN = 22;
constexpr int PIN_DAC_XSMT = 21;                      // LOW = DAC muted
const char* const BT_NAME = "E30 Changer";
#endif

constexpr size_t MAX_BYTES = 32;

struct BitStream {  // MSB first
  uint8_t b[MAX_BYTES];
  uint16_t bits = 0;
  void clear() { bits = 0; }
  void push(bool v) {
    if (bits >= MAX_BYTES * 8) return;
    uint8_t& x = b[bits / 8];
    if (bits % 8 == 0) x = 0;
    if (v) x |= 0x80 >> (bits % 8);
    ++bits;
  }
  size_t size() const { return bits / 8; }
};

struct Message {
  BitStream rise, fall;      // data sampled at each clock edge
  uint32_t startUs = 0, lastUs = 0, lastRiseUs = 0, minPeriodUs = 0;
  uint8_t startLevels = 0;
  bool open = false;
  void begin(uint32_t t, uint8_t levels) {
    rise.clear(); fall.clear();
    startUs = t; lastRiseUs = 0; minPeriodUs = 0; startLevels = levels; open = true;
  }
};

struct Edge { uint32_t t; uint8_t levels; };

constexpr uint32_t RING = 4096;  // power of two
static volatile Edge g_ring[RING];
static volatile uint32_t g_head = 0, g_tail = 0, g_dropped = 0;

static Message g_msg;
static uint32_t g_gapUs = 1000;   // quiet clock longer than this ends a message
static bool g_showLines = true;
static uint8_t g_levels = 0;
static uint32_t g_messages = 0, g_edges[5] = {0};
static char g_line[32];
static size_t g_lineLen = 0;

static int g_lastAction = -1;

static mbus::Changer g_changer;
static mbus::Decoder g_dec[5];          // one per bus line, to find where M-Bus lives
static uint64_t g_lowStart[5] = {0};
static uint64_t g_lastClockUs = 0, g_lastTalkEdgeUs = 0, g_lastAnnounceUs = 0;
static uint64_t g_lastRadioUs = 0;      // last valid M-Bus message from the radio
static int g_talkLine = 1;              // index into BUS_PINS: 1 = pin 2, BDATA
static bool g_txOn = true, g_radioSeen = false;
static uint32_t g_txCount = 0, g_txBlocked = 0;

// ---- Phone side ----
namespace phone {
#if SHORT_BUILD
// The DROK board has the phone and the ESP32 cannot reach it, so radio buttons are
// only logged. "playing" is always true: once the radio picks CD, we report playing.
static void begin() {}
static bool ready() { return true; }
static bool playing() { return true; }
static void play() { Serial.println("RADIO BUTTON: play"); }
static void pause() { Serial.println("RADIO BUTTON: pause or stop"); }
static void next() { Serial.println("RADIO BUTTON: next"); }
static void previous() { Serial.println("RADIO BUTTON: previous"); }
#else
static I2SClass i2s;
static BluetoothA2DPSink a2dp(i2s);
static volatile bool linked = false;
static volatile bool streaming = false;

static void onConnection(esp_a2d_connection_state_t state, void*) {
  linked = state == ESP_A2D_CONNECTION_STATE_CONNECTED;
  if (!linked) {
    streaming = false;
    digitalWrite(PIN_DAC_XSMT, LOW);
  }
}

static void onAudioState(esp_a2d_audio_state_t state, void*) {
  streaming = state == ESP_A2D_AUDIO_STATE_STARTED;
  digitalWrite(PIN_DAC_XSMT, streaming ? HIGH : LOW);
}

static void onSampleRate(uint16_t rate) {  // phones use 44.1 or 48 kHz
  i2s.configureTX(rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
}

static void begin() {
  pinMode(PIN_DAC_XSMT, OUTPUT);
  digitalWrite(PIN_DAC_XSMT, LOW);
  i2s.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DIN);
  if (!i2s.begin(I2S_MODE_STD, 44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO))
    Serial.println("ERROR: audio output did not start");
  a2dp.set_on_connection_state_changed(onConnection);
  a2dp.set_on_audio_state_changed(onAudioState);
  a2dp.set_sample_rate_callback(onSampleRate);
  a2dp.set_auto_reconnect(true);
  a2dp.start(BT_NAME);
}
static bool ready() { return linked; }
static bool playing() { return streaming; }
static void play() { a2dp.play(); }
static void pause() { a2dp.pause(); }
static void next() { a2dp.next(); }
static void previous() { a2dp.previous(); }
#endif
}  // namespace phone

static inline uint8_t IRAM_ATTR readLevels() {
  const uint32_t in = ~REG_READ(GPIO_IN_REG);  // one read; ~ undoes the transistor inversion
  return ((in >> PIN_CLK) & 1) | (((in >> PIN_DATA) & 1) << 1) | (((in >> PIN_RXEN) & 1) << 2) |
         (((in >> PIN_RST) & 1) << 3) | (((in >> PIN_SRQ) & 1) << 4);
}

static void IRAM_ATTR onEdge() {
  const uint32_t h = g_head;
  if (h - g_tail >= RING) { g_dropped = g_dropped + 1; return; }
  g_ring[h & (RING - 1)].levels = readLevels();
  g_ring[h & (RING - 1)].t = micros();
  g_head = h + 1;
}

// Returns a name for a message we recognise, or nullptr.
static const char* describe(const uint8_t* b, size_t n) {
  if (n == 2 && b[0] == 0x06 && b[1] == 0x00) return "radio: hello 1";
  if (n == 3 && b[0] == 0x06) {
    if (b[2] == 0xF6) return "radio: hello 2";
    if (b[2] == 0x00) return b[1] ? "radio: poll, CD on" : "radio: poll, CD off";
    if (b[2] == 0x26) return "radio: next track";
    if (b[2] == 0x27) return "radio: previous track";
    if (b[2] >= 0x31 && b[2] <= 0x36) return "radio: select disc";
    if (b[2] == 0x06) return "radio: entered CD mode";
    if (b[2] == 0x16) return "radio: left CD mode";
  }
  if (n == 3 && b[0] == 0x60 && b[1] == 0x01 && b[2] == 0x18) return "changer: hello 1 reply";
  if (n == 4 && b[0] == 0x60 && b[1] == 0x02 && b[2] == 0x18) return "changer: hello 2 reply";
  if (n == 11 && b[0] == 0x61) return "changer: status, playing";
  if (n == 11 && b[0] == 0x60) return "changer: status, not playing";
  return nullptr;
}

// Radio buttons control the phone. The radio repeats its messages, so only a
// change of the action byte counts as a press.
static void applyRadioAction(const uint8_t* b, size_t n) {
  if (n != 3 || b[0] != 0x06 || b[1] > 1 || b[2] == g_lastAction) return;
  g_lastAction = b[2];
  if (!phone::ready()) return;
  switch (b[2]) {
    case 0x26: phone::next(); break;
    case 0x27: phone::previous(); break;
    case 0x06: phone::play(); break;
    case 0x16: phone::pause(); break;
  }
}

static void printStream(const char* tag, const BitStream& s) {
  Serial.printf("  %s", tag);
  for (size_t i = 0; i < s.size(); ++i) Serial.printf(" %02X", s.b[i]);
  if (s.bits % 8) Serial.printf(" +%u bits", (unsigned)(s.bits % 8));
}

static void finishMessage() {
  if (!g_msg.open) return;
  g_msg.open = false;
  if (g_msg.rise.bits < 2 && g_msg.fall.bits < 2) return;  // lone clock change, not data
  ++g_messages;
  Serial.printf("%10lu us", (unsigned long)g_msg.startUs);
  printStream("RISE", g_msg.rise);
  printStream("FALL", g_msg.fall);
  Serial.printf("  BRXEN=%d", (g_msg.startLevels & B_RXEN) ? 1 : 0);
  if (g_msg.minPeriodUs) Serial.printf("  clk=%lukHz", (unsigned long)(1000 / g_msg.minPeriodUs));
  const BitStream* s = &g_msg.rise;
  const char* name = describe(s->b, s->size());
  if (!name) {
    s = &g_msg.fall;
    name = describe(s->b, s->size());
  }
  Serial.printf("  %s\n", name ? name : "?");
  if (name) applyRadioAction(s->b, s->size());
}

// ---- M-Bus talking side ----

static void busBit(bool one) {
  const uint32_t low = one ? 1800 : 600;
  digitalWrite(PIN_BUS_TX, HIGH);
  delayMicroseconds(low);
  digitalWrite(PIN_BUS_TX, LOW);
  delayMicroseconds(3000 - low);
}

static bool talkWireHigh() { return (readLevels() >> g_talkLine) & 1; }

// Sends one packet once the wire has been high for 6 ms. Gives up after 300 ms.
static bool sendPacket(const mbus::Packet& p) {
  char hex[40];
  p.toHex(hex, sizeof(hex));
  if (!g_txOn) {
    Serial.printf("MBUS TX off, would send %s\n", hex);
    return false;
  }
  const uint32_t start = micros();
  uint32_t highSince = start;
  while (micros() - highSince < 6000) {
    if (!talkWireHigh()) highSince = micros();
    if (micros() - start > 300000) {
      ++g_txBlocked;
      Serial.printf("MBUS TX blocked: pin %d is held low, %s not sent\n", g_talkLine + 1, hex);
      return false;
    }
    delayMicroseconds(50);
  }
  for (size_t i = 0; i < p.len; ++i)
    for (int b = 3; b >= 0; --b) busBit((p.n[i] >> b) & 1);
  ++g_txCount;
  Serial.printf("MBUS TX %s\n", hex);
  return true;
}

static void announce() {
  if (sendPacket(mbus::Packet::withChecksum("9F00006"))) sendPacket(mbus::pingReply());
}

// Bench check of the ear and mouth, radio unplugged, 470 ohm from the talk wire to 5V.
// 470 ohm pulls harder than the strongest radio pull-up we expect (12 V through 1.8k), so
// a wrong resistor or a backwards mouth fails here. A weak pull-up like 10k lets them pass.
static void selfTest() {
  const int pin = g_talkLine + 1;
  if (!talkWireHigh()) {
    Serial.printf("TEST: the ear on pin %d hears LOW. Put 470 ohm from that wire to 5V and try again.\n"
                  "      Still LOW? Check the ear: transistor legs E B C, and its two resistors.\n", pin);
    return;
  }
  int deaf = 0, stuck = 0;
  for (int i = 0; i < 20; ++i) {
    digitalWrite(PIN_BUS_TX, HIGH);
    delayMicroseconds(600);  // the shortest pulse M-Bus uses
    if (talkWireHigh()) ++deaf;
    digitalWrite(PIN_BUS_TX, LOW);
    delayMicroseconds(1200);
    if (!talkWireHigh()) ++stuck;
  }
  if (deaf)
    Serial.printf("TEST FAIL: the mouth pulled pin %d low and the ear missed it %d of 20 times.\n"
                  "      Check the mouth: transistor not backwards, GPIO27 wire, then its three\n"
                  "      resistor values. Then check that the ear's leg C goes only to its GPIO.\n", pin, deaf);
  else if (stuck)
    Serial.printf("TEST FAIL: pin %d stayed low after the mouth let go, %d of 20 times.\n"
                  "      Look for an extra wire or a loose contact on that pin.\n", pin, stuck);
  else
    Serial.println("TEST PASS: the mouth talks and the ear hears it.");
}

static void runOutput(const mbus::Output& out) {
  for (size_t i = 0; i < out.replyCount; ++i) sendPacket(out.replies[i]);
  if (!phone::ready()) return;
  switch (out.event) {
    case mbus::Event::Play: phone::play(); break;
    case mbus::Event::Pause:
    case mbus::Event::Stop: phone::pause(); break;
    case mbus::Event::Next: phone::next(); break;
    case mbus::Event::Prev: phone::previous(); break;
    default: break;
  }
}

static void pollMbus(int line, uint64_t nowUs) {
  mbus::Packet p;
  if (g_dec[line].poll(nowUs, p) != mbus::DecodeResult::Packet || !p.fromRadio() || p.len < 3) return;
  char hex[40];
  p.toHex(hex, sizeof(hex));
  if (line != g_talkLine) {
    Serial.printf("MBUS RX %s on pin %d. To answer there: move the talk wire to pin %d, then type: line %d\n",
                  hex, line + 1, line + 1, line + 1);
    return;
  }
  g_radioSeen = true;
  g_lastRadioUs = nowUs;
  mbus::Output out;
  g_changer.onRadioPacket(p, out);
  Serial.printf("MBUS RX %s%s\n", hex, out.unknown ? "  (not in table, please save this)" : "");
  runOutput(out);
}

static void handleEdge(uint32_t t, uint8_t levels) {
  const uint64_t now = esp_timer_get_time();
  const uint64_t at = now - (uint32_t)((uint32_t)now - t);  // 64-bit time of this edge
  const uint8_t changed = levels ^ g_levels;
  g_levels = levels;
  for (int i = 0; i < 5; ++i)
    if (changed & (1 << i)) {
      ++g_edges[i];
      if (i == g_talkLine) g_lastTalkEdgeUs = at;
      if (levels & (1 << i)) {
        if (g_lowStart[i]) g_dec[i].pulse((uint32_t)(at - g_lowStart[i]), at);
        g_lowStart[i] = 0;
      } else {
        pollMbus(i, at);
        g_lowStart[i] = at;
      }
    }

  if (changed & B_CLK) {
    g_lastClockUs = at;
    if (g_msg.open && t - g_msg.lastUs > g_gapUs) finishMessage();
    if (!g_msg.open) g_msg.begin(t, levels);
    const bool data = levels & B_DATA;
    if (levels & B_CLK) {
      g_msg.rise.push(data);
      if (g_msg.rise.bits > 1) {
        const uint32_t p = t - g_msg.lastRiseUs;
        if (p && (!g_msg.minPeriodUs || p < g_msg.minPeriodUs)) g_msg.minPeriodUs = p;
      }
      g_msg.lastRiseUs = t;
    } else {
      g_msg.fall.push(data);
    }
    g_msg.lastUs = t;
  }
  if (g_showLines) {
    for (int i = 2; i < 5; ++i)
      if (changed & (1 << i))
        Serial.printf("%10lu us  %s -> %d\n", (unsigned long)t, BUS_NAMES[i], (levels >> i) & 1);
  }
}

static void printStats() {
  Serial.printf("messages=%lu dropped=%lu gap=%luus\n", (unsigned long)g_messages,
                (unsigned long)g_dropped, (unsigned long)g_gapUs);
  for (int i = 0; i < 5; ++i)
    Serial.printf("  %-5s GPIO%-2d now=%d changes=%lu\n", BUS_NAMES[i], BUS_PINS[i],
                  (g_levels >> i) & 1, (unsigned long)g_edges[i]);
  Serial.printf("  M-Bus on pin %d: tx %s, sent=%lu blocked=%lu, radio %s\n", g_talkLine + 1,
                g_txOn ? "on" : "off", (unsigned long)g_txCount, (unsigned long)g_txBlocked,
                g_radioSeen ? "HEARD" : "not heard yet");
#if !SHORT_BUILD
  Serial.printf("  pin 12 = %.1f V   pin 13 = %.1f V   phone %s\n",
                analogReadMilliVolts(PIN_SW12) * 5.7f / 1000, analogReadMilliVolts(PIN_CDMODE) * 5.7f / 1000,
                phone::ready() ? "connected" : "not connected");
#endif
}

static void runCommand(const char* c) {
  unsigned long v = 0;
  if (sscanf(c, "gap %lu", &v) == 1 && v >= 20 && v <= 1000000) {
    g_gapUs = v;
    Serial.printf("gap=%luus\n", v);
  } else if (sscanf(c, "line %lu", &v) == 1 && v >= 1 && v <= 5) {
    g_talkLine = (int)v - 1;
    g_radioSeen = false;
    g_changer.radioGone();
    Serial.printf("M-Bus now on pin %lu\n", v);
  } else if (!strcmp(c, "tx on") || !strcmp(c, "tx off")) {
    g_txOn = !strcmp(c, "tx on");
    Serial.printf("tx %s\n", g_txOn ? "on" : "off");
  } else if (!strcmp(c, "announce")) {
    announce();
  } else if (!strcmp(c, "test")) {
    selfTest();
  } else if (!strcmp(c, "lines on") || !strcmp(c, "lines off")) {
    g_showLines = !strcmp(c, "lines on");
    Serial.printf("lines %s\n", g_showLines ? "on" : "off");
  } else if (!strcmp(c, "stats")) {
    printStats();
  } else if (*c) {
    Serial.println("commands: test | tx on | tx off | announce | line <1-5> | gap <us> | lines on | lines off | stats");
  }
}

void setup() {
  pinMode(PIN_BUS_TX, OUTPUT);
  digitalWrite(PIN_BUS_TX, LOW);  // released
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);
  phone::begin();

  // The built-in pull-up keeps unused ear pins quiet, and does the job of the ear's
  // 4.7k resistor if that one is left out.
  for (int p : BUS_PINS) pinMode(p, INPUT_PULLUP);
  g_levels = readLevels();
  for (int p : BUS_PINS) attachInterrupt(digitalPinToInterrupt(p), onEdge, CHANGE);
  Serial.println(SHORT_BUILD ? "\nbest_tree_changer, short build: DROK plays the music, changer signal on pin 2"
                             : "\nbest_tree_changer, full build: Bluetooth on, changer signal on pin 2");
  printStats();
}

void loop() {
  while (g_tail != g_head) {
    const uint32_t i = g_tail & (RING - 1);
    const uint32_t t = g_ring[i].t;
    const uint8_t levels = g_ring[i].levels;
    g_tail = g_tail + 1;
    handleEdge(t, levels);
  }
  if (g_msg.open && g_tail == g_head && micros() - g_msg.lastUs > g_gapUs) finishMessage();

  if (g_tail == g_head) {
    const uint64_t now = esp_timer_get_time();
    // A message can only end while its wire is high. Checking during a low pulse would cut
    // it short, because that pulse is not counted until it ends.
    for (int i = 0; i < 5; ++i)
      if (!g_lowStart[i]) pollMbus(i, now);

    // The radio is gone when its wire stays low for a second (switched off or unplugged),
    // or when it is silent for 10 s while not playing (an idle radio pings). During
    // playback silence is normal. Then start over and announce again.
    const bool wireDead = !((g_levels >> g_talkLine) & 1) && now - g_lastTalkEdgeUs > 1000000;
    const bool silent = g_changer.mode() != mbus::Mode::Playing && now - g_lastRadioUs > 10000000;
    if (g_radioSeen && (wireDead || silent)) {
      g_radioSeen = false;
      g_changer.radioGone();
      Serial.println("Radio gone quiet. Announcing again as soon as its wire is high.");
    }

    // Not heard the radio yet: say "changer here", unless the clocked bus is busy
    // or the wire is not sitting high (then there is nothing to pull down).
    const bool wireReady = ((g_levels >> g_talkLine) & 1) && now - g_lastTalkEdgeUs > 50000;
    const bool clockQuiet = !g_lastClockUs || now - g_lastClockUs > 1000000;
    if (g_txOn && !g_radioSeen && wireReady && clockQuiet && now - g_lastAnnounceUs > 2000000) {
      g_lastAnnounceUs = now;
      announce();
    }

    static uint64_t lastTick = 0;
    if (now - lastTick >= 1000000) {
      lastTick = now;
      g_changer.setPlaying(phone::playing());
      mbus::Output out;
      g_changer.tick1s(out);
      runOutput(out);
    }
  }
  digitalWrite(PIN_LED, (SHORT_BUILD ? g_radioSeen : phone::ready()) ? HIGH : LOW);

  static uint32_t seenDropped = 0;
  if (g_dropped != seenDropped) {
    seenDropped = g_dropped;
    Serial.printf("WARNING: %lu edges lost, bytes may be wrong. Try: lines off\n",
                  (unsigned long)seenDropped);
  }
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      g_line[g_lineLen] = 0;
      g_lineLen = 0;
      runCommand(g_line);
    } else if (g_lineLen < sizeof(g_line) - 1) {
      g_line[g_lineLen++] = c;
    }
  }
}
