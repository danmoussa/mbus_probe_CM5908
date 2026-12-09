# Wiring — ESP32-WROOM-32 to CM5908 13-pin (confirmed pins, 2026-12-09)

Replaces the Theory D wiring. Eight pins are confirmed by board tracing; five are
still unknown and get **nothing connected** until measured.

## 1. Pin map (back-of-board view, as Daniel measured it)

The back of the board is mirrored left-right compared with looking into the socket.

```
                    [ T ]
                      ?   ── not connected

[ A1 ]          [ A2 ]          [ A3 ]       [ A4 ]
  L ◄ audio      GND ◄ audio     ?  n/c       ?  n/c
                 return

[ B1 ]          [ B2 ]          [ B3 ]       [ B4 ]
 MUTE  n/c       ?  n/c         PACKIN B     PACKOUT B
                                ◄ TX (we     ► RX (radio
                                talk)        talks)

[ C1 ]          [ C2 ]          [ C3 ]       [ C4 ]
  R ◄ audio      IGN ► enable    ?  n/c       BATT (not used
                 (box on/off)                 for box power)

   Metal shell = cable shield = ground
```

| Pin | Function | Certainty | Box connection |
|---|---|---|---|
| A1 | Audio L in | Confirmed (goes to coupling capacitor) | T1 secondary hot via R12 470 Ω |
| C1 | Audio R in | Confirmed (goes to coupling capacitor) | T2 secondary hot via R13 470 Ω |
| A2 | GND | Confirmed | T1 + T2 secondary cold (audio return) |
| B3 | PACKIN B (radio receives) | Confirmed name; direction 60% | Q1 collector via R10 100 Ω (TX) |
| B4 | PACKOUT B (radio transmits) | Confirmed name; direction 60% | R5 47k → Q2 (RX) |
| C2 | IGN, switched 12 V | Confirmed | R3 22k → Q3 base (power enable only) |
| C4 | BATT, constant 12 V | Confirmed | Nothing at first (see power) |
| B1 | MUTE | Confirmed name; direction unknown | **Nothing** — measure first |
| T, A3, A4, B2, C3 | Unknown | — | **Nothing** — tape each end |
| Shell | Shield / ground | 85% (BMW factory diagram) | Box GND |

If B3 and B4 turn out to be the same wire inside the radio (single-wire M-Bus),
nothing changes: RX and TX sit on the same line and the firmware ignores its own echo.

## 2. Rules learned on 2026-12-09

1. **Own power, like BMW's changer.** The factory changer had its own fused
   +12 V and ground, not through the 13-pin cable. The box does the same:
   a separate fused constant +12 V wire, switched on by C2 IGN.
2. **One ground at the radio.** BMW SI 65 03 87: radio and amp share one ground
   bolted to the back of the radio; grounding elsewhere causes speaker noise.
   Run the box's power ground to that same point.
3. **Don't load any pin at power-up.** A wrong (Pioneer) changer doesn't blow the
   radio's fuse — the radio simply won't turn on. Something on the 13-pin holds it
   off. Our box only connects high-impedance inputs and an off-by-default
   transistor, and the firmware starts in listen-only mode.
4. **Near-zero drain when off.** BMW bulletins blame add-on electronics for dead
   batteries. The P-MOSFET switch cuts everything when IGN is off.
5. **Route the data cable down the left side** of the car (SI 65 05 89: right side
   causes whine).

## 3. ESP32 pins

| ESP32 pin | Connects to | Notes |
|---|---|---|
| 5V / VIN | Buck output 5.0 V | Set buck to 5.0 V **before** connecting |
| GND | Box GND | |
| 3V3 | R7 10k pull-up (RX) | |
| GPIO34 | Q2 collector (M-Bus RX) | Input-only. HIGH = bus low |
| GPIO27 | R8 4.7k → Q1 base (M-Bus TX) | HIGH = pull bus low |
| GPIO26 | DAC BCK | I2S |
| GPIO25 | DAC LCK (WS) | I2S |
| GPIO22 | DAC DIN | I2S |
| GPIO21 | DAC XSMT | LOW = muted |
| GPIO2 | On-board LED | Solid = phone connected |

## 4. Circuits

### 4a. Power — own fused feed, switched by C2 IGN

