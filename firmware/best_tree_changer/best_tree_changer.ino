// best_tree_changer - a CD changer for the 13-pin port that plays your phone.
// Board: classic ESP32 DevKit (WROOM). Sound: PCM5102A. Build guide: BUILD.md
//
// Every pin of the best tree is wired. An ear listens, a mouth pulls the wire low.
//   Pin  Wire                Signal           Ear     Mouth
//   1    5-wire green        Clock (BSCK)     GPIO18  GPIO32
//   2    5-wire yellow       BDATA            GPIO19  GPIO27
//   3    5-wire brown        BRXEN            GPIO23  GPIO33
//   4    5-wire white        BRST             GPIO4   GPIO16
//   5    5-wire gray         BSRQ             GPIO13  GPIO17
//   6    5-wire braid        Data ground      GND
//   7    thick red           Constant +12 V   GPIO36, voltage eye
//   8    gray 2-wire braid   Audio ground     transformers
//   9    blue braid          Shield ground    its own row, open
//   10   gray 2-wire red     Audio right      PCM5102A through a transformer
//   11   gray 2-wire white   Audio left       PCM5102A through a transformer
//   12   blue green          Switched +12 V   GPIO34, voltage eye
//   13   blue yellow         CD Mode ON       GPIO35, voltage eye
//
// The box speaks two languages and uses whichever one the radio answers to:
//   Five-wire bus, pins 1 to 5 (five_wire.h). It copies the radio's own rhythm.
//   Alpine M-Bus, one wire (mbus_core.h). Starts on pin 2, moves to where it hears it.
// Until the radio speaks, it calls every 2 s: "changer here" on pin 2 and a request on
// pin 5. Next, previous, disc and CD mode then control the phone over Bluetooth.
//
// The ESP32 only ever pulls a wire low, through a transistor, and lets go at once if the
// wire does not follow. Each ear inverts, so this code reads GPIO LOW as wire HIGH.
//
// Serial, 115200 baud. Type help for the commands.

#include <Arduino.h>
#include "BluetoothA2DPSink.h"
#include "ESP_I2S.h"
#include "esp_timer.h"
#include "five_wire.h"
#include "mbus_core.h"
#include "soc/gpio_reg.h"

const char* const BT_NAME = "E30 Changer";

// Car pins 1 to 5. Index = car pin - 1.
enum : uint8_t { W_CLK, W_DATA, W_RXEN, W_RST, W_SRQ };
constexpr int PIN_CLK = 18, PIN_DATA = 19, PIN_RXEN = 23, PIN_RST = 4, PIN_SRQ = 13;
constexpr int EARS[5] = {PIN_CLK, PIN_DATA, PIN_RXEN, PIN_RST, PIN_SRQ};
constexpr int TALK_DATA = 27;                                // the interrupt uses this one
constexpr int MOUTHS[5] = {32, TALK_DATA, 33, 16, 17};       // HIGH = pull that wire low
const char* const NAMES[5] = {"CLOCK", "BDATA", "BRXEN", "BRST", "BSRQ"};
enum : uint8_t { B_CLK = 1, B_DATA = 2, B_RXEN = 4, B_RST = 8, B_SRQ = 16, B_MARK = 128 };

constexpr int PIN_LED = 2;  // on = radio found, blinking = phone connected, no radio yet
constexpr int PIN_I2S_BCK = 26, PIN_I2S_WS = 25, PIN_I2S_DIN = 22;
constexpr int PIN_DAC_XSMT = 21;  // LOW = DAC muted

struct Eye {  // 0-15 V through 47k/10k
  int gpio, pin;
  const char* name;
  int on;  // -1 = not read yet
};
static Eye g_eyes[3] = {{36, 7, "constant 12 V", -1}, {34, 12, "radio power", -1}, {35, 13, "CD mode", -1}};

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

struct Message {             // one burst on the clock wire
  BitStream rise, fall;      // data at each clock edge
  uint32_t lastUs = 0, lastRiseUs = 0, minUs = 0, maxUs = 0;
  uint8_t startLevels = 0;
  bool firstRise = false, open = false;
  void begin(uint8_t levels) {
    rise.clear();
    fall.clear();
    lastRiseUs = minUs = maxUs = 0;
    startLevels = levels;
    firstRise = levels & B_CLK;
    open = true;
  }
};

struct Style {               // how the radio talks, copied for our answers
  bool validOnRise = true;   // the clock edge that data is read on
  bool preload = false;      // the first bit must be there before the first edge
  bool idleHigh = true;
  bool enableLow = false;    // BRXEN goes low while the radio talks
  uint32_t bitUs = 100, byteGapUs = 100;
};

struct Answer {              // read out by the radio's clock, inside the interrupt
  uint8_t b[five::kMaxReply];
  int bits, pos;             // pos = bit on the wire now, -1 = none yet
  bool armed, taken, validOnRise;
};

enum class Sent : uint8_t { Yes, WontGoLow, Collision };

