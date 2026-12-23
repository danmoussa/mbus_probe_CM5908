# All 13 wires: ESP32 to the changer port ("best tree")

An ESP32 that answers the radio like a CD changer, plays phone music over Bluetooth, and
turns the radio's buttons into phone controls.

**Building it? Use [BUILD.md](BUILD.md).** This page is the reference behind it.

> **Bench rule:** tie bench supply (−) to battery (−). Negatives only. Never tie the
> two (+) terminals together.

## 1. Every wire and its job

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

| Pin | Signal | Wire | Hears | Talks | What the box does with it |
|---|---|---|---|---|---|
| 1 | Clock (BSCK) | 5-wire, green | GPIO18 | GPIO32 | Reads messages by it. Clocks its own answers if the radio doesn't |
| 2 | BDATA | 5-wire, yellow | GPIO19 | GPIO27 | Next, back, disc and CD mode arrive here. Answers go back on it |
| 3 | BRXEN | 5-wire, brown | GPIO23 | GPIO33 | Copies what the radio does with it when the box clocks an answer |
| 4 | BRST | 5-wire, white | GPIO4 | GPIO16 | Listens for a reset. Its mouth is a spare, used only if M-Bus turns up here |
| 5 | BSRQ | 5-wire, gray | GPIO13 | GPIO17 | Asks the radio for attention every 2 s until it is heard |
| 6 | Data ground | 5-wire, braid | GND | | Shared zero for pins 1 to 5 |
| 7 | Constant +12 V | Single, thick red | GPIO36 | | Measured. In the car it can power the box later |
| 8 | Audio ground | Gray 2-wire, braid | | | Transformer output side only, **not** GND |
| 9 | Shield ground | Blue, braid | | | Own row. To GND only if it cures a hum |
| 10 | Audio right | Gray 2-wire, red | | | 470 Ω, transformer T2, PCM5102A ROUT |
| 11 | Audio left | Gray 2-wire, white | | | 470 Ω, transformer T1, PCM5102A LOUT |
| 12 | Switched +12 V | Blue, green | GPIO34 | | Radio off pauses the phone |
| 13 | CD Mode ON | Blue, yellow | GPIO35 | | Plays and pauses the phone when no bus message does |

