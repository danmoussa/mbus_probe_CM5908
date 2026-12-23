# Build it: the short, easy way

One step at a time. Finish a step, tick it, then look at the next one.

**What you are making:** the ESP32 tells the car radio "I am a CD changer". A DROK
Bluetooth board plays the music from your phone.

## Two rules before you start

1. **Everything unplugged while you build.** No USB, no radio, no bench supply.
2. **Bench rule:** tie bench supply (−) to battery (−). Negatives only. Never tie
   the two (+) sides together.

## Get these parts

| Part | How many | What it does |
|---|---|---|
| ESP32 WROOM board | 1 | Talks to the radio |
| DROK Bluetooth receiver board, with an AUX OUT jack | 1 | Plays the music |
| AUX cable with bare wires on one end | 1 | Gets the sound out of the DROK |
| 13-pin cable: male plug for the radio, bare wires on the other end | 1 | Connects to the radio |
| 2N3904 transistor | 2 | 1 ear and 1 mouth |
| Resistors | 7, plus 1 for testing | See the next table |
| Breadboard and jumper wires | 1 set | Holds everything, no soldering |
| USB cable (data, not charge-only) | 1 | Power and messages |
| Tape | 1 roll | Covers wires you do not use |
| Multimeter, bench supply, wired headphones | 1 each | Checking and testing |

If your DROK has **speaker screw terminals**, it is an amplifier. Do not connect that
kind to the radio.

## Get these resistors out of the BOJACK kit

One resistor per spot. Nothing to combine.

| Name | Value | How many | Stripes, in order |
|---|---|---|---|
| R1 | 47k | 1 | Yellow, purple, black, **red**, brown |
| R2 | 22k | 1 | Red, red, black, red, brown |
| R3 | 4.7k | 1 | Yellow, purple, black, **brown**, brown |
| R4 | 10k | 1 | Brown, black, black, red, brown |
| R5 | 100 Ω | 1 | Brown, black, black, black, brown |
| R6 | 470 Ω | 2 | Yellow, purple, black, **black**, brown |
| Test | 10k | 1 | Brown, black, black, red, brown |

- **47k, 4.7k and 470 Ω look alike.** Check the 4th stripe: red is 47k, brown is 4.7k,
  black is 470 Ω.
- **10k and 120 Ω have the same stripes in opposite order.** Check your 10k with the
  multimeter.
- Resistors have no direction. Either way round is fine.

Lost one? These also work: R1 20k to 100k, R2 a half to a third of R1, R3 1k to 10k,
R4 same as R3 up to 100k, R5 100 to 250 Ω, R6 470 Ω to 4.7k (both the same).

**Transistors do have a direction.** Flat side facing you, legs down: **E, B, C**.

**On a breadboard,** the 5 holes in a short row are joined together. Use the long blue
line for GND.

**Cable colors** in this guide are the BMW cable's. If yours are different, go by
**pin number**, never by color.

## The picture

![Wiring picture in five steps](images/wiring_short.svg)

## Step 1. Music

- [ ] Power the DROK the way you did in your cassette deck build
- [ ] Plug headphones into its AUX OUT, pair your phone with it, play a song

Hear music? Unplug it all and go on.

- [ ] AUX OUT left to R6 (470 Ω), other end to car pin 11 (white)
- [ ] AUX OUT right to the other R6 (470 Ω), other end to car pin 10 (red)
- [ ] AUX OUT ground to car pin 8 (braid of the gray 2-wire bundle)

## Step 2. Ear

- [ ] Leg E to GND
- [ ] Leg B to R1 (47k), other end to car pin 2 (yellow, 5-wire bundle)
- [ ] Leg B also to R2 (22k), other end to GND
- [ ] Leg C straight to GPIO19 (printed D19 on some boards)

## Step 3. Mouth

- [ ] Leg E to GND
- [ ] Leg B to R3 (4.7k), other end to GPIO27 (or D27)
- [ ] Leg B also to R4 (10k), other end to GND
- [ ] Leg C to R5 (100 Ω), other end to car pin 2, the same wire as the ear

## Step 4. Test it without the radio

This proves your resistors are good before the radio is involved.

- [ ] Put the spare 10k from the car pin 2 wire to the ESP32's 5V pin (printed VIN on
      some boards)
- [ ] Plug in the USB and load the code:

```bash
cd ~/mbus_probe_CM5908
PORT=$(ls /dev/cu.* | grep -E 'usbserial|SLAB_USBtoUART|usbmodem' | head -n1); echo "Using $PORT"
FQBN=esp32:esp32:esp32
arduino-cli compile --fqbn $FQBN firmware/best_tree_changer && arduino-cli upload -p "$PORT" --fqbn $FQBN firmware/best_tree_changer && arduino-cli monitor -p "$PORT" -c baudrate=115200
```

- [ ] Type `test` and press Enter. The `MBUS TX` lines every 2 seconds are normal: that
      is the box saying "I am a CD changer"

| It says | Do this |
|---|---|
| `TEST PASS` | Take that 10k out again and go on |
| `the ear ... hears LOW` | Check the 10k to 5V, then the ear |
| `the ear missed it` | Check the mouth |
| `stayed low` | The mouth transistor is probably backwards |

First time on this computer? Do the "Install the tools once" part in section 5 of
[README.md](README.md) first.

## Step 5. Finish

- [ ] Car pin 6 (braid of the 5-wire bundle) to GND
- [ ] Tape these car pins, one by one: **1, 3, 4, 5, 7, 9, 12, 13**

Pins 7 and 12 carry 12 V. They must not touch anything.

## First time with the radio

1. Have the radio's anti-theft code written down.
2. **Measure before you connect.** Cable in the radio, your box not connected, radio on.
   Multimeter black lead on pin 6, red lead on the bare wire:

   | Pin | Should read |
   |---|---|
   | 2 | Above 3 V |
   | 8 | 0 V |
   | 10 and 11 | Below 6 V |

   **Anything else: stop.** That wire is not what the map says, and connecting it could
   damage the radio.
3. Radio off. Connect the box. Then plug in the USB.
4. Radio on. Watch the messages.
5. `MBUS RX 18A` then `MBUS TX 982` means **the radio found your box.** The small light
   on the ESP32 also stays on.
6. Press CD on the radio. Play a song on your phone, volume low at first.

**Radio won't turn on, something is hot, or you smell burning?** Switch off the bench
supply first, then unplug the box.

**Buzz or whine in the music?** Put a ground-loop isolator, or one 1:1 600 Ω audio
transformer per side, between the DROK and the two R6.

**Next and previous on the radio** only show up as messages in this build. The phone is
paired with the DROK, so the ESP32 can't reach it. [BUILD_FULL.md](BUILD_FULL.md) is the
version that can.

## Which pin is which

Looking at the **pin tips of the cable plug**, single pin at the top:

```
                 [ 1 ]

[ 2 ]      [ 3 ]      [ 4 ]      [ 5 ]

[ 6 ]      [ 7 ]      [ 8 ]      [ 9 ]

[ 10 ]     [ 11 ]     [ 12 ]     [ 13 ]
```

Looking into the radio's socket instead, left and right swap.