struct Edge { uint32_t t; uint8_t levels; };
struct __attribute__((packed)) RecEdge { uint32_t t; uint8_t levels; };

constexpr uint32_t RING = 4096;  // power of two
static volatile Edge g_ring[RING];
static volatile uint32_t g_head = 0, g_tail = 0, g_dropped = 0;
static volatile uint32_t g_beats = 0, g_lastBeatUs = 0;  // clock wire
static volatile Answer g_out;

// Five-wire bus
static five::Changer g_five;
static Message g_msg;
static Style g_style;
constexpr uint32_t GAP_MAX = 1000;
static uint32_t g_gapUs = GAP_MAX;   // a clock quiet for longer than this ends a message
static uint32_t g_slowestByteUs = 0; // longest pause seen inside a message
static bool g_gapFixed = false;      // set by hand with the gap command
static bool g_boxClocks = false;     // false: the radio clocks our answers, true: we do
static bool g_answerOpen = false, g_fiveSeen = false, g_rxenRest = true;
static uint32_t g_answerAtUs = 0, g_noClock = 0, g_sameHello = 0;
static uint64_t g_lastFiveUs = 0;
static uint8_t g_lastHello[3];
static size_t g_lastHelloLen = 0;
static uint8_t g_shown[2][five::kMaxReply];  // last message printed from radio, changer
static size_t g_shownLen[2] = {0, 0};
static BitStream g_lastOdd;          // last unknown message printed

// M-Bus
static mbus::Changer g_changer;
static mbus::Decoder g_dec[5];       // one per wire, to find where M-Bus lives
static uint64_t g_lowStart[5] = {0};
static uint8_t g_elsewhere[5] = {0}; // valid radio messages heard on another wire
static int g_hear = W_DATA, g_talk = W_DATA;
static bool g_radioSeen = false;
static uint64_t g_lastRadioUs = 0;   // last valid M-Bus message from the radio
static uint64_t g_quietUntilUs = 0;  // after a collision, let the radio repeat itself in peace
static uint32_t g_txCount = 0, g_txBlocked = 0;

// Both
static uint8_t g_levels = 0;
static uint32_t g_edges[5] = {0}, g_messages = 0;
static uint64_t g_lastEdgeUs[5] = {0}, g_lastClockUs = 0, g_lastCallUs = 0;
static bool g_txOn = true, g_showLines = false;
static uint8_t g_fights[5] = {0};    // times in a row a wire refused to go low
static uint32_t g_linesLeft = 40;    // BRXEN, BRST and BSRQ changes still printed
constexpr uint32_t REC_MAX = 4000;
static RecEdge* g_rec = nullptr;     // only borrowed from the heap while recording
static uint32_t g_recLen = 0;
static int g_recPrinted = -1;        // -1 = still recording
static uint64_t g_recordAtUs = 0;
static int g_held = -1;
static char g_line[32];
static size_t g_lineLen = 0;

// ---- Phone ----
namespace phone {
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

static void say(const char* what) {
  Serial.printf("PHONE: %s%s\n", what, linked ? "" : " (no phone connected)");
}
static void play() { say("play"); if (linked) a2dp.play(); }
static void pause() { say("pause"); if (linked) a2dp.pause(); }
static void next() { say("next"); if (linked) a2dp.next(); }
static void previous() { say("previous"); if (linked) a2dp.previous(); }
}  // namespace phone

// ---- Ears: every change on wires 1 to 5 goes into the ring ----

static inline uint8_t IRAM_ATTR readLevels() {
  const uint32_t in = ~REG_READ(GPIO_IN_REG);  // one read; ~ undoes the ear's inversion
  return ((in >> PIN_CLK) & 1) | (((in >> PIN_DATA) & 1) << 1) | (((in >> PIN_RXEN) & 1) << 2) |
         (((in >> PIN_RST) & 1) << 3) | (((in >> PIN_SRQ) & 1) << 4);
}

static void IRAM_ATTR logEdge(uint8_t levels) {
  const uint32_t h = g_head;
  if (h - g_tail >= RING) { g_dropped = g_dropped + 1; return; }
  g_ring[h & (RING - 1)].levels = levels;
  g_ring[h & (RING - 1)].t = micros();
  g_head = h + 1;
}

static void IRAM_ATTR onEdge() { logEdge(readLevels()); }

static void IRAM_ATTR putBit(int pos) {  // 0 pulls BDATA low, 1 lets go
  const bool one = pos >= g_out.bits || ((g_out.b[pos >> 3] >> (7 - (pos & 7))) & 1);
  if (one) REG_WRITE(GPIO_OUT_W1TC_REG, 1u << TALK_DATA);
  else REG_WRITE(GPIO_OUT_W1TS_REG, 1u << TALK_DATA);
}