Who talks on which bus wire comes from a Pioneer service manual for the changer side of a
bus with these same five names
([CX-916, page 96](https://www.manualslib.com/manual/838285/Pioneer-Cx-916.html?page=96)):
reset is an input, request an output, and clock, data and BRXEN are both. Not yet checked
on the CM5908.

## 2. Two languages

The box doesn't know yet which one this radio speaks, so it speaks both and stays with the
one that gets an answer.

**Five-wire bus, pins 1 to 5** ([`five_wire.h`](five_wire.h)). The radio asks, the changer
answers every time. The messages come from another BMW radio, the Philips PH7850
([Maakbaas](https://maakbaas.com/logs/from-idea-to-prototype/)):

| Radio says | Meaning | Box answers |
|---|---|---|
| `06 00` | Hello 1 | `60 01 18` |
| `06 00 F6` | Hello 2 | `60 02 18 00` |
| `06 01 26` / `27` | Next / previous | Status, and tells the phone |
| `06 01 31` to `36` | Disc 1 to 6 | Status with that disc |
| `06 01 06` / `16` | CD mode on / off | Status, and plays or pauses the phone |
| `06 01 00` | Nothing new | Status: `61` playing or `60` not, disc, minutes, seconds, track |

Clock speed, the clock edge that counts and who clocks the answer are not published. The
box learns the first two from the radio's own message and copies them. For the third it
waits for the radio's clock, and after three tries without one it uses its own.

**Alpine M-Bus, one wire** ([`mbus_core.h`](mbus_core.h)). 0.6 ms low is a 0, 1.8 ms low is
a 1. It starts on pin 2, and moves by itself to any of pins 1 to 5 where it hears the radio.

| Moment | Who | Message |
|---|---|---|
| Every 2 s until the radio is heard | Box | `9F000061`, `982`: changer here |
| Ping | Radio, then box | `18A`, then `982` |
| Play | Radio, then box | `111011`, then `9B9...`, `9C1...`, `994...` and the time every second |
| Pause, or stop | Radio, then box | `111024` or `111406`, then one `993...` or `992...` |

## 3. The circuits

**Ear and mouth, build five, one pair per wire**

```
car wire --+--[R1 47k]--+-- base   2N3904   emitter --- GND        (ear)
           |            |
           |        [R2 22k]       collector --+--[R3 4.7k]--- 3V3
           |            |                      |
           |           GND                     +-------------- ear pin
           |
           +--[R6 100]--- collector   2N3904   emitter --- GND     (mouth)
                                      base --+--[R4 4.7k]--- mouth pin
                                             |
                                         [R5 10k]
                                             |
                                            GND
```

The ear only touches the wire through 47k, so it barely loads the radio, and it reads a
5 V or a 12 V wire equally well. It inverts, and the code flips it back. The mouth can only
pull low, never high. If a wire doesn't follow, the box lets go within 0.1 ms and leaves
that wire alone after three tries, so a wrong wire can't cook anything.

**Voltage eye, build three:** car wire, R7 (47k), eye pin, R8 (10k), GND. 14.4 V becomes
2.5 V. R7 sits right at the car wire, so no 12 V reaches the breadboard.

**Music, build two:** PCM5102A output, 1:1 transformer, R9 (470 Ω), car wire. The PCM5102A
can put out about 2.1 V and BMW's changer spec is 0.5 V, so start at 25% phone volume.

**Spare spots, only if needed:** one 10k from car wire 1, 2, 3 or 5 to 5V when `stats` says
that wire `rests LOW`. A mouth can only pull down a wire that rests high.

## 4. Hardware, and why each part is there

| Part | Qty | Why it is needed |
|---|---|---|
| ESP32 DevKit (WROOM) | 1 | Only the classic ESP32 can receive Bluetooth music; S3, C3 and C6 cannot |
| PCM5102A board | 1 | Turns the ESP32's digital audio into line-level sound |
| 2N3904 transistor | 10 | Five ears, five mouths. They keep the radio's voltage away from the ESP32 |
| 47k resistor | 8 | Five ears, three voltage eyes |
| 22k resistor | 5 | Hold an ear off when its wire is low or unplugged |
| 4.7k resistor | 10 | Five pull an ear pin up to 3.3 V, five feed a mouth |
| 10k resistor | 8 | Five hold a mouth off while the ESP32 starts, three voltage eyes |
| 100 Ω resistor | 5 | Limit the current of a mouth |
| 470 Ω resistor | 7 | Two protect the music outputs, five are for the bench test only |
| 1:1 600 Ω audio transformer | 2 | Pass music and keep the two grounds apart. A stereo ground-loop isolator does the same |
| 13-pin cable, breadboards, jumpers, USB cable, multimeter, bench supply | 1 set | See BUILD.md |

Every resistor is a value from the BOJACK 50-value kit.

For the car, later: 1 A fuse and a 12 V to 5 V buck converter. Never connect USB and the
buck converter at the same time.

## 5. Commands

Type them in the message window (115200 baud).

| Command | Does |
|---|---|
| `test` | Bench check of all five ears and mouths, touching wires included. Radio unplugged, 470 Ω from each of wires 1 to 5 to 5V |
| `stats` | Every wire: high or low, how busy, the three voltages, and which language found the radio |
| `record` | 6 seconds of all five wires with exact times. The box keeps answering meanwhile |
| `tx off`, `tx on` | Listen only, or talk again. `tx on` also retries wires that were left alone |
| `announce` | Call the radio now |
| `line 4`, `talk 3` | M-Bus: hear and talk on pin 4, or talk on another pin than it hears |
| `hold 3`, `free` | Pull a wire low by hand, let go. For experiments |
| `clock box`, `clock radio` | Who clocks five-wire answers |
| `gap 300` | A five-wire message ends after 300 µs without a clock. Normally learned |
| `lines on`, `lines off` | Print every change of BRXEN, BRST and BSRQ, or none |

Using a logic analyzer as well? Clip it to the **ear pins** (3.3 V, upside down: high means the
wire is low). Never to the car wires, which can carry 12 V.

| Log shows | Meaning |
|---|---|
| `FIVE 06 01 26  radio: NEXT` | Five-wire bus, a button. `PHONE: next` follows |
| `FIVE ? RISE ... FALL ...` | Five-wire bus, a message we don't know. Save it |
| `MBUS RX 18A`, `MBUS TX 982` | M-Bus. The radio found the changer |
| `M-BUS IS ON PIN 4` | It moved there by itself |
| `Radio gone quiet` | Switched off or unplugged. The box calls again |
| `PIN 5 WILL NOT GO LOW` | Something strong holds that wire. The box leaves it alone |

## 6. What is known and what is not

| Claim | Status |
|---|---|
| Pin assignments | Project decision (best tree). Not yet measured on the radio |
| Which language the CM5908 speaks | **Unknown.** Step 0 of BUILD.md and `record` will show it |
| Five-wire messages | From a different BMW radio, see above. Not from the CM5908 |
| M-Bus messages | From recordings of other Alpine radios: a 7525R with a real 5960 changer ([picohari](https://github.com/picohari/atmega128_alpine-mbus-emulator)) and a 9294 with an emulated changer ([Hohensohn](http://www.hohensohn.info/mbus/)) |
| Calling before the radio asks | An addition. Real changers mostly answer |
| Five-wire clock speed | Answers work for bits of 20 to 400 µs on a simulated radio. Faster would need the ESP32's SPI hardware |
| Circuit | Simulated in ngspice, not measured. The ear follows a wire within 0.4 µs. A mouth pulls a 10 V bus down to 0.6 V |
| The `test` command | Calculated for 51 wrong builds. 26 would fail on the radio, and `test` catches all 26 |
| Code | Tested on a computer: 53 kinds of five-wire radio, the recorded M-Bus messages on every wire, and wiring mistakes |
| ESP32 build | Compiles against the real ESP32 code (core 3.0.7; the same calls exist in 3.3.13). Not yet run on a real board |
