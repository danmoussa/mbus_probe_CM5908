# Bill of materials: CM5908 M-Bus probe

All resistors: 1/4 W metal film, 1 %. Every value below is a standard E12 value
and is included in common assorted resistor kits.

## Resistors

| Value | Qty | Where it goes |
|---|---|---|
| 47 kΩ | 13 | Autoscan dividers, one per socket pin (top) |
| 4.7 kΩ | 13 | Autoscan dividers, one per socket pin (bottom, to GND) |
| 100 kΩ | 1 | Probe voltage sense (P → GPIO34) |
| 22 kΩ (or 20 kΩ) | 1 | Receive: P → Q1 base |
| 10 kΩ | 4 | Voltage sense to GND · Q1 base to GND · Q1 pull-up to 3V3 · Q2 base to GND |
| 1 kΩ | 1 | Transmit: GPIO25 → Q2 base |
| 100 Ω | 1 | Transmit: Q2 collector → P |
| 1 kΩ (extra) | 3–5 | Series resistors for the one-pin-at-a-time changer test (Phase 2) |

Total: 13 × 47k, 13 × 4.7k, 4 × 10k, 1 × 100k, 1 × 22k, 1–6 × 1k, 1 × 100Ω.

**Easiest way to buy:** one assorted 1/4 W metal-film resistor kit (about 600 pieces,
30 values, typically 20 of each value). It covers every value here, including the
13 × 47k and 13 × 4.7k, with spares.

## Other parts

| Part | Qty | Notes |
|---|---|---|
| ESP32 DevKit (ESP32-WROOM, classic ESP32) | 1 | Classic ESP32 needed later for Bluetooth A2DP (not S3/C3) |
| 2N3904 NPN transistor | 2 (buy 10+) | Q1 receive, Q2 transmit |
| CD74HC4067 16-channel mux breakout | 1 | Only for 13-pin autoscan |
| Breadboard (full size) | 1–2 | |
| Male-male + male-female jumper wires | 1 pack | |

## Example Amazon listings (checked Dec 2026)

Any equivalent part works. These are just examples that match the specs above.

| Part | Example listing |
|---|---|
| Mux board (2-pack) | https://www.amazon.com/DEVMO-CD74HC4067-Channel-Multiplexer-Breakout/dp/B07R55JMDR |
| Resistor kit (BOJACK 1350 pcs, 50 values, 1% 1/4W metal film; Amazon stock) | https://www.amazon.com/BOJACK-Resistor-Ohm-5-6M-Resistors-Assortment/dp/B07P3MFG5D |
| Resistor kit (600 pcs, 30 values; slower shipping) | https://www.amazon.com/Resistance-Kinds-Resistor-Assortment-resistors/dp/B099W6BTCX |
| 2N3904 (100-pack) | https://www.amazon.com/Chanzon-N-Channel-Bipolar-Junction-Transistor/dp/B083TNW1M1 |
| ESP32-WROOM-32 USB-C (3-pack, ELEGOO) | https://www.amazon.com/clp/B0D8T53CQ5 |
| ESP32-WROOM-32 USB-C (3-pack, AITRIP, backup) | https://www.amazon.com/clp/B0CR5Y2JVD |
| Expansion board for 30-pin ESP32 (3-pack, screw terminals + headers) | https://www.amazon.com/Expansion-Breakout-Terminal-Compatible-Development/dp/B0CYZWW78B |
| Breadboards + M-M / M-F / F-F wires | https://www.amazon.com/Solderless-Breadboard-Boards-Flexible-Jumper/dp/B0GVD11LSS |

Note: most 30-value kits have **20 kΩ but not 22 kΩ**. Use 20 kΩ for the Q1 base
resistor; it works the same (bus "high" threshold becomes ~2 V instead of ~3.7 V).

## Later phases (not needed yet)

| Part | Qty | Phase |
|---|---|---|
| 10 µF electrolytic or film capacitors | 4 | Audio coupling into the changer audio inputs |
| PCM5102A I2S DAC board | 1 | Bluetooth audio out |
| 12 V → 5 V buck converter + inline fuse holder | 1 | In-car power |