// The clock wire also moves our answer along: the radio reads a bit on one edge, and we
// put up the next bit on the other edge.
static void IRAM_ATTR onClock() {
  const uint8_t levels = readLevels();
  if (g_out.armed) {
    const bool rise = levels & B_CLK;
    if (rise == g_out.validOnRise) {
      g_out.taken = g_out.pos >= 0;
    } else if (g_out.pos < 0 || g_out.taken) {
      g_out.taken = false;
      g_out.pos = g_out.pos + 1;
      putBit(g_out.pos);
      if (g_out.pos >= g_out.bits) g_out.armed = false;
    }
  }
  g_beats = g_beats + 1;
  g_lastBeatUs = micros();
  logEdge(levels);
}

// ---- Mouths ----

static void pull(int wire, bool low) { digitalWrite(MOUTHS[wire], low ? HIGH : LOW); }
static bool wireHigh(int wire) { return (readLevels() >> wire) & 1; }
static bool canTalk(int wire) { return g_txOn && g_fights[wire] < 3; }

// We pulled and the wire stayed high: something stronger holds it. After three times in a
// row we leave that wire alone, so a wrong wire cannot overheat anything.
static void wontGoLow(int wire) {
  if (++g_fights[wire] == 3)
    Serial.printf("PIN %d WILL NOT GO LOW. Leaving it alone. Check its mouth, then type: tx on\n", wire + 1);
}

static void resync() {  // forget half-heard messages and start fresh
  g_tail = g_head;
  g_levels = readLevels();
  g_msg.open = false;
  for (int i = 0; i < 5; ++i) {
    g_dec[i].reset();
    g_lowStart[i] = 0;
  }
}

// ---- Five-wire bus ----

static void dropAnswer() {
  noInterrupts();
  g_out.armed = false;
  interrupts();
  pull(W_DATA, false);
  g_answerOpen = false;
}

// The radio clocks our answer: put it ready and let the interrupt hand it out.
static void armAnswer(const five::Reply& r) {
  if (!canTalk(W_DATA)) return;
  noInterrupts();
  for (size_t i = 0; i < r.len; ++i) g_out.b[i] = r.b[i];
  g_out.bits = (int)r.len * 8;
  g_out.pos = g_style.preload ? 0 : -1;
  g_out.taken = false;
  g_out.validOnRise = g_style.validOnRise;
  if (g_style.preload) putBit(0);
  g_out.armed = true;
  interrupts();
  g_answerAtUs = micros();
  g_answerOpen = true;
}

// We clock the answer ourselves, at the radio's own speed.
static void sendAnswer(const five::Reply& r) {
  if (!canTalk(W_CLK) || !canTalk(W_DATA) || !wireHigh(W_CLK)) return;
  const uint32_t half = g_style.bitUs / 2 < 10 ? 10 : g_style.bitUs / 2;
  const bool enable = g_style.enableLow && canTalk(W_RXEN);
  if (enable) pull(W_RXEN, true);
  bool ok = true;
  for (size_t i = 0; i < r.len && ok; ++i) {
    for (int bit = 7; bit >= 0 && ok; --bit) {
      pull(W_DATA, !((r.b[i] >> bit) & 1));
      if (!g_style.validOnRise) delayMicroseconds(half);
      pull(W_CLK, true);
      delayMicroseconds(half);
      ok = !wireHigh(W_CLK);
      pull(W_CLK, false);
      if (g_style.validOnRise) delayMicroseconds(half);
    }
    if (i + 1 < r.len) delayMicroseconds(g_style.byteGapUs);
  }
  pull(W_DATA, false);
  if (enable) pull(W_RXEN, false);
  if (ok) g_fights[W_CLK] = 0;
  else wontGoLow(W_CLK);
}

static void otherClock(const char* why) {
  g_noClock = g_sameHello = 0;
  if (!g_boxClocks && !g_style.idleHigh) return;  // a clock that rests low cannot be pulled down
  g_boxClocks = !g_boxClocks;
  Serial.printf("FIVE: %s. Next answers use %s clock.\n", why, g_boxClocks ? "our own" : "the radio's");
}

// A greeting that keeps coming back means our answer did not arrive. Every third time,
// try the other way of clocking it.
static void watchHello(const uint8_t* b, size_t n) {
  const bool hello = five::isHello(b, n);
  const bool same = hello && n == g_lastHelloLen && !memcmp(b, g_lastHello, n);
  g_sameHello = same ? g_sameHello + 1 : 0;
  g_lastHelloLen = hello ? n : 0;
  if (hello) memcpy(g_lastHello, b, n);
  if (g_sameHello >= 3) otherClock("the radio repeats its hello");
}

static void serviceAnswer() {
  if (!g_answerOpen) return;
  const uint32_t quiet = micros() - g_lastBeatUs;
  if (!g_out.armed) {                                          // all bits handed out
    g_answerOpen = false;
    g_noClock = 0;
  } else if (g_out.taken && g_out.pos == g_out.bits - 1 && quiet > 100) {  // last one was read
    dropAnswer();
    g_noClock = 0;
  } else if (micros() - g_answerAtUs > 20000 && quiet > 5000) {
    const bool untouched = !g_out.taken && g_out.pos <= 0;
    dropAnswer();
    if (untouched && ++g_noClock >= 3) otherClock("the radio does not clock our answers");
  }
}

