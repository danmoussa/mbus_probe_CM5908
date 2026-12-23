# ESP32 to 13-pin changer port ("best tree")

An ESP32 that tells the radio "I am a CD changer", with phone audio over Bluetooth
into the changer audio pins.

**Building it for the first time? Use [BUILD.md](BUILD.md).**

| Build | Who plays the music | Transistors and resistors | Radio's next / previous | Guide |
|---|---|---|---|---|
| **Short (default)** | A DROK Bluetooth board | 2 and 7 | Shown in the log only | [BUILD.md](BUILD.md) |
| Full | The ESP32 and a PCM5102A board | 6 and 24 | Control the phone | [BUILD_FULL.md](BUILD_FULL.md) |

Every resistor in both builds is a value from the BOJACK 50-value kit.

`SHORT_BUILD` at the top of `best_tree_changer.ino` picks one: `1` short, `0` full.
**The rest of this page describes the full build.** The short build is the same talk and
listen circuit on pin 2 only.

> **Bench rule:** tie bench supply (−) to battery (−). Negatives only. Never tie the
> two (+) terminals together.

## 1. The principle

Three separate problems meet in this connector. Solve each one on its own:

| Problem | What could go wrong | Answer |
|---|---|---|
| Voltage | The ESP32 accepts 3.3 V. The bus is higher (value not measured yet) and pins 7 and 12 carry 12 V | A transistor or divider on every wire |
| Direction | Two devices driving one wire fight each other | The ESP32 only pulls the data wire low, never high. The other four bus wires are listen only |
| Ground | Data and Bluetooth currents sharing the audio ground become noise | Audio crosses through transformers |

**How the radio sees a changer.** Alpine's M-Bus is a conversation on one wire. The
wire rests high and either side speaks by pulling it low: about 0.6 ms means 0,
about 1.8 ms means 1. An M-Bus changer needs only a data wire, a ground, and left
and right audio. This pinout has all of them:

| M-Bus needs | Pin |
|---|---|
| Data, both directions | 2 (BDATA) |
| Data ground | 6 |
| Audio left, right, ground | 11, 10, 8 |

| Moment | Who | Message | Meaning |
|---|---|---|---|
| Plugged in, every 2 s until the radio speaks | ESP32 | `9F000061`, `982` | Changer here, status normal |
| Radio on | Radio | `18A` | Are you there? |
| At once | ESP32 | `982` | Yes |
| CD selected | Radio | `111011` | Play |
| At once | ESP32 | `9B9...`, `9C1...`, `994...` | Disc 1, track 1, playing. The 1 just before the check digit tells the radio to open its audio input |
| Every second while playing | ESP32 | `994...` | Track and time |
| Pause, or stop | Radio, then ESP32 | `993...` or `992...`, once | Paused or stopped. After that the ESP32 only answers pings |

## 2. Pinout: ESP32 to 13-pin

View: **male pin tips, single pin at the top.** Looking into the radio's socket,
swap left and right.

```
                    [ 1 ]
                    Clock

[ 2 ]        [ 3 ]        [ 4 ]        [ 5 ]
BDATA        BRXEN        BRST         BSRQ

[ 6 ]        [ 7 ]        [ 8 ]        [ 9 ]
Data gnd     +12 V const  Audio gnd    Shield gnd

[ 10 ]       [ 11 ]       [ 12 ]       [ 13 ]
Audio R      Audio L      +12 V sw     CD Mode ON
```

| Pin | Signal | Wire | Goes through | ESP32 |
|---|---|---|---|---|
| 1 | Clock (BSCK) | 5-wire, green | Transistor stage Q1 | GPIO18 |
| 2 | BDATA, **changer signal** | 5-wire, yellow | Listen: transistor stage Q2 | GPIO19 |
| 2 | Same wire | 5-wire, yellow | Talk: transistor stage Q6 | GPIO27 |
| 3 | BRXEN | 5-wire, brown | Transistor stage Q3 | GPIO23 |
| 4 | BRST | 5-wire, white | Transistor stage Q4 | GPIO4 |
| 5 | BSRQ | 5-wire, gray | Transistor stage Q5 | GPIO13 |
| 6 | Data ground | 5-wire, braid | Direct | GND |
| 7 | Constant +12 V | Single, thick red | **Not connected.** Insulate the end | None |
| 8 | Audio ground | Gray 2-wire, braid | Transformer output side only | **Not** GND |
| 9 | Shield ground | Blue, braid | Leave open at the box end | None |
| 10 | Audio right | Gray 2-wire, red | 470 Ω, transformer T2 | DAC ROUT |
| 11 | Audio left | Gray 2-wire, white | 470 Ω, transformer T1 | DAC LOUT |
| 12 | Switched +12 V | Blue, green | 47k / 10k divider | GPIO34 |
| 13 | CD Mode ON | Blue, yellow | 47k / 10k divider | GPIO35 |

ESP32 to the PCM5102A DAC board:

| DAC pin | ESP32 |
|---|---|
| BCK | GPIO26 |
| LCK (WS) | GPIO25 |
| DIN | GPIO22 |
| XSMT | GPIO21, **only if solder pad 3 on the back is empty** |
| VIN | 5V |
| GND, SCK, FLT, DEMP, FMT | GND |

