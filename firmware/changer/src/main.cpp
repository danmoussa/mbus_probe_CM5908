// E30 CM5908 Bluetooth "virtual CD changer" — ESP32-WROOM-32.
//
// Serial monitor (115200) doubles as an M-Bus capture tool:
//   RX 18A          valid packet from the bus
//   RX! 18B         framing or checksum error
//   RX? 1F0         valid but not in protocol table (please report)
//   TX 982          packet we sent
// Serial commands:
//   s <hex>         send body <hex> with checksum added, e.g. "s 18"
//   l               toggle listen-only (stop transmitting)
#include <Arduino.h>

#include "bt_audio.h"
#include "changer.h"
#include "config.h"
#include "mbus_phy.h"

static mbus::Changer g_changer;
static bool g_listenOnly = LISTEN_ONLY;

static void logPacket(const char* tag, const mbus::Packet& p) {
  char buf[40];
  p.toHex(buf, sizeof(buf));
  Serial.printf("%10lu %s %s\n", (unsigned long)millis(), tag, buf);
}

static void transmit(const mbus::Output& out) {
  for (size_t i = 0; i < out.replyCount; ++i) {
    logPacket(g_listenOnly ? "TX(muted)" : "TX", out.replies[i]);
    if (!g_listenOnly) phy::send(out.replies[i]);
  }
}

static void handleEvent(mbus::Event e) {
  switch (e) {
    case mbus::Event::Play: bt::play(); break;
    case mbus::Event::Pause:
    case mbus::Event::Stop: bt::pause(); break;
    case mbus::Event::Next: bt::next(); break;
    case mbus::Event::Prev: bt::previous(); break;
    default: break;
  }
}

static void handleSerial() {
  static char line[48];
  static size_t n = 0;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c != '\n' && c != '\r') {
      if (n < sizeof(line) - 1) line[n++] = c;
      continue;
    }
    line[n] = '\0';
    n = 0;
    if (line[0] == 's' && line[1] == ' ') {
      mbus::Packet p = mbus::Packet::withChecksum(line + 2);
      if (p.len) {
        logPacket("TX(manual)", p);
        phy::send(p);
      }
    } else if (line[0] == 'l') {
      g_listenOnly = !g_listenOnly;
      Serial.printf("listen-only %s\n", g_listenOnly ? "ON" : "OFF");
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  Serial.println("\nE30 Changer: M-Bus virtual changer starting");
  Serial.printf("listen-only %s\n", g_listenOnly ? "ON" : "OFF");
  phy::begin(PIN_MBUS_RX, PIN_MBUS_TX);
  bt::begin();
}

void loop() {
  phy::RxFrame f;
  while (phy::receive(f)) {
    if (!f.ok) {
      logPacket("RX!", f.packet);
      continue;
    }
    mbus::Output out;
    if (f.packet.fromRadio()) g_changer.onRadioPacket(f.packet, out);
    logPacket(out.unknown ? "RX?" : "RX", f.packet);
    transmit(out);
    handleEvent(out.event);
  }

  g_changer.setPlaying(bt::streaming());

  static uint32_t lastTick = 0;
  if (millis() - lastTick >= 1000) {
    lastTick += 1000;
    mbus::Output out;
    g_changer.tick1s(out);
    transmit(out);
  }

  // LED: solid = phone connected, blink = waiting for phone.
  digitalWrite(PIN_LED, bt::connected() ? HIGH : (millis() / 500) % 2);
  handleSerial();
  delay(1);
}