static void runAction(five::Action a) {
  switch (a) {
    case five::Action::Next: phone::next(); break;
    case five::Action::Previous: phone::previous(); break;
    case five::Action::CdOn: phone::play(); break;
    case five::Action::CdOff: phone::pause(); break;
    default: break;
  }
}

static void printStream(const char* tag, const BitStream& s) {
  Serial.printf(" %s", tag);
  for (size_t i = 0; i < s.size(); ++i) Serial.printf(" %02X", s.b[i]);
  if (s.bits % 8) Serial.printf(" +%u bits", (unsigned)(s.bits % 8));
}

// Messages are printed when they change, so a radio that polls all day stays readable.
static void showMessage(const BitStream& s, const char* name) {
  if (name && s.size() <= five::kMaxReply) {
    const int who = s.b[0] == 0x06 ? 0 : 1;
    if (s.size() == g_shownLen[who] && !memcmp(s.b, g_shown[who], s.size())) return;
    g_shownLen[who] = s.size();
    memcpy(g_shown[who], s.b, s.size());
    printStream("FIVE", s);
    Serial.printf("  %s\n", name);
    return;
  }
  if (g_msg.rise.bits == g_lastOdd.bits && !memcmp(g_msg.rise.b, g_lastOdd.b, (g_lastOdd.bits + 7) / 8)) return;
  g_lastOdd = g_msg.rise;
  printStream("FIVE ? RISE", g_msg.rise);
  printStream(" FALL", g_msg.fall);
  Serial.printf("  BRXEN=%d first=%s bit=%luus\n", (g_msg.startLevels & B_RXEN) ? 1 : 0,
                g_msg.firstRise ? "rise" : "fall", (unsigned long)g_msg.minUs);
}

// The sooner we know a message is over, the more time is left to answer. Wait three of the
// radio's own pauses, not a fixed time.
static void learnGap() {
  if (g_style.byteGapUs > g_slowestByteUs) g_slowestByteUs = g_style.byteGapUs;
  const uint32_t gap = 3 * g_slowestByteUs + 4 * g_style.bitUs;
  if (!g_gapFixed) g_gapUs = gap < 150 ? 150 : gap > GAP_MAX ? GAP_MAX : gap;
}

// live = nothing else has happened on the bus since, so there is still time to answer.
static void finishMessage(bool live) {
  if (!g_msg.open) return;
  g_msg.open = false;
  if (g_msg.rise.bits < 2 && g_msg.fall.bits < 2) return;  // lone clock change, not data
  ++g_messages;

  // The edge that gives a message we know is the one data is read on. If both do, data
  // changes on the first edge of each bit and is read on the second.
  const bool r = five::describe(g_msg.rise.b, g_msg.rise.size()) != nullptr;
  const bool f = five::describe(g_msg.fall.b, g_msg.fall.size()) != nullptr;
  const bool onRise = r && f ? !g_msg.firstRise : r || !f;
  const BitStream& s = onRise ? g_msg.rise : g_msg.fall;
  const char* name = five::describe(s.b, s.size());

  if (!name && !g_gapFixed) g_gapUs = GAP_MAX;  // maybe we cut a message short
  five::Action action = five::Action::None;
  if (five::isRequest(s.b, s.size()) && s.bits % 8 == 0) {
    g_fiveSeen = true;
    g_lastFiveUs = esp_timer_get_time();
    g_style.validOnRise = onRise;
    g_style.preload = !(r && f);
    g_style.idleHigh = !g_msg.firstRise;
    g_style.enableLow = g_rxenRest && !(g_msg.startLevels & B_RXEN);
    if (g_msg.minUs >= 20 && g_msg.minUs <= 2000) g_style.bitUs = g_msg.minUs;
    g_style.byteGapUs = g_msg.maxUs > g_msg.minUs * 3 / 2 ? g_msg.maxUs - g_msg.minUs : 0;
    if (g_style.byteGapUs > 2000) g_style.byteGapUs = 2000;
    learnGap();
    watchHello(s.b, s.size());
    five::Reply reply;
    action = g_five.onRequest(s.b, s.size(), reply);
    if (live) {
      if (g_boxClocks) sendAnswer(reply);
      else armAnswer(reply);
    }
  }
  showMessage(s, name);  // printing is slow, so it comes after the answer
  runAction(action);
}

// Pin 5 low: "please talk to me". Up to 20 ms, or until the radio starts its clock.
static void ringBell() {
  if (!canTalk(W_SRQ) || !wireHigh(W_SRQ)) return;
  const uint32_t beats = g_beats;
  pull(W_SRQ, true);
  delayMicroseconds(100);
  if (wireHigh(W_SRQ)) {
    pull(W_SRQ, false);
    wontGoLow(W_SRQ);
    return;
  }
  g_fights[W_SRQ] = 0;
  for (int i = 0; i < 200 && g_beats == beats; ++i) delayMicroseconds(100);
  pull(W_SRQ, false);
}

