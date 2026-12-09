# Wiring — ESP32-WROOM-32 to CM5908 13-pin (Theory D)

> **Theory D is not measured yet.** Do the power-on voltage passes on a
> working CM5908 first (`claude/cm5908-13pin-map-theory-d.md` in the project).
> If any pin's function differs, move that wire — the circuits stay the same.

## 1. The 13-pin map this wiring assumes

```
                    [ T ]
                  5V Power  ──► power switch (turns box on with radio)

[ A1 ]       [ A2 ]       [ A3 ]       [ A4 ]
   L ◄ audio  NOT USED     NOT USED     NOT USED

[ B1 ]       [ B2 ]       [ B3 ]       [ B4 ]
  BATT ► pwr  PACKOUT B►RX PACKIN B◄TX  IN-GND ◄ audio L return

[ C1 ]       [ C2 ]       [ C3 ]       [ C4 ]
   R ◄ audio  NOT USED     NOT USED     IN-GND ◄ audio R return

   Metal shell = chassis GND ─► box GND
```

**Sound path:** phone → Bluetooth → ESP32 → DAC → **L (A1) and R (C1)** → radio → speakers.

**NOT USED** = A2 (FL), A3 (FR), A4 (MUTE), C2 (RL), C3 (RR). These carry sound
*out* of the radio to the car's amps — the radio handles them itself. Connect
nothing to them; tape or heat-shrink each wire end.

## 2. Pin-to-pin table

| 13-pin | Function (Theory D) | Goes to | Via |
|---|---|---|---|
| B1 | BATT (constant 12 V) | Power input | F1 fuse → D1 → Q4 P-MOSFET → buck |
| T | 5V Power (radio on) | Q3 base | R3 22k (R4 47k base→GND) |
| Shell | Chassis GND | Box GND (ESP32 GND, buck GND, Q1–Q3 emitters) | wire |
| B2 | PACKOUT B (radio talks) | GPIO34 | R5 47k → Q2 (inverter) |
| B3 | PACKIN B (we talk) | GPIO27 | Q1 open collector, R10 100 Ω |
| A1 | Audio L in | DAC LOUT | T1 transformer, R12 470 Ω |
| B4 | IN-GND | T1 secondary cold | wire |
| C1 | Audio R in | DAC ROUT | T2 transformer, R13 470 Ω |
| C4 | IN-GND | T2 secondary cold | wire |
| A2, A3, A4, C2, C3 | NOT USED (FL, FR, MUTE, RL, RR — radio outputs) | nothing — tape ends | — |

| ESP32 pin | Connects to | Notes |
|---|---|---|
| 5V / VIN | Buck output 5.0 V | Set buck to 5.0 V **before** connecting |
| GND | Box GND | |
| 3V3 | R7 10k pull-up (RX) | |
| GPIO34 | Q2 collector (M-Bus RX) | Input-only pin. HIGH = bus low |
| GPIO27 | R8 4.7k → Q1 base (M-Bus TX) | HIGH = pull bus low |
| GPIO26 | DAC BCK | I2S |
| GPIO25 | DAC LCK (WS) | I2S |
| GPIO22 | DAC DIN | I2S |
| GPIO21 | DAC XSMT | LOW = muted (no pops) |
| GPIO2 | On-board LED | Solid = phone connected |

## 3. Circuits

### 3a. Power — on only when the radio is on, no battery drain

```
 B1 BATT ──[F1 1A]──►|D1 SS34──┬──────────────┬───── S  Q4 IRF9540N (P-ch)
                               │              │         D ───────► BUCK IN+
                          D2 SMBJ18A      C1 100µF/35V              BUCK IN− ─► GND
                          (TVS) │         C2 100nF        BUCK OUT+ 5.0V ─► ESP32 5V, DAC VIN
                               GND            │                    BUCK OUT− ─► GND
                                              │
                               R1 100k  between Q4 Source and Gate
                               Q4 Gate ──[R2 10k]── Q3 collector
                                                    Q3 2N3904 emitter ─► GND
 T 5V Power ──[R3 22k]── Q3 base ──[R4 47k]── GND
```

- Radio on → T goes high → Q3 on → Q4 gate pulled to ~1 V → Q4 on → box powered.
- Radio off → Q3 off → R1 holds Q4 off → ~0 mA drain.
- Works whether T turns out to be 5 V or switched 12 V (Q3 turns on above ~1 V).
- Q4 gate stays within ±20 V up to a 16 V system.

### 3b. M-Bus receive (B2 → GPIO34)

```
 B2 ──[R5 47k]──┬── Q2 base (2N3904)
                │
             [R6 10k]
                │
               GND        Q2 emitter ─► GND
                          Q2 collector ──┬──► GPIO34
                                         └──[R7 10k]── 3V3
```