The board has four solder pads on the back. Pads 1, 2 and 4 must be on L or empty. If
pad 3 (XSMT) is on H, leave the GPIO21 wire out: the code holds GPIO21 low until music
plays, which would short the board's 3.3 V. The DAC then simply stays un-muted.

## 3. The circuits

**Bus line (build five, one per wire, pins 1 to 5)**

```
bus wire --[47k]--+-- base    2N3904    emitter --- GND
                  |
                [22k]         collector --+--[4.7k]-- 3V3
                  |                       |
                 GND                      +---------- GPIO
```

The bus only touches a 47k resistor, so the box barely loads the radio's wire. A bus "high" above about 2 V turns the
transistor on and pulls the GPIO low, so the signal arrives inverted and the code
flips it back. The same circuit works for a 5 V or a 12 V line, so a mislabeled
wire will not destroy the ESP32. 2N3904, flat side toward you, legs down: **E B C**.

**Talk stage (build one, on pin 2, beside its listen stage)**

```
GPIO27 --[4.7k]--+-- base    2N3904    emitter --- GND
                 |
               [10k]         collector --[100]--- pin 2
                 |
                GND
```

GPIO27 high turns the transistor on, which pulls pin 2 low. GPIO27 low lets go and
the radio's own pull-up lifts the wire again. The 10k keeps the transistor off while
the ESP32 boots. The 100 Ω limits the current if the wire is not what we think, and is
low enough to pull the wire down to about 0.6 V.

**12 V sensing (build two, pins 12 and 13)**

```
pin --[47k]--+--[10k]-- GND
             |
             +--------- GPIO34 or GPIO35
```

The ratio is 10 / (47 + 10), so 14.4 V becomes 2.5 V.

**Audio (build two, left and right)**

```
DAC LOUT --- T1 primary | T1 secondary ---[470]--- pin 11 (left)
DAC GND  --- T1 primary | T1 secondary ----------- pin 8

DAC ROUT --- T2 primary | T2 secondary ---[470]--- pin 10 (right)
DAC GND  --- T2 primary | T2 secondary ----------- pin 8
```

The DAC can put out about 2.1 V. BMW's changer spec is 0.5 V. Start with the phone
at about 25% volume.

## 4. Hardware, and why each part is there

| Part | Qty | Why it is needed |
|---|---|---|
| ESP32 DevKit (WROOM) | 1 | Runs the code. Only the classic ESP32 can receive Bluetooth music; S3, C3 and C6 cannot |
| 13-pin cable, male plug one end, bare wires the other | 1 | Reaches the radio's changer port. Must pass the short test in section 6 |
| 2N3904 transistor | 6 | Five listen, one per bus line, isolating the ESP32 from bus voltage. One talks on pin 2 |
| 47k resistor | 7 | Five sit between the bus and the listening transistors, limiting current and keeping the load on the bus light. Two are divider tops for pins 12 and 13 |
| 22k resistor | 5 | Hold a listening transistor off when its line is low or unplugged |
| 10k resistor | 3 | One holds the talk transistor off; two are divider bottoms |
| 4.7k resistor | 6 | Five pull a GPIO up to 3.3 V when its transistor is off; one feeds the talk transistor |
| 100 Ω resistor | 1 | Limits current in the talk stage |
| 470 Ω resistor | 2 | Protects the audio output against a short |
| PCM5102A DAC board | 1 | Turns the ESP32's digital audio into line-level sound |
| 1:1 600 Ω audio transformer | 2 | Passes music while keeping the two grounds apart. A stereo ground-loop isolator does the same job |
| Breadboard and jumpers | 1 set | Lets you change the circuit without solder |
| Multimeter | 1 | Finds shorts and measures the bus before anything is connected |
| Bench supply with current limit | 1 | Powers the radio. The limit turns a wiring mistake into a shutdown instead of a burn |
| USB cable | 1 | Powers the ESP32 and carries the log |
| Logic analyzer | 1 | Independent check on what the ESP32 reports. Clip it to the GPIO side, never the bus side |

For the car, later: 1 A fuse, 12 V to 5 V buck converter, and the P-MOSFET switch
stage. Not needed on the bench, where USB powers the ESP32. Never connect USB and
the buck converter at the same time.

## 5. Install and flash (macOS)

Get the newest code. This works the first time and every time after:

```bash
[ -d ~/mbus_probe_CM5908 ] || git clone https://github.com/danmoussa/mbus_probe_CM5908.git ~/mbus_probe_CM5908
cd ~/mbus_probe_CM5908 && git fetch origin && git checkout best-tree-changer && git pull
```

Install the tools once:

