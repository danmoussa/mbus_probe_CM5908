# Build it: the full version

**Most people should start with [BUILD.md](BUILD.md).** It uses a DROK Bluetooth board
and far fewer parts. Come here when you want the radio's next and previous buttons to
control your phone, or to listen on all five bus wires.

Before you load the code: open `best_tree_changer.ino`, change `#define SHORT_BUILD 1` to
`#define SHORT_BUILD 0`, and install the Bluetooth library (section 5 of
[README.md](README.md)).

One step at a time. Finish a step, tick it, then look at the next one.

**What you are making:** a small box that tells the car radio "I am a CD changer",
then plays music from your phone.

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
| 2N3904 transistor | 6 | 5 ears and 1 mouth |
| 1:1 600 Ω audio transformer | 2 | Passes music, blocks buzz |
| Resistor 100 Ω | 1 | Protects the mouth |
| Resistor 470 Ω | 2 | Protects the music wires |
| Resistor 4.7k | 6 | 5 for ears, 1 for the mouth |
| Resistor 10k | 3 | 1 for the mouth, 2 for voltage eyes |
| Resistor 22k | 5 | 1 for each ear |
| Resistor 47k | 7 | 5 for ears, 2 for voltage eyes |
| Full-size breadboard | 2 | Holds everything, no soldering |
| Jumper wires | 1 pack | The connections |
| USB cable (data, not charge-only) | 1 | Power and messages |
| Tape | 1 roll | Covers wires you do not use |
| Multimeter | 1 | Checks for mistakes |
| Bench supply | 1 | Powers the radio, set to 12 V and 1 A |
| Wired headphones | 1 | Tests the sound |

**Cable colors:** the wire colors in this guide are the BMW cable's. If your cable has
other colors, go by **pin number**, never by color.

**All of these are in the BOJACK kit.** The stripes for each value are in the table in
[BUILD.md](BUILD.md).

**Resistors have no direction.** Either way round is fine. Check each one with the
multimeter before you use it.

**Transistors do have a direction.** Flat side facing you, legs down: **E, B, C**.

**On a breadboard,** the 5 holes in a short row are joined together. Use the long blue
line for GND.

## The picture

![Wiring picture in six steps](images/wiring_picture.svg)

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

**Stop and test.** Load the code (section 5 of [README.md](README.md)), plug in the
headphones, connect your phone to **E30 Changer** and play a song. Hear music? Unplug
the USB and go on. No music? Fix this first.

## Step 2. Ears (build 5 the same)

For each ear:

- [ ] Leg E to GND
- [ ] Leg B to a 47k resistor, other end to the car wire
- [ ] Leg B also to a 22k resistor, other end to GND
- [ ] Leg C to the ESP32 pin
- [ ] Leg C also to a 4.7k resistor, other end to **3V3** (not 5V)

| Ear | Car pin | Wire color (5-wire bundle) | ESP32 pin |
|---|---|---|---|
| 1 | 1 | Green | GPIO18 |
| 2 | 2 | Yellow | GPIO19 |
| 3 | 3 | Brown | GPIO23 |
| 4 | 4 | White | GPIO4 |
| 5 | 5 | Gray | GPIO13 |

## Step 3. Mouth (build 1)

- [ ] Leg E to GND
- [ ] Leg B to a 4.7k resistor, other end to GPIO27
- [ ] Leg B also to a 10k resistor, other end to GND
- [ ] Leg C to the 100 Ω resistor, other end to car pin 2 (yellow, same wire as ear 2)

## Step 4. Voltage eyes (build 2)

- [ ] Car pin 12 (blue bundle, green) to a 47k resistor, other end to GPIO34
- [ ] GPIO34 also to a 10k resistor, other end to GND
- [ ] Car pin 13 (blue bundle, yellow) to a 47k resistor, other end to GPIO35
- [ ] GPIO35 also to a 10k resistor, other end to GND

## Step 5. Music out

The two legs that beep together are one side of the transformer. If a side has a
third, middle leg, leave that leg empty.

- [ ] Sound board LOUT and GND to one side of transformer T1
- [ ] Other side of T1: one wire through 470 Ω to car pin 11 (white), one to car pin 8
- [ ] Sound board ROUT and GND to one side of transformer T2
- [ ] Other side of T2: one wire through 470 Ω to car pin 10 (red), one to car pin 8

**Car pin 8 must never touch GND.**

## Step 6. Finish

- [ ] Car pin 6 (5-wire braid) to GND
- [ ] Tape car pin 7 (thick red). It carries 12 V. Do not connect it
- [ ] Tape car pin 9 (blue braid)

## Check before power

Set the multimeter to beep. Everything still unplugged.

| Touch | Should be |
|---|---|
| 3V3 and GND | No steady beep |
| 5V and GND | No steady beep |
| Car pin 7 and every other pin | No beep |
| Car pin 12 and every other pin | No beep |
| Car pin 8 and GND | No beep |

## First time with the radio

1. Have the radio's anti-theft code written down.
2. Leave the box unplugged. Turn the radio on. Measure pin 2 against pin 6.
   **It must read above 3 V.** If not, stop.
3. Turn the radio off. Plug the box in. Then connect the USB.
4. Turn the radio on and watch the messages.
5. `MBUS RX 18A` then `MBUS TX 982` means **the radio found your box.**

**Radio won't turn on, something is hot, or you smell burning?** Switch off the bench
supply first, then unplug the box.

## Which pin is which

Looking at the **pin tips of the cable plug**, single pin at the top:

```
                 [ 1 ]

[ 2 ]      [ 3 ]      [ 4 ]      [ 5 ]

[ 6 ]      [ 7 ]      [ 8 ]      [ 9 ]

[ 10 ]     [ 11 ]     [ 12 ]     [ 13 ]
```

Looking into the radio's socket instead, left and right swap.