Alternative (Hohensohn's own input): bus → 10k → MCU pin, with a zener to GND.
He used 4.7 V for 5 V logic — for the ESP32 it would have to be a 3.3 V zener.
Our transistor version avoids zener tolerance problems at 3.3 V.

Bus idle (~10 V) → Q2 on → GPIO34 LOW. Bus pulled low → Q2 off → GPIO34 HIGH.
Switching point ≈ 3.7 V on the bus. Input load ≈ 57 kΩ (barely touches the bus).

### 3c. M-Bus transmit (GPIO27 → B3)

```
 GPIO27 ──[R8 4.7k]──┬── Q1 base (2N3904)
                     │
                 [R9 47k]          Q1 emitter ─► GND
                     │             Q1 collector ──[R10 100Ω]──► B3
                    GND
                                   (R11 2.2k from B3 to switched 12 V — NOT FITTED at
                                    first. Hohensohn's interface pulls the bus up with
                                    2.2k to +12 V (text: ~1.8k at each end). Fit it if
                                    the radio ignores us.)
```

GPIO27 HIGH → Q1 on → bus pulled low (open collector: we only ever pull down,
never push voltage onto the radio). R9 keeps Q1 off while the ESP32 boots.

**If B2 and B3 are the same wire** (single-wire M-Bus, likely since PACKOUT B and
PACKIN B join inside the radio): nothing changes. RX and TX simply sit on the same
line, and the firmware ignores its own echo.

### 3d. Audio — DAC through isolation transformers

```
 PCM5102 module            T1 (1:1, 600 Ω)
 LOUT ──────────────── primary ─── secondary hot ──[R12 470Ω]──► A1 (L)
 AGND ──────────────── primary ─── secondary cold ─────────────► B4 (IN-GND)

 ROUT ──────────────── T2 primary ─ secondary hot ──[R13 470Ω]─► C1 (R)
 AGND ──────────────── T2 primary ─ secondary cold ────────────► C4 (IN-GND)
```

- Transformers break the ground loop between the ESP32 power ground and the
  radio's audio ground — the fix for the ~600 ms "ping" noise other builders
  reported. A ready-made stereo car "ground loop isolator" contains T1 + T2.
- PCM5102 outputs up to ~2.1 V RMS. Start with phone volume ~70 %. If the radio
  distorts, add a 4.7k resistor from A1 to B4 and C1 to C4 (forms a divider).

PCM5102 module settings (solder pads on the GY-PCM5102 board):
FLT = L, DEMP = L, FMT = L (I2S), SCK = GND (internal PLL),
XSMT → wire to GPIO21 (open the XSMT pad bridge if fitted).

## 4. Parts list (BOM)

| Ref | Part | Qty | Notes |
|---|---|---|---|
| U1 | ESP32-WROOM-32 DevKit | 1 | You have it |
| U2 | PCM5102A I2S DAC module (GY-PCM5102) | 1 | ~$6 |
| U3 | MP1584EN buck module (or LM2596) | 1 | Set 5.0 V |
| T1, T2 | 1:1 600 Ω audio isolation transformer | 2 | Or one stereo ground-loop isolator |
| Q1, Q2, Q3 | 2N3904 NPN | 3 | BC547 also fine (check pinout) |
| Q4 | IRF9540N P-MOSFET | 1 | TO-220, breadboard friendly |
| D1 | SS34 Schottky (or 1N5819) | 1 | Reverse-polarity protection |
| D2 | SMBJ18A TVS | 1 | Load-dump/spike clamp |
| F1 | 1 A fuse + holder (or 500 mA polyfuse) | 1 | **Not higher** |
| R1 | 100 kΩ | 1 | |
| R2, R6, R7 | 10 kΩ | 3 | |
| R3 | 22 kΩ | 1 | |
| R4, R5, R9 | 47 kΩ | 3 | |
| R8 | 4.7 kΩ | 1 | |
| R10 | 100 Ω | 1 | |
| R11 | 2.2 kΩ | 1 | Optional changer-side pull-up to 12 V (Hohensohn), not fitted at first |
| R12, R13 | 470 Ω | 2 | |
| C1 | 100 µF / 35 V electrolytic | 1 | |
| C2 | 100 nF ceramic | 1 | |
| — | Your 13-pin cable tail, breadboard, heat-shrink | | |

All resistors ¼ W, 5 %.

## 5. Bring-up order (do not skip)

1. **Measure Theory D** on a working CM5908 (three voltage passes). Fix this map.
2. **ESP32 alone on USB**: flash, pair phone to "E30 Changer", headphones on
   the DAC outputs (before the transformers) — music should play.
3. **Bus circuits on the bench, no radio**: bench supply 12 V through 2.2 kΩ to
   the B3 node (fake pull-up). Logic analyzer on that node through a
   100k/22k divider. Serial command `s 18` → PulseView should decode `18A`.
4. **Radio, listen-only** (`LISTEN_ONLY = true`, the default). Bench supply
   12 V, **1 A limit**, anti-theft code ready. Power the radio: serial monitor
   prints every packet the CM5908 sends. Save that log — it replaces the 7525R
   guesses in `changer.cpp`.
5. **Enable transmit**: type `l` in the serial monitor. Expect `RX 18A` /
   `TX 982`, and the radio's CD option should appear.
6. **Audio**: select CD on the radio, play from the phone, check level and noise.

## 6. Safety

- Power off before plugging or unplugging anything.
- Never short any pin to ground, especially the radio's illumination line.
- Fuse at 1 A or less — the spare board burned with an oversized fuse.