// ---- Alpine M-Bus, one wire ----

// Last bit of our own message: whatever comes next in the ring is somebody else talking.
static void markOwnEnd() {
  noInterrupts();
  logEdge(readLevels() | B_MARK);
  interrupts();
}

static Sent busBit(bool one, bool last) {
  const uint32_t low = one ? 1800 : 600;
  pull(g_talk, true);
  delayMicroseconds(100);
  if (wireHigh(g_talk)) {
    pull(g_talk, false);
    return Sent::WontGoLow;
  }
  delayMicroseconds(low - 100);
  pull(g_talk, false);
  delayMicroseconds(200);
  if (!wireHigh(g_talk)) return Sent::Collision;  // the radio started talking
  if (last) markOwnEnd();
  delayMicroseconds(2800 - low);
  return Sent::Yes;
}

// Sends one packet once the wire has been high for 6 ms. Gives up after 300 ms.
static bool sendPacket(const mbus::Packet& p) {
  char hex[40];
  p.toHex(hex, sizeof(hex));
  if (!canTalk(g_talk)) {
    if (!g_txOn) Serial.printf("MBUS TX off, would send %s\n", hex);
    return false;
  }
  const uint32_t start = micros();
  uint32_t highSince = start;
  while (micros() - highSince < 6000) {
    if (!wireHigh(g_talk) || !wireHigh(g_hear)) highSince = micros();
    if (micros() - start > 300000) {
      ++g_txBlocked;
      Serial.printf("MBUS TX blocked: pin %d is held low, %s not sent\n", g_talk + 1, hex);
      return false;
    }
    delayMicroseconds(50);
  }
  for (size_t i = 0; i < p.len; ++i)
    for (int b = 3; b >= 0; --b) {
      const Sent sent = busBit((p.n[i] >> b) & 1, i + 1 == p.len && b == 0);
      if (sent == Sent::Yes) continue;
      if (sent == Sent::WontGoLow) {
        wontGoLow(g_talk);
      } else {
        g_quietUntilUs = esp_timer_get_time() + 1500000;
        Serial.printf("MBUS TX %s stopped: the radio is talking\n", hex);
      }
      return false;
    }
  g_fights[g_talk] = 0;
  ++g_txCount;
  Serial.printf("MBUS TX %s\n", hex);
  return true;
}

static void announce() {
  if (sendPacket(mbus::Packet::withChecksum("9F00006"))) sendPacket(mbus::pingReply());
}

static void runOutput(const mbus::Output& out) {
  for (size_t i = 0; i < out.replyCount; ++i) sendPacket(out.replies[i]);
  switch (out.event) {
    case mbus::Event::Play: phone::play(); break;
    case mbus::Event::Pause:
    case mbus::Event::Stop: phone::pause(); break;
    case mbus::Event::Next: phone::next(); break;
    case mbus::Event::Prev: phone::previous(); break;
    default: break;
  }
}

static void pollMbus(int wire, uint64_t nowUs) {
  mbus::Packet p;
  if (g_dec[wire].poll(nowUs, p) != mbus::DecodeResult::Packet || !p.fromRadio() || p.len < 3) return;
  char hex[40];
  p.toHex(hex, sizeof(hex));
  if (wire != g_hear) {  // twice on the same wire is no accident: that is where M-Bus lives
    Serial.printf("MBUS RX %s on pin %d\n", hex, wire + 1);
    if (++g_elsewhere[wire] < 2) return;
    g_hear = g_talk = wire;
    Serial.printf("M-BUS IS ON PIN %d. Answering there from now on.\n", wire + 1);
  }
  memset(g_elsewhere, 0, sizeof g_elsewhere);
  g_radioSeen = true;
  g_lastRadioUs = nowUs;
  mbus::Output out;
  g_changer.onRadioPacket(p, out);
  Serial.printf("MBUS RX %s%s\n", hex, out.unknown ? "  (not in table, please save this)" : "");
  runOutput(out);
}

// ---- Voltage eyes, pins 7, 12 and 13 ----

static float eyeVolts(const Eye& e) {
  const float v = analogReadMilliVolts(e.gpio) * 5.7f / 1000;
  return v < 1 ? 0 : v;  // the ESP32 cannot measure below about 0.8 V here
}

static void checkEyes() {
  for (Eye& e : g_eyes) {
    const float v = eyeVolts(e);
    const int on = v > 6 ? 1 : v < 3 ? 0 : e.on;
    if (on == e.on) continue;
    const bool first = e.on < 0;
    e.on = on;
    if (first && !on) continue;
    Serial.printf("PIN %d %s: %s (%.1f V)\n", e.pin, e.name, on ? "ON" : "OFF", v);
    if (first) continue;
    if (e.pin == 12 && !on) phone::pause();
    if (e.pin == 13 && !g_radioSeen && !g_fiveSeen) {  // the bus messages win when we have them
      g_five.setCd(on);
      if (on) phone::play();
      else phone::pause();
    }
  }
}

