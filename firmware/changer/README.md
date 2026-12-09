# E30 CM5908 Bluetooth virtual CD changer (ESP32-WROOM-32)

An ESP32 that plugs into the BMW E30 Alpine **CM5908** radio's 13-pin changer
port, answers the radio as an **Alpine M-Bus** CD changer, and plays phone audio
over Bluetooth. Radio buttons (track up/down, play) control the phone.

**Status:** untested on a CM5908. The protocol table is built from an Alpine
7525R log (picohari) and Olstyle's packet layouts. The pin map uses the pins confirmed on 2026-12-09 (see docs/WIRING.md).
The firmware starts in **listen-only** mode so the first power-up just records
what the CM5908 actually sends.

## Layout

```
platformio.ini            ESP32 build (Arduino framework)
include/config.h          Pins, timing, LISTEN_ONLY switch
src/main.cpp              Glue + serial bus monitor
src/mbus_phy.*            ESP32 edge-timed RX (GPIO interrupt) and bit-timed TX
src/bt_audio.*            A2DP sink -> I2S PCM5102 DAC, AVRCP next/prev/play/pause
lib/mbus_core/src/        Pure C++ (runs on PC too):
  mbus_packet.*           Nibbles, checksum, hex
  mbus_decoder.*          Low-pulse widths -> packets
  changer.*               Protocol table + changer state -> replies & events
tests/                    PC tests (picohari log fixtures, decoder, changer)
docs/WIRING.md            Pin-to-pin wiring, circuits, resistor values, BOM
```

## Build and flash

```sh
pio run -t upload && pio device monitor
```

## Run the protocol tests on your Mac (no ESP32)

```sh
./tests/run_tests.sh
```

## Serial monitor (115200)

| Line | Meaning |
|---|---|
| `RX 18A` | Valid packet seen on the bus |
| `RX? 1F0` | Valid but not in the protocol table — capture these |
| `RX! 18B` | Framing/checksum error |
| `TX 982` / `TX(muted) 982` | Reply sent / would be sent (listen-only) |

Commands: `s 18` sends body `18` with checksum added; `l` toggles listen-only.

## Protocol facts used (and how sure)

| Fact | Source | Certainty |
|---|---|---|
| Bit 0 ≈ 0.6 ms low, bit 1 ≈ 1.8 ms low, 3 ms period | picohari README, Olstyle | 85% |
| Checksum = XOR of nibbles + 1, mod 16 | picohari, Olstyle; all 7525R log packets pass | 90% |
| Ping 18A → 982 | picohari | 85% |
| Radio commands: Play 11101, Pause 11102, Stop 11140, Resume 11181/11182, FF/REW 11105/11109, Repeat/Scan/Mix 114xxxxx | picohari message table (7525R) | unverified on CM5908 |
| Select 113 d tt ff | picohari message table | unverified on CM5908 |
| Off 11142 | Olstyle constant | unverified |
| FF / REW | mapped to Next / Previous track on the phone | — |
| Repeat, scan, mix | recognised, ignored | — |
| Playing status 994 tt 0 1 mm ss 000 1, Changing 9B9 d tt 0000 1 | Olstyle layouts | unverified |

## Licensing note (for a product)

This firmware's own code is original — no code from picohari (GPL-3.0) or
Olstyle. Dependencies: ESP32-A2DP (Apache-2.0) and arduino-audio-tools
(check its license; if it is GPL, replace `I2SStream` with the ESP-IDF I2S
driver before shipping a product).
