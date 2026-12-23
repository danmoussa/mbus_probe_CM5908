# best_tree_changer: notes for debugging

**What the owner wants**
- Every wire of the best tree is used, placeholders included. Do not cut the build down. An earlier
  short build with a DROK Bluetooth board was dropped: the phone paired with the DROK, so the radio's
  next, back and CD buttons could not reach it. If an idea costs a feature, say so first.
- Best tree is his pinout for this project: male pin tips, 1 = single pin at top, then 2-13 left to right.
  Report measurements that disagree; do not re-argue it. Older docs in this repo use other numbering.
- His resistors are the BOJACK 50-value 1% kit. The build uses 47k, 22k, 4.7k, 10k, 100 and 470 ohm. The kit
  has no 20k. Only suggest values that are in the kit.
- He thinks the changer cable is kinked with wires touching. Cable check first (`BUILD.md` step 0).
- Whenever wiring or power comes up, repeat the bench rule: bench supply (-) to battery (-),
  negatives only, never (+) to (+).
- Give complete copy-paste commands with real values, no placeholders. Short answers.

**Files**
- `best_tree_changer.ino` pins, interrupts, both buses, phone, commands. `five_wire.h` five-wire messages.
  `mbus_core.h` M-Bus messages and virtual changer. `README.md` reference.
- `tests/run_tests.sh` runs the sketch against simulated radios. Run it after every code change. `tests/sim.h`
  is the simulated port: both sides pull at the same time, interrupts run late, wires can touch.

**First things to ask for**
1. His voltages from `BUILD.md` step 0.
2. `test` with the radio unplugged and 470 ohm from wires 1-5 to 5V. A weaker resistor lets wrong builds pass.
3. `stats`, then `record` while he presses one button.

**Reading a recording**
- `REC +10:1F +12:1E ...` = 10 us later the wires are 1F, 12 us later 1E. Hex: clock 1, data 2, BRXEN 4, BRST 8,
  BSRQ 10, 1 = high.
- Clock edges present: five-wire bus. Find the rest level, bit time, pauses, how long the radio waits for the
  answer, who clocks it, and what BRXEN and BSRQ do. Then correct `five_wire.h` and add the recording as a test.
- Only 0.6 and 1.8 ms pulses on one wire: M-Bus. Correct `mbus_core.h`.
- Nothing at all: check that wires 1, 2, 3 and 5 rest high (`stats`), then try `hold 3` (maybe the radio waits
  for BRXEN), `announce`, and `clock box`.

**Traps**
- Never drive a wire high. Mouths only pull low, and every pull checks that the wire follows.
- Decode only while the wire is high, and test with small time steps. A coarse test once hid a bug that made
  the box deaf to every message.
- The radio repeats commands. Answer Play with one status when already running, or answers and repeats collide.
- Answers on the radio's clock are handed out in the clock interrupt, about 4 us late. Bits shorter than 20 us
  need the ESP32's SPI slave hardware instead.
- Pin 13 may turn out to be an input of the radio. If it stays at 0 V in every mode, try 10k from wire 12 to 13.
- Needs ESP32 core 3.x, the ESP32-A2DP library and `PartitionScheme=huge_app`.
- Unverified on hardware: everything about the CM5908's bus, and the code has not run on a board yet.