// ---- Bench check, radio unplugged, 470 ohm from each of wires 1 to 5 to 5V ----
// 470 ohm pulls harder than the strongest radio pull-up we expect (12 V through 1.8k), so
// a wrong resistor or a backwards mouth fails here. A weak pull-up like 10k lets them pass.
static void selfTest() {
  int good = 0;
  for (int w = 0; w < 5; ++w) {
    Serial.printf("TEST wire %d %s: ", w + 1, NAMES[w]);
    if (!wireHigh(w)) {
      Serial.println("ear hears LOW. Is the 470 ohm to 5V in? Then check this ear.");
      continue;
    }
    int deaf = 0, stuck = 0;
    uint8_t touching = 0;
    const uint8_t before = readLevels();
    for (int i = 0; i < 20; ++i) {
      pull(w, true);
      delayMicroseconds(600);  // the shortest pulse M-Bus uses
      if (wireHigh(w)) ++deaf;
      else touching |= before & ~readLevels() & ~(1 << w);
      pull(w, false);
      delayMicroseconds(1200);
      if (!wireHigh(w)) ++stuck;
    }
    if (touching) {
      int other = 0;
      while (!((touching >> other) & 1)) ++other;
      Serial.printf("TOUCHES wire %d. Find where they meet, also inside the cable.\n", other + 1);
    } else if (deaf) {
      Serial.println("ear missed it. Mouth transistor backwards, or R4, R5 or R6 wrong?");
    } else if (stuck) {
      Serial.println("stayed low. Look for an extra wire or a loose contact.");
    } else {
      Serial.println("PASS");
      ++good;
    }
  }
  bool eyesClear = true;
  for (const Eye& e : g_eyes) {
    const float v = eyeVolts(e);
    if (v < 1.5f) continue;
    eyesClear = false;
    Serial.printf("TEST wire %d reads %.1f V with no radio. It touches another wire.\n", e.pin, v);
  }
  Serial.printf("TEST: %d of 5 PASS%s\n", good, good == 5 && eyesClear ? ". Now take the five 470 ohm out." : "");
  resync();
}

// ---- Recording: what all five wires did, with exact times. The box keeps answering. ----

static void startRecording() {
  if (!g_rec) g_rec = (RecEdge*)malloc(REC_MAX * sizeof(RecEdge));
  if (!g_rec) { Serial.println("not enough memory to record"); return; }
  g_recLen = 0;
  g_recPrinted = -1;
  g_recordAtUs = esp_timer_get_time();
  Serial.println("RECORDING for 6 seconds. Press ONE button on the radio now.");
}

// Prints a little at a time, so the box can keep answering the radio meanwhile.
static void serviceRecording(uint64_t now) {
  if (!g_rec) return;
  if (g_recPrinted < 0) {
    if (g_recLen < REC_MAX && now - g_recordAtUs <= 6000000) return;
    Serial.printf("REC %lu changes. Each is +microseconds:wires, wires = clock 1 + data 2 + brxen 4 + brst 8 + bsrq 10 (hex)\n",
                  (unsigned long)g_recLen);
    g_recPrinted = 0;
  } else if (Serial.availableForWrite() < 120) {
    return;
  } else if (g_recPrinted >= (int)g_recLen) {
    Serial.println("REC END");
    free(g_rec);
    g_rec = nullptr;
  } else {
    Serial.printf("REC");
    for (int i = 0; i < 8 && g_recPrinted < (int)g_recLen; ++i, ++g_recPrinted) {
      const uint32_t before = g_recPrinted ? g_rec[g_recPrinted - 1].t : g_rec[0].t;
      Serial.printf(" +%lu:%02X", (unsigned long)(g_rec[g_recPrinted].t - before), (unsigned)g_rec[g_recPrinted].levels);
    }
    Serial.println("");
  }
}

// ---- Everything the ears heard, in order ----

