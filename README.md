# mbus_probe_CM5908

MBUS decoder for plug and play BT controller using 13pin connector.

Reverse-engineering the CD-changer bus of the BMW E30's Alpine **CM5908** radio,
with the goal of a Bluetooth "virtual CD changer": an ESP32 that answers the
radio as if a changer were connected and plays phone audio through the
changer audio inputs.

> Status: **bench probing.** Pin map and protocol of the CM5908 are not confirmed yet.

**New here? Start with [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md)**: a step-by-step checklist
from ordering parts to talking to the radio.

## Background

- The CM5908 (Alpine-built, 1989–93 E30) only talks to BMW's own Alpine changers
  (BMW 82 11 1 467 002 / 88 88 1 600 220, Alpine TR1600 / TR1008).
  Pioneer changers (CDX-M30, CDX-M941ZBM / BMW 65.12-8 361 058) use the
  Pioneer bus (BSCK/BDATA/BRXEN/BSRQ/BRST) and **do not** work with it.
  Plugging a CDX-M30 into the CM5908 keeps the radio from powering on,
  most likely because a changer pin loads one of the radio's startup lines.
- The CM5908 most likely uses **Alpine M-Bus**: one wire, ~10 V idle
  (pulled up at both ends), pulled low by open collector.
  - bit 0 ≈ 0.6 ms low, bit 1 ≈ 1.8 ms low, bit period ≈ 3 ms (~325 baud)
  - packets are hex nibbles, MSB first; first nibble 1 = radio, 9 = changer
  - last nibble = XOR of all other nibbles, + 1 (wraps F → 0)
  - radio ping `18A`; expected changer reply `982`
- BMW's variant may differ from aftermarket Alpine at the command level,
  so everything here is verified against captures from the real radio.

## Repository layout

| Path | What it is |
|---|---|
| `firmware/best_tree_changer/` | **Current build.** All 13 wires: the radio's buttons control the phone, Bluetooth audio through a PCM5102A. Start with its [BUILD.md](firmware/best_tree_changer/BUILD.md). Uses its own pin numbering |
| `firmware/mbus_probe/mbus_probe.ino` | ESP32 probe: 13-pin autoscan, single-pin scan, packet sniffer, ping responder |
| `pulseview/alpine_mbus/` | sigrok / PulseView protocol decoder for M-Bus |
| `tools/test_decoder.py` | Offline test of the decoder on a simulated capture |
| `app/index.html` | Browser control panel for the probe (Chrome/Edge, USB via Web Serial) |
| `docs/BOM.md` | Parts list: resistors, transistors, mux board, later-phase parts |
| `docs/GETTING_STARTED.md` | Step-by-step checklist: install, flash, wire, scan, sniff, reply |

## Hardware

Board: classic **ESP32 DevKit (WROOM)**. Never connect a radio socket pin
directly to an ESP32 pin. ESP32 GND goes to the radio's ground wire
(power harness), not a guessed socket pin.

### All 13 pins at once (autoscan, measurement only)

```
for each socket pin n = 1..13:
    pin n --[47k]--+-- CD74HC4067 channel C(n-1)
                   +--[4.7k]-- GND

CD74HC4067 board: VCC=3V3  GND=GND  EN=GND
                  S0=GPIO16 S1=GPIO17 S2=GPIO18 S3=GPIO19  SIG=GPIO35
```

### Bus pin only (receive + transmit)

```
Voltage sense:  P --[100k]--+-- GPIO34
                            +--[10k]-- GND

Receive (Q1 2N3904):  P --[22k]--+-- Q1 base     Q1 emitter -- GND
                                 +--[10k]-- GND
                      Q1 collector --+-- GPIO27
                                     +--[10k]-- 3V3

Transmit (Q2 2N3904): GPIO25 --[1k]--+-- Q2 base  Q2 emitter -- GND
                                     +--[10k]-- GND
                      Q2 collector --[100R]-- P
```

2N3904 pinout, flat side facing you, legs down: **E B C**.
Transmit is refused until a valid packet has been seen on a 4–13 V line
(`force` overrides).

### Logic analyzer

CH0 → GPIO27 (inverted bus), CH1 → GPIO25 (ESP32 transmitting), GND → ESP32 GND.
1 MHz sample rate. Never clip it onto the radio socket.

## Build and flash (macOS)

