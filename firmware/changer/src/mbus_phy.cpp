#include "mbus_phy.h"

#include <Arduino.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "config.h"

namespace phy {

namespace {

struct PulseEvt {
  uint32_t lowUs;
  int64_t endUs;
};

int g_rx = -1, g_tx = -1;
QueueHandle_t g_pulseQ, g_frameQ, g_txQ;
volatile int64_t g_lastEdgeUs = 0;
volatile int64_t g_lowStartUs = 0;
volatile bool g_txActive = false;

// GPIO HIGH on RX pin = bus LOW (Q2 inverts).
void IRAM_ATTR onRxEdge() {
  int64_t now = esp_timer_get_time();
  g_lastEdgeUs = now;
  if (g_txActive) return;  // ignore our own echo on a single-wire bus
  if (digitalRead(g_rx)) {
    g_lowStartUs = now;  // bus went low
  } else if (g_lowStartUs) {
    PulseEvt e{(uint32_t)(now - g_lowStartUs), now};
    g_lowStartUs = 0;
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(g_pulseQ, &e, &woken);
    if (woken) portYIELD_FROM_ISR();
  }
}

void decodeTask(void*) {
  mbus::Decoder dec;
  for (;;) {
    PulseEvt e;
    if (xQueueReceive(g_pulseQ, &e, pdMS_TO_TICKS(1)) == pdTRUE) {
      dec.pulse(e.lowUs, (uint64_t)e.endUs);
    }
    RxFrame f;
    mbus::DecodeResult r = dec.poll((uint64_t)esp_timer_get_time(), f.packet);
    if (r != mbus::DecodeResult::None) {
      f.ok = (r == mbus::DecodeResult::Packet);
      xQueueSend(g_frameQ, &f, 0);
    }
  }
}

void sendBit(bool one) {
  uint32_t low = one ? MBUS_ONE_LOW_US : MBUS_ZERO_LOW_US;
  digitalWrite(g_tx, HIGH);  // Q1 on -> bus low
  delayMicroseconds(low);
  digitalWrite(g_tx, LOW);   // release -> bus high
  delayMicroseconds(MBUS_BIT_PERIOD_US - low);
}

void txTask(void*) {
  for (;;) {
    mbus::Packet p;
    xQueueReceive(g_txQ, &p, portMAX_DELAY);
    while (!idleFor(MBUS_IDLE_BEFORE_TX_US)) vTaskDelay(1);
    g_txActive = true;
    for (size_t i = 0; i < p.len; ++i) {
      for (int b = 3; b >= 0; --b) sendBit((p.n[i] >> b) & 1);
    }
    delayMicroseconds(500);
    g_lowStartUs = 0;
    g_txActive = false;
  }
}

}  // namespace

void begin(int rxPin, int txPin) {
  g_rx = rxPin;
  g_tx = txPin;
  pinMode(g_tx, OUTPUT);
  digitalWrite(g_tx, LOW);  // never hold the bus low at boot
  pinMode(g_rx, INPUT);     // GPIO34: external 10k pull-up to 3V3
  g_pulseQ = xQueueCreate(128, sizeof(PulseEvt));
  g_frameQ = xQueueCreate(16, sizeof(RxFrame));
  g_txQ = xQueueCreate(16, sizeof(mbus::Packet));
  g_lastEdgeUs = esp_timer_get_time();
  attachInterrupt(digitalPinToInterrupt(g_rx), onRxEdge, CHANGE);
  // Core 1: away from the Bluetooth stack on core 0.
  xTaskCreatePinnedToCore(decodeTask, "mbus_rx", 4096, nullptr, 4, nullptr, 1);
  xTaskCreatePinnedToCore(txTask, "mbus_tx", 4096, nullptr, 5, nullptr, 1);
}

bool receive(RxFrame& out) {
  return xQueueReceive(g_frameQ, &out, 0) == pdTRUE;
}

void send(const mbus::Packet& p) { xQueueSend(g_txQ, &p, pdMS_TO_TICKS(50)); }

bool idleFor(uint32_t us) {
  bool busHigh = digitalRead(g_rx) == LOW;
  return busHigh && (esp_timer_get_time() - g_lastEdgeUs) >= (int64_t)us;
}

}  // namespace phy