static void handleEdge(uint32_t t, uint8_t levels) {
  if (levels & B_MARK) {
    g_dec[g_talk].reset();
    return;
  }
  const uint64_t now = esp_timer_get_time();
  const uint64_t at = now - (uint32_t)((uint32_t)now - t);  // 64-bit time of this edge
  const uint8_t changed = levels ^ g_levels;
  g_levels = levels;
  if (g_rec && g_recPrinted < 0 && g_recLen < REC_MAX) {
    g_rec[g_recLen].t = t;
    g_rec[g_recLen++].levels = levels;
  }
  for (int i = 0; i < 5; ++i)
    if (changed & (1 << i)) {
      ++g_edges[i];
      g_lastEdgeUs[i] = at;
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
    if (g_msg.open && t - g_msg.lastUs > g_gapUs) finishMessage(false);
    if (!g_msg.open) g_msg.begin(levels);
    const bool data = levels & B_DATA;
    if (levels & B_CLK) {
      g_msg.rise.push(data);
      if (g_msg.rise.bits > 1) {
        const uint32_t p = t - g_msg.lastRiseUs;
        if (p && (!g_msg.minUs || p < g_msg.minUs)) g_msg.minUs = p;
        if (p > g_msg.maxUs) g_msg.maxUs = p;
      }
      g_msg.lastRiseUs = t;
    } else {
      g_msg.fall.push(data);
    }
    g_msg.lastUs = t;
  }

  if ((changed & B_RST) && (levels & B_RST)) g_five.reset();  // the radio reset its changer
  for (int i = W_RXEN; i <= W_SRQ; ++i)
    if ((changed & (1 << i)) && (g_showLines || g_linesLeft)) {
      Serial.printf("%10lu us  %s -> %d\n", (unsigned long)t, NAMES[i], (levels >> i) & 1);
      if (!g_showLines && --g_linesLeft == 0) Serial.println("(more changes hidden, type: lines on)");
    }
}

// Nothing waiting in the ring: look after the slower jobs.
static void idleWork(uint64_t now) {
  // A message can only end while its wire is high. Checking during a low pulse would cut
  // it short, because that pulse is not counted until it ends.
  for (int i = 0; i < 5; ++i)
    if (!g_lowStart[i]) pollMbus(i, now);
  // BRXEN may move just before the clock starts, so its rest level is one it has kept a while.
  if (now - g_lastClockUs > 20000 && now - g_lastEdgeUs[W_RXEN] > 20000) g_rxenRest = g_levels & B_RXEN;

  // The radio is gone when its wire stays low for a second (switched off or unplugged),
  // or when it is silent for 10 s while not playing (an idle radio pings). During
  // playback silence is normal. Then start over and call again.
  const bool dead = !((g_levels >> g_hear) & 1) && now - g_lastEdgeUs[g_hear] > 1000000;
  const bool silent = g_changer.mode() != mbus::Mode::Playing && now - g_lastRadioUs > 10000000;
  if (g_radioSeen && (dead || silent)) {
    g_radioSeen = false;
    g_changer.radioGone();
    Serial.println("Radio gone quiet. Calling again.");
  }
  if (g_fiveSeen && now - g_lastFiveUs > 10000000) {
    g_fiveSeen = false;
    g_five.reset();
    g_shownLen[0] = g_shownLen[1] = 0;
    Serial.println("Radio gone quiet. Calling again.");
  }

  // Not heard the radio yet: say "changer here" on pin 2 and ring on pin 5, unless a clock
  // is running. A wire that rests low cannot be pulled down, so it is skipped. A radio that
  // was just switched on gets the first second to itself.
  const bool clockQuiet = !g_lastClockUs || now - g_lastClockUs > 1000000;
  if (g_txOn && !g_radioSeen && !g_fiveSeen && clockQuiet && now - g_lastCallUs > 2000000) {
    g_lastCallUs = now;
    if (((g_levels >> g_talk) & 1) && now - g_lastEdgeUs[g_talk] > 1000000) announce();
    if (g_talk != W_SRQ && g_hear != W_SRQ) ringBell();
  }

  static uint64_t lastTick = 0, lastEyes = 0;
  if (now - lastTick >= 1000000) {
    lastTick = now;
    g_five.tick1s(phone::playing());
    g_changer.setPlaying(phone::playing());
    mbus::Output out;
    g_changer.tick1s(out);
    if (now > g_quietUntilUs) runOutput(out);
  }
  if (now - lastEyes >= 200000) {
    lastEyes = now;
    checkEyes();
  }
}

static void printStats() {
  const bool radioOn = g_eyes[1].on == 1;
  for (int i = 0; i < 5; ++i)
    Serial.printf("  pin %d %-5s ear GPIO%-2d mouth GPIO%-2d now %-4s changes=%lu%s\n", i + 1, NAMES[i], EARS[i],
                  MOUTHS[i], (g_levels >> i) & 1 ? "HIGH" : "LOW", (unsigned long)g_edges[i],
                  g_fights[i] >= 3 ? "  will not go low, left alone"
                  : radioOn && i != W_RST && !((g_levels >> i) & 1) ? "  rests LOW: add the spare 10k from this wire to 5V"
                                                                    : "");
  for (const Eye& e : g_eyes) Serial.printf("  pin %d %s: %.1f V\n", e.pin, e.name, eyeVolts(e));
  Serial.printf("  M-Bus: hearing pin %d, talking pin %d, radio %s, sent=%lu blocked=%lu\n", g_hear + 1, g_talk + 1,
                g_radioSeen ? "FOUND" : "not heard", (unsigned long)g_txCount, (unsigned long)g_txBlocked);
  Serial.printf("  Five-wire: radio %s, messages=%lu, answers use %s clock, bit=%luus, read on %s\n",
                g_fiveSeen ? "FOUND" : "not heard", (unsigned long)g_messages, g_boxClocks ? "our own" : "the radio's",
                (unsigned long)g_style.bitUs, g_style.validOnRise ? "rise" : "fall");
  Serial.printf("  phone %s, talking %s, lost edges=%lu, gap=%luus\n", phone::ready() ? "connected" : "not connected",
                g_txOn ? "on" : "off", (unsigned long)g_dropped, (unsigned long)g_gapUs);
}