```bash
brew install arduino-cli
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
cd ~/mbus_probe_CM5908
PORT=$(ls /dev/cu.usbserial-* /dev/cu.wchusbserial* /dev/cu.SLAB_USBtoUART 2>/dev/null | head -n1); echo "Using $PORT"; arduino-cli compile --fqbn esp32:esp32:esp32 firmware/mbus_probe && arduino-cli upload -p "$PORT" --fqbn esp32:esp32:esp32 firmware/mbus_probe && arduino-cli monitor -p "$PORT" -c baudrate=115200
```

### Serial commands (115200 baud)

| Command | Does |
|---|---|
| `autoscan` | All 13 pins through the mux, once a second: volts, pulse count, verdict |
| `scan` | Single probe wire P: volts + pulses twice a second |
| `sniff` | Decode and print packets (default) |
| `auto on` / `auto off` | Reply `982` to every ping `18A` |
| `send 982` | Transmit hex exactly as typed |
| `sendc 98` | Transmit hex and append the checksum |
| `delay 10` | Reply delay after a ping (ms) |
| `widths on` / `widths off` | Print raw pulse widths per packet |
| `force` | Allow transmit before the bus is confirmed |
| `status`, `help` | |

## Browser app

`app/index.html` is a single-page control panel for the probe sketch. It talks
to the ESP32 over USB with Web Serial, so it needs **Google Chrome or Microsoft Edge**
(Safari and Firefox don't support Web Serial). No install, no firmware change.

```bash
open -a "Google Chrome" ~/mbus_probe_CM5908/app/index.html
```

- **Connect ESP32**: pick the ESP32's USB serial port (115200 baud). Close
  `arduino-cli monitor` / the Arduino serial monitor first, because only one program can hold the port.
- **Demo mode**: simulated ESP32 + radio (bus on pin 7) to try everything without hardware.
- **Controls**: autoscan / scan / sniff, auto-reply 982, reply delay, pulse widths,
  send hex with automatic checksum, force transmit (asks first).
- **Pin map**: live volts, min/max, pulses and running total per pin, bus row highlighted,
  your own labels per pin; saved in the browser. Single-probe readings can be saved to any pin.
- **Packet log**: decoded RX/TX packets with checksum status and pulse widths.
- **Export**: pin map CSV, packet log CSV, console .txt.

## PulseView decoder

```bash
mkdir -p ~/Library/Application\ Support/libsigrokdecode/decoders
cp -R ~/mbus_probe_CM5908/pulseview/alpine_mbus ~/Library/Application\ Support/libsigrokdecode/decoders/
```

Restart PulseView, add the **Alpine M-Bus** decoder, assign BUS to CH0.
Polarity: `inverted` for the Q1/GPIO27 signal, `normal` for a divided copy of the bus.
Rows: bits (with pulse width), nibbles, packets (`18A  radio ping  OK`).

Test without hardware: `python3 tools/test_decoder.py`

## Plan

1. Bench setup: CM5908 on a fused 12 V supply, changer unplugged.
2. Map the 13-pin socket: grounds (continuity, radio off), voltages off / on / CD pressed (`autoscan` or multimeter).
3. Optional: find which Pioneer-changer pin stops the radio from starting (resistance check, then one pin at a time through 1k).
4. Scope the bus candidate: pulse widths, high/low levels.
5. Build the probe, confirm the bus pin with `autoscan` / `scan`.
6. Capture the radio's ping (power-cycle, press CD); save `.sr`.
7. Answer it (`auto on`), log what the radio asks next, add replies until it enters CD mode.
   If the radio ignores standard replies: capture a real BMW Alpine changer.
8. Audio into the changer inputs at the right level.
9. Bluetooth: A2DP → PCM5102A, AVRCP mapped to the radio's track buttons.
10. Car-safe: watchdog releases the bus, series resistors, fused 12 V + buck, enclosure.

## References

- Jörg Hohensohn, *The Alpine M-Bus Protocol* — http://www.hohensohn.info/mbus/
- Olstyle (Oliver Mueller), Alpine MBus for Arduino — https://github.com/Olstyle/MBus
  (forked as https://github.com/danmoussa/MBus_Alpine_bmw). Confirms ping `18` → reply `98`
  (checksum appended on the wire → `18A` / `982`), then the radio asks `19` and the changer
  answers with changed-CD `9B9…`, CD status `9C0…` and playing-track `994…` messages.
- picohari, ATmega128 Alpine M-Bus emulator — https://github.com/picohari/atmega128_alpine-mbus-emulator
- Pelican Parts, BMW E30/E36 CD changer installation (radio/changer compatibility)
