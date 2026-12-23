# Build it

One step at a time. Finish a step, tick it, then look at the next one.

**What you are making:** a box that tells the car radio "I am a CD changer", plays music
from your phone, and lets the radio's buttons control the phone. All 13 wires get a place.

## Two rules before you start

1. **Everything unplugged while you build.** No USB, no radio, no bench supply.
2. **Bench rule:** tie bench supply (−) to battery (−). Negatives only. Never tie
   the two (+) sides together.

## Get these parts

| Part | How many | What it does |
|---|---|---|
| ESP32 WROOM board | 1 | The brain |
| PCM5102A sound board | 1 | Turns phone data into sound |
| 13-pin cable: male plug for the radio, bare wires on the other end | 1 | Connects the box to the radio |
| 2N3904 transistor | 10 | 5 ears and 5 mouths |
| 1:1 600 Ω audio transformer | 2 | Passes music, blocks buzz |
| Resistors | 43 | See the next table |
| Full-size breadboard | 2 | Holds everything, no soldering |
| Jumper wires | 1 pack | The connections |
| USB cable (data, not charge-only) | 1 | Power and messages |
| Tape and a pen | 1 each | Numbers on wires, covers on joints |
| Multimeter, bench supply, wired headphones | 1 each | Checking and testing |

Short on transistors? Build the mouths in this order: 2, 5, 1, 3, 4.

## Get these resistors out of the BOJACK kit

One resistor per spot. Nothing to combine.

| Name | Value | How many | Stripes, in order | Where |
|---|---|---|---|---|
| R1 | 47k | 5 | Yellow, purple, black, **red**, brown | Ears |
| R2 | 22k | 5 | Red, red, black, red, brown | Ears |
| R3 | 4.7k | 5 | Yellow, purple, black, **brown**, brown | Ears |
| R4 | 4.7k | 5 | Yellow, purple, black, **brown**, brown | Mouths |
| R5 | 10k | 5 | Brown, black, black, red, brown | Mouths |
| R6 | 100 Ω | 5 | Brown, black, black, black, brown | Mouths |
| R7 | 47k | 3 | Yellow, purple, black, **red**, brown | Voltage eyes |
| R8 | 10k | 3 | Brown, black, black, red, brown | Voltage eyes |
| R9 | 470 Ω | 2 | Yellow, purple, black, **black**, brown | Music |
| Test | 470 Ω | 5 | Yellow, purple, black, **black**, brown | Only while testing |

- **47k, 4.7k and 470 Ω look alike.** Check the 4th stripe: red is 47k, brown is 4.7k,
  black is 470 Ω.
- **10k and 120 Ω have the same stripes in opposite order.** Check your 10k with the
  multimeter.
- Resistors have no direction. Either way round is fine.

**Transistors do have a direction.** Flat side facing you, legs down: **E, B, C**.

**On a breadboard,** the 5 holes in a short row are joined together. Use the long blue
line for GND.

**Cable colors** in this guide are the BMW cable's. If yours are different, go by
**wire number**, never by color.

## The pictures

**1. Everything on the table, from above.** A purple number means: build that step there.

![Every connection, seen from above](images/top_view_all_connections.png)

**2. Purple 1 to 7 on the breadboard, hole by hole.** Copy this one while you build.

![Purple 1 to 7 on the breadboard, seen from above](images/purple_1_to_7_top_view.png)

**3. The same seven steps as a wiring picture,** with the resistors to take out of the kit.

![Wiring picture in seven steps](images/wiring_picture.svg)

## Step 0. The cable and the radio, before you build

**Check the cable.** It may be kinked, with wires touching inside. If a 12 V wire touches
another one, it can damage the radio. Cable unplugged at both ends, multimeter on beep.

- [ ] One probe on a pin tip, the other on the bare wires until one beeps. Write that
      **pin number** on tape around the wire. Do all 13. The pin numbers are at the bottom
      of this page
- [ ] One probe on wire **7**. Touch every other wire and the metal plug shell while you
      bend the cable. **No beep**
- [ ] Same with wire **12**. **No beep**

**Any beep between two wires: stop.** Do not plug that cable into the radio.

**Meet the radio.** Have its anti-theft code written down.

