#pragma once
#include "Arduino.h"
#include "ESP_I2S.h"
enum esp_a2d_connection_state_t { ESP_A2D_CONNECTION_STATE_DISCONNECTED, ESP_A2D_CONNECTION_STATE_CONNECTED };
enum esp_a2d_audio_state_t { ESP_A2D_AUDIO_STATE_STOPPED, ESP_A2D_AUDIO_STATE_STARTED };
struct BluetoothA2DPSink {
  BluetoothA2DPSink(I2SClass&) {}
  void next() { PHONE_CALLS += "next "; }
  void previous() { PHONE_CALLS += "previous "; }
  void play() { PHONE_CALLS += "play "; }
  void pause() { PHONE_CALLS += "pause "; }
  void set_on_connection_state_changed(void (*)(esp_a2d_connection_state_t, void*)) {}
  void set_on_audio_state_changed(void (*)(esp_a2d_audio_state_t, void*)) {}
  void set_sample_rate_callback(void (*)(uint16_t)) {}
  void set_auto_reconnect(bool) {}
  void start(const char*) {}
};
