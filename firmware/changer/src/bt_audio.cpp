// Uses pschatzmann ESP32-A2DP + arduino-audio-tools (Apache-2.0 / GPL-3.0
// respectively — check arduino-audio-tools' license before selling; see README).
#include "bt_audio.h"

#include <Arduino.h>

#include "AudioTools.h"
#include "BluetoothA2DPSink.h"
#include "config.h"

namespace bt {

namespace {
I2SStream i2s;
BluetoothA2DPSink a2dp(i2s);
volatile bool g_connected = false;
volatile bool g_streaming = false;

void onConnection(esp_a2d_connection_state_t state, void*) {
  g_connected = (state == ESP_A2D_CONNECTION_STATE_CONNECTED);
  if (!g_connected) {
    g_streaming = false;
    digitalWrite(PIN_DAC_XSMT, LOW);
  }
}

void onAudioState(esp_a2d_audio_state_t state, void*) {
  g_streaming = (state == ESP_A2D_AUDIO_STATE_STARTED);
  digitalWrite(PIN_DAC_XSMT, g_streaming ? HIGH : LOW);  // no pops
}
}  // namespace

void begin() {
  pinMode(PIN_DAC_XSMT, OUTPUT);
  digitalWrite(PIN_DAC_XSMT, LOW);

  auto cfg = i2s.defaultConfig();
  cfg.pin_bck = PIN_I2S_BCK;
  cfg.pin_ws = PIN_I2S_WS;
  cfg.pin_data = PIN_I2S_DATA;
  i2s.begin(cfg);

  a2dp.set_on_connection_state_changed(onConnection);
  a2dp.set_on_audio_state_changed(onAudioState);
  a2dp.set_auto_reconnect(true);
  a2dp.start(BT_NAME);
}

bool connected() { return g_connected; }
bool streaming() { return g_streaming; }
void play() { a2dp.play(); }
void pause() { a2dp.pause(); }
void next() { a2dp.next(); }
void previous() { a2dp.previous(); }

}  // namespace bt