- [ ] Put the 13 wires in 13 separate rows of an empty breadboard. Nothing else on it
- [ ] Radio off. Plug the cable into the radio
- [ ] Beep test: wire **6** and the radio's metal case. **It must beep.** No beep: stop
- [ ] Bench supply at 12 V with a 1 A limit. Radio on. (Won't start at 1 A? Use 2 A)
- [ ] Multimeter on DC volts, black lead on wire 6. Measure every wire and write it down:

| Wire | Should read |
|---|---|
| 7 | About 12 V |
| 12 | About 12 V, and 0 V when the radio is off |
| 8 and 9 | 0 V |
| 10 and 11 | Below 6 V |
| 1, 2, 3, 4, 5 and 13 | Anything from 0 to 12 V. Write it down |

- [ ] Radio off. Unplug the cable

**A wire in the top four rows reads something else? Stop.** The map is not right for that
wire, and connecting it could damage the radio. Give Claude Code your numbers first.

## Step 1. Sound board

**First, turn the sound board over.** Find the 4 solder pads, numbered 1 to 4, each
with an H side and an L side.

| Pad | Must be | Then |
|---|---|---|
| 1, 2 and 4 | L, or empty | Go on |
| 3 is on H | Good | **Leave out the GPIO21 wire** |
| 3 is empty | Good | Add the GPIO21 wire |
| Anything else | Stop | Fix the solder first |

Why: a pad on H is already joined to 3.3 V. Adding the GPIO21 wire as well would short it.

On some ESP32 boards, GPIO26 is printed **D26** and 5V is printed **VIN**.

- [ ] GPIO26 to BCK
- [ ] GPIO25 to LCK
- [ ] GPIO22 to DIN
- [ ] GPIO21 to XSMT, **only if pad 3 is empty**
- [ ] 5V to VIN
- [ ] GND to GND, SCK, FLT, DEMP and FMT

**Load the code.** First time on this computer:

```bash
brew install arduino-cli
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.13 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL=true arduino-cli lib install --git-url https://github.com/pschatzmann/ESP32-A2DP.git
```

Get the newest code. This works the first time and every time after:

```bash
[ -d ~/mbus_probe_CM5908 ] || git clone https://github.com/danmoussa/mbus_probe_CM5908.git ~/mbus_probe_CM5908
cd ~/mbus_probe_CM5908 && git fetch origin && git checkout best-tree-changer && git pull
```

Plug in the USB and load it:

```bash
cd ~/mbus_probe_CM5908
PORT=$(ls /dev/cu.* | grep -E 'usbserial|SLAB_USBtoUART|usbmodem' | head -n1); echo "Using $PORT"
FQBN=esp32:esp32:esp32:PartitionScheme=huge_app
arduino-cli compile --fqbn $FQBN firmware/best_tree_changer && arduino-cli upload -p "$PORT" --fqbn $FQBN firmware/best_tree_changer && arduino-cli monitor -p "$PORT" -c baudrate=115200
```

- [ ] Headphones in the sound board. Connect your phone to **E30 Changer**. Play a song

Hear music? Unplug the USB and go on. No music? Fix this first.

## Step 2. Ears, and Step 3. Mouths

Every one of car wires 1 to 5 gets one ear and one mouth. **Build both for wire 1, test
them (step 4), then do wire 2, and so on.**

| Car wire | Color (5-wire bundle) | Ear pin | Mouth pin |
|---|---|---|---|
| 1 Clock | Green | GPIO18 | GPIO32 |
| 2 BDATA | Yellow | GPIO19 | GPIO27 |
| 3 BRXEN | Brown | GPIO23 | GPIO33 |
| 4 BRST | White | GPIO4 | GPIO16 (RX2) |
| 5 BSRQ | Gray | GPIO13 | GPIO17 (TX2) |

**Ear:**

- [ ] Leg E to GND
- [ ] Leg B to R1 (47k), other end to the car wire
- [ ] Leg B also to R2 (22k), other end to GND
- [ ] Leg C to the ear pin
- [ ] Leg C also to R3 (4.7k), other end to **3V3** (not 5V)

**Mouth:**

- [ ] Leg E to GND
- [ ] Leg B to R4 (4.7k), other end to the mouth pin
- [ ] Leg B also to R5 (10k), other end to GND
- [ ] Leg C to R6 (100 Ω), other end to the same car wire as its ear

## Step 4. Test without the radio

The cable must be **out of the radio** for this.

- [ ] One 470 Ω from each finished car wire to the ESP32's 5V pin (or VIN)
- [ ] Plug in the USB and open the messages:

```bash
PORT=$(ls /dev/cu.* | grep -E 'usbserial|SLAB_USBtoUART|usbmodem' | head -n1); echo "Using $PORT"; arduino-cli monitor -p "$PORT" -c baudrate=115200
```

- [ ] Type `test` and press Enter

| It says | Do this |
|---|---|
| `PASS` | That wire is good |
| `ear hears LOW` | Is its 470 Ω in? Then check the ear |
| `ear missed it` | Mouth transistor backwards, or R4, R5 or R6 is a wrong one |
| `TOUCHES wire 3` | Those two wires meet somewhere, maybe inside the cable |
| `stayed low` | Look for an extra wire or a loose contact |

Wires you haven't built yet say `ear hears LOW`. That's normal.

**`5 of 5 PASS`? Take all five 470 Ω out** and go on.

## Step 5. Voltage eyes (build 3)

- [ ] Twist one leg of R7 (47k) onto the car wire and tape the joint. **The bare 12 V wire
      never goes into the breadboard**
- [ ] Other leg of R7 to the eye pin
- [ ] The same eye pin to R8 (10k), other end to GND

| Car wire | Color | Eye pin |
|---|---|---|
| 7 Constant 12 V | Thick red | GPIO36 (printed VP) |
| 12 Switched 12 V | Blue bundle, green | GPIO34 |
| 13 CD Mode ON | Blue bundle, yellow | GPIO35 |

## Step 6. Music out (build 2)

The two legs that beep together are one side of the transformer. If a side has a
third, middle leg, leave that leg empty.

- [ ] Sound board LOUT (many boards print it as LROUT) and GND to one side of transformer T1
- [ ] Other side of T1: one leg through R9 (470 Ω) to car wire 11 (white), one to car wire 8
- [ ] Sound board ROUT and GND to one side of transformer T2
- [ ] Other side of T2: one leg through R9 (470 Ω) to car wire 10 (red), one to car wire 8

**Car wire 8 must never touch GND.**

## Step 7. Finish

- [ ] Car wire 6 (braid of the 5-wire bundle) to GND
- [ ] Car wire 9 (braid of the blue bundle) into its own empty row

**Check before the radio.** USB out, multimeter on beep:

| Touch | Should be |
|---|---|
| 3V3 and GND | No steady beep |
| 5V and GND | No steady beep |
| Car wire 7 and GND, car wire 12 and GND | No beep |
| Car wire 8 and GND | No beep |

- [ ] The five 470 Ω in once more, USB in, `test`: **5 of 5 PASS**. Then take them out

## First time with the radio

1. Radio off. Plug the cable into the radio. Plug in the USB and open the messages with the
   command from step 4.
2. Radio on, bench supply at 12 V with a 1 A limit. Watch the messages and the small light
   on the ESP32.

   | Light | Means |
   |---|---|
   | On | **The radio found your box** |
   | Blinking | Phone connected, radio not heard yet |
   | Off | Neither |

3. Press CD on the radio. Play a song, phone volume at about 25%.
4. Try next and back on the radio.

**Then record the radio. This is what we need to make it perfect.** Type `record`, press
**one** button on the radio, and wait 6 seconds. Do it for CD, next, back and one disc
button. Copy everything from the first `RECORDING` to the last `REC END` into Claude Code,
and say which button was which.

**Radio stays silent?** Type `stats` and give that to Claude Code. If it says a wire
`rests LOW: add the spare 10k`, do that: one 10k from that car wire to 5V.

**Radio won't turn on, something is hot, or you smell burning?** Switch off the bench
supply first, then unplug the box.

**Hum in the music?** Put a jumper from wire 9's row to GND. No better? Take it out again.

## Which pin is which

Looking at the **pin tips of the cable plug**, single pin at the top:

```
                 [ 1 ]

[ 2 ]      [ 3 ]      [ 4 ]      [ 5 ]

[ 6 ]      [ 7 ]      [ 8 ]      [ 9 ]

[ 10 ]     [ 11 ]     [ 12 ]     [ 13 ]
```

Looking into the radio's socket instead, left and right swap.