```bash
brew install arduino-cli
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.13 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

Only for the full build, add the Bluetooth library:

```bash
ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL=true arduino-cli lib install --git-url https://github.com/pschatzmann/ESP32-A2DP.git
```

Build, flash and watch the log:

```bash
cd ~/mbus_probe_CM5908
PORT=$(ls /dev/cu.* | grep -E 'usbserial|SLAB_USBtoUART|usbmodem' | head -n1); echo "Using $PORT"
FQBN=esp32:esp32:esp32:PartitionScheme=huge_app
arduino-cli compile --fqbn $FQBN firmware/best_tree_changer && arduino-cli upload -p "$PORT" --fqbn $FQBN firmware/best_tree_changer && arduino-cli monitor -p "$PORT" -c baudrate=115200
```

## 6. Bring-up: change one thing at a time

1. **ESP32 and DAC only.** Pair the phone with "E30 Changer" and play music into
   headphones on the DAC board. This proves the audio half with no car parts.
2. **Cable only, unplugged at both ends.** Check for shorts while flexing the kink.
   Pins 7 and 12 must not beep to each other or to any other pin or the shell.
3. **Radio on, ESP32 not connected.** Bench supply at 12 V, 1 A limit, anti-theft code
   ready. Measure pins 1 to 5 against pin 6, and write the voltages down.
   **Pin 2 must read above 3 V with the radio on.** If it reads near 0 V there is
   nothing to pull down, so no signal can be sent on it. If another pin of the five
   rests high and flickers, that one is the better data wire.
4. **Connect the bus.** Turn the radio off, connect pin 6 to GND and then pins 1 to 5.
   Turn it on. The log should show `MBUS TX 9F000061`, then `MBUS RX` lines such as `199`
   or `18A`, each with an `MBUS TX` answer. `18A` answered by `982` is the radio seeing the
   changer.
5. **Press CD and play music.** Save the log, including any message marked
   "not in table".

| Log shows | Meaning |
|---|---|
| `MBUS RX 18A`, `MBUS TX 982` | Working. The radio has found the changer |
| `MBUS RX ... on pin 4` | M-Bus is on that pin. Move the talk wire there and type `line 4` |
| No `MBUS TX` lines, or `MBUS TX blocked` | Pin 2 is low, so nothing can be sent. Normal when no radio is connected |
| Only TX, never RX | The radio is silent on all five wires in M-Bus form |
| `Radio gone quiet` | The radio was switched off or unplugged. The box announces itself again when the wire is high |
| Lines with `RISE` and `FALL` | The radio is using a clocked bus instead. The announcement stops by itself; save the log |

If the radio does not power on with the box connected, switch off and disconnect it.

## 7. Reading the clocked-bus log

```
    786555 us  RISE 06 01 +7 bits  FALL 06 01 27  BRXEN=1  clk=50kHz  radio: previous track
```

Data is sampled on both clock edges because the correct edge is not known yet. The
side that gives whole, repeating bytes is the right one. A `?` means the message is
not in the known list, which makes it the interesting one.

| Command | Does |
|---|---|
| `test` | Checks the ear and mouth on pin 2 with no radio connected. Needs 470 Ω from pin 2 to 5V. A larger one, such as 10k, is too weak and lets wrong parts pass |
| `stats` | Counts per line and whether the radio was heard. Full build adds voltages and phone status |
| `announce` | Sends the changer signal now |
| `tx off`, `tx on` | Stops or allows talking |
| `line 4` | Moves the M-Bus conversation to pin 4 (move the talk wire too) |
| `gap 300` | Ends a message after 300 µs of quiet clock (default 1000) |
| `lines off` | Hides BRXEN, BRST and BSRQ changes |

If a radio button is recognised, the full build sends next, previous, play or pause to
the phone. The short build prints `RADIO BUTTON: next` instead.

## 8. What is known and what is not

| Claim | Status |
|---|---|
| Pin assignments | Project decision (best tree). Not yet measured on the radio |
| M-Bus on pin 2 | A deduction: M-Bus uses one data wire, and pin 2 is the data wire here. Not yet heard on this radio |
| M-Bus messages | From recordings of other Alpine radios, not the CM5908: a 7525R with a real 5960 changer ([picohari](https://github.com/picohari/atmega128_alpine-mbus-emulator)) and a 9294 with an emulated changer ([Hohensohn](http://www.hohensohn.info/mbus/)) |
| Reply timing | The box answers a ping 9.6 ms after the radio lets go of the wire. picohari's box, which works on a real 7525R, takes 9.75 ms |
| Announcing before the radio asks | An addition. Real changers in the logs mostly answer |
| Clocked message bytes | From a different BMW radio (Philips PH7850), [Maakbaas](https://maakbaas.com/logs/from-idea-to-prototype/). Hints only |
| Bus voltage, clock speed, clock edge | Unknown. Steps 3 and 5 measure them |
| Resistor values | Calculated for bus pull-ups of 5 to 12 V, from −20 to 70 °C. Not measured |
| The `test` command | Calculated for 41 wrong builds. 20 would fail on the radio, and `test` with 470 Ω catches all 20 |
| Code logic, both builds | Tested on a computer against the recorded messages, on a simulated wire |
| ESP32 build | Both builds check clean against the real ESP32 headers (core 3.0.7; the same calls exist in 3.3.13). Not yet run on a real board |

Announcements stop as soon as the radio says anything valid. After that the ESP32 speaks
when spoken to, plus one time update per second while playing. If the wire goes low for a
second, or the radio is silent for 10 seconds while not playing, it announces itself again.