static void release() {
  if (g_held >= 0) pull(g_held, false);
  g_held = -1;
}

static void runCommand(const char* c) {
  unsigned long v = 0;
  if (!strcmp(c, "test")) {
    selfTest();
  } else if (!strcmp(c, "stats")) {
    printStats();
  } else if (!strcmp(c, "record")) {
    startRecording();
  } else if (!strcmp(c, "tx on") || !strcmp(c, "tx off")) {
    g_txOn = !strcmp(c, "tx on");
    memset(g_fights, 0, sizeof g_fights);
    if (!g_txOn) dropAnswer();
    Serial.printf("talking %s\n", g_txOn ? "on" : "off");
  } else if (!strcmp(c, "announce")) {
    announce();
    if (g_talk != W_SRQ && g_hear != W_SRQ) ringBell();
  } else if (sscanf(c, "line %lu", &v) == 1 && v >= 1 && v <= 5) {
    g_hear = g_talk = (int)v - 1;
    g_radioSeen = false;
    g_changer.radioGone();
    Serial.printf("M-Bus now on pin %lu\n", v);
  } else if (sscanf(c, "talk %lu", &v) == 1 && v >= 1 && v <= 5) {
    g_talk = (int)v - 1;
    Serial.printf("M-Bus: hearing pin %d, talking pin %lu\n", g_hear + 1, v);
  } else if (sscanf(c, "hold %lu", &v) == 1 && v >= 1 && v <= 5) {
    release();
    g_held = (int)v - 1;
    pull(g_held, true);
    Serial.printf("holding pin %lu low, type free to let go\n", v);
  } else if (!strcmp(c, "free")) {
    release();
    Serial.println("let go");
  } else if (!strcmp(c, "clock box") || !strcmp(c, "clock radio")) {
    g_boxClocks = !strcmp(c, "clock box");
    Serial.printf("answers use %s clock\n", g_boxClocks ? "our own" : "the radio's");
  } else if (sscanf(c, "gap %lu", &v) == 1 && v >= 20 && v <= 1000000) {
    g_gapUs = v;
    g_gapFixed = true;
    Serial.printf("gap=%luus\n", v);
  } else if (!strcmp(c, "lines on") || !strcmp(c, "lines off")) {
    g_showLines = !strcmp(c, "lines on");
    g_linesLeft = 0;
    Serial.printf("lines %s\n", g_showLines ? "on" : "off");
  } else if (*c) {
    Serial.println("commands: test | stats | record | tx on | tx off | announce | line <1-5> | talk <1-5> |\n"
                   "          hold <1-5> | free | clock box | clock radio | gap <us> | lines on | lines off");
  }
}

void setup() {
  for (int p : MOUTHS) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);  // let go of every wire
  }
  pinMode(PIN_LED, OUTPUT);
  Serial.setTxBufferSize(2048);  // so printing does not hold up the answers
  Serial.begin(115200);
  phone::begin();
  for (int p : EARS) pinMode(p, INPUT_PULLUP);
  g_levels = readLevels();
  g_rxenRest = g_levels & B_RXEN;
  for (int p : EARS) attachInterrupt(digitalPinToInterrupt(p), p == PIN_CLK ? onClock : onEdge, CHANGE);
  Serial.printf("\nbest_tree_changer: all 13 pins, Bluetooth name \"%s\". Type help for commands.\n", BT_NAME);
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
  if (g_msg.open && g_tail == g_head && micros() - g_msg.lastUs > g_gapUs)
    finishMessage(micros() - g_msg.lastUs < g_gapUs + 5000);
  serviceAnswer();
  const uint64_t now = esp_timer_get_time();
  if (g_tail == g_head) idleWork(now);
  serviceRecording(now);

  // A wire we hold for a test must follow. If the radio holds it high, let go at once.
  if (g_held >= 0 && wireHigh(g_held)) {
    Serial.printf("pin %d stays high, letting go\n", g_held + 1);
    release();
  }

  const bool found = g_radioSeen || g_fiveSeen;
  digitalWrite(PIN_LED, found || (phone::ready() && (now / 500000) % 2) ? HIGH : LOW);

  static uint32_t seenDropped = 0;
  if (g_dropped != seenDropped) {
    seenDropped = g_dropped;
    if (seenDropped) Serial.printf("WARNING: %lu changes lost, bytes may be wrong\n", (unsigned long)seenDropped);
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
