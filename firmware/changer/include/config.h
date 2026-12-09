// Pin and timing configuration — ESP32-WROOM-32 DevKit (38-pin or 30-pin).
// Wiring for each pin is in docs/WIRING.md (confirmed pins, 2026-12-09).
#pragma once
#include <stdint.h>

// ---- M-Bus interface (through the transistor level shifter) ----
// RX: radio PACKOUT B (13-pin B4, back-of-board view) -> Q2 -> GPIO34. Inverted: GPIO HIGH = bus LOW.
constexpr int PIN_MBUS_RX = 34;   // input-only pin; external 10k pull-up to 3V3
// TX: GPIO27 -> Q1 -> radio PACKIN B (13-pin B3, back-of-board view). GPIO HIGH = pull bus LOW.
constexpr int PIN_MBUS_TX = 27;

// ---- I2S to PCM5102A DAC ----
constexpr int PIN_I2S_BCK = 26;
constexpr int PIN_I2S_WS = 25;    // LRCK
constexpr int PIN_I2S_DATA = 22;  // DIN
constexpr int PIN_DAC_XSMT = 21;  // DAC soft-mute: LOW = muted, HIGH = playing

// ---- Status LED (on-board LED on most DevKits) ----
constexpr int PIN_LED = 2;

// ---- Bluetooth ----
constexpr const char* BT_NAME = "E30 Changer";

// ---- M-Bus timing (microseconds). Bus-LOW widths. ----
// Sources: picohari README (0.6 / 1.8 ms), Olstyle MBus (600+2400, 1800+1200).
constexpr uint32_t MBUS_ZERO_LOW_US = 600;
constexpr uint32_t MBUS_ONE_LOW_US = 1800;
constexpr uint32_t MBUS_BIT_PERIOD_US = 3000;
constexpr uint32_t MBUS_IDLE_BEFORE_TX_US = 6000;  // bus quiet before we talk

// true = only listen and log (no transmit). Safe first power-up on the radio.
// Toggle at runtime with serial command "l", or set false once captures look right.
constexpr bool LISTEN_ONLY = true;