```
 +12 V constant (own wire, fused) ──[F1 1A]──►|D1 SS34──┬─────────┬──── S  Q4 IRF9540N
                                                        │         │        D ──► BUCK IN+
                                                   D2 SMBJ18A  C1 100µF/35V     BUCK IN− ─► GND
                                                        │      C2 100nF    BUCK OUT 5.0V ─► ESP32, DAC
                                                       GND        │
                                        R1 100k between Q4 Source and Gate
                                        Q4 Gate ──[R2 10k]── Q3 collector, Q3 emitter ─► GND
 C2 IGN ──[R3 22k]── Q3 base ──[R4 47k]── GND

 Box GND ──► radio's ground point (same bolt as the radio/amp ground)
```

- IGN on → Q3 on → Q4 on → box powered. IGN off → ~0 mA.
- Q3 draws well under 1 mA from C2, so the radio's IGN pin is only a signal.
- Bench: the "own wire" is simply the bench supply +12 V.

### 4b. M-Bus receive (B4 PACKOUT B → GPIO34)

```
 B4 ──[R5 47k]──┬── Q2 base (2N3904)        Q2 emitter ─► GND
                └─[R6 10k]── GND            Q2 collector ──┬──► GPIO34
                                                           └──[R7 10k]── 3V3
```
Bus idle (~10 V) → GPIO34 LOW. Bus low → GPIO34 HIGH. Load on the bus ≈ 57 kΩ.

### 4c. M-Bus transmit (GPIO27 → B3 PACKIN B)

```
 GPIO27 ──[R8 4.7k]──┬── Q1 base (2N3904)   Q1 emitter ─► GND
                     └─[R9 47k]── GND       Q1 collector ──[R10 100Ω]──► B3
 (R11 2.2k from B3 to switched 12 V — NOT FITTED at first; fit only if the
  radio doesn't pull B3 up itself.)
```
Open collector: we only ever pull down. R9 keeps Q1 off while the ESP32 boots.

### 4d. Audio — DAC through isolation transformers

```
 PCM5102 LOUT ── T1 primary ── secondary hot ──[R12 470Ω]──► A1 (L)
 PCM5102 AGND ── T1 primary ── secondary cold ─────────────► A2 (GND)
 PCM5102 ROUT ── T2 primary ── secondary hot ──[R13 470Ω]──► C1 (R)
 PCM5102 AGND ── T2 primary ── secondary cold ─────────────► A2 (GND)
```
- Transformers break the ground loop (the ~600 ms "ping" other builders reported).
- Level: BMW's Alpine changer outputs **500 mV**; the PCM5102 gives up to ~2.1 V.
  Start with phone volume ~25 %, or add a 30k resistor in series with each channel.
- PCM5102 pads: FLT = L, DEMP = L, FMT = L, SCK = GND, XSMT → GPIO21.

## 5. Parts list

| Ref | Part | Qty |
|---|---|---|
| U1 | ESP32-WROOM-32 DevKit | 1 |
| U2 | PCM5102A DAC module (GY-PCM5102) | 1 |
| U3 | MP1584EN buck, set 5.0 V | 1 |
| T1, T2 | 1:1 600 Ω audio transformer (or one stereo ground-loop isolator) | 2 |
| Q1, Q2, Q3 | 2N3904 | 3 |
| Q4 | IRF9540N P-MOSFET | 1 |
| D1 | SS34 Schottky | 1 |
| D2 | SMBJ18A TVS | 1 |
| F1 | 1 A fuse + inline holder (not higher) | 1 |
| R1 100k · R2/R6/R7 10k · R3 22k · R4/R5/R9 47k · R8 4.7k · R10 100 Ω · R11 2.2k (optional) · R12/R13 470 Ω | ¼ W | |
| C1 100 µF/35 V · C2 100 nF | | |

## 6. Bring-up order

1. **Finish the pin map:** power-on voltages on T, A3, A4, B2, C3 and B1 (MUTE).
   Continuity-check your cable for a pin 12 ↔ 13 swap.
2. ESP32 alone on USB: pair "E30 Changer", headphones on the DAC — music plays.
3. Bus circuits on the bench, no radio: 12 V through 2.2k to B3 node; `s 18` →
   PulseView decodes `18A`.
4. Radio, listen-only (default). Bench supply 12 V, **1 A limit**, code ready.
   Log every packet on B4.
5. Type `l` to enable transmit. Expect `RX 18A` / `TX 982` and the CD option.
6. Select CD, play from phone, check level and noise.

## 7. Safety

- Power off before plugging or unplugging anything.
- Never short any pin to ground (the illumination short killed a radio transistor).
- Fuse 1 A or less — the spare board burned with an oversized fuse.
