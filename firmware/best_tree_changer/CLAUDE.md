# best_tree_changer: notes for debugging

- `best_tree_changer.ino` is the sketch, `mbus_core.h` the M-Bus packets and virtual changer,
  `README.md` the reference.
- Two builds, set by `SHORT_BUILD` in the sketch. **1 is the default and what the owner is
  building:** a DROK Bluetooth board plays the music, the ESP32 only listens and talks on pin 2
  (`BUILD.md`). 0 is the ESP32 + PCM5102A version with five listeners (`BUILD_FULL.md`).
- The owner's resistors are the BOJACK 50-value 1% kit. Both builds use only values from it: 47k, 22k,
  4.7k, 10k, 100 and 470 ohm. The kit has no 20k. Only suggest values that are in the kit.
- The `test` serial command checks the ear and mouth with no radio connected; use it first when debugging.
  It needs 470 ohm from pin 2 to 5V. With 10k, wrong resistors and a backwards mouth transistor still pass.
- Replies follow recordings of a 7525R radio with a real 5960 changer. After stop or pause the changer sends
  one status, then only answers pings. `tests/test_logs.cpp` plays the recordings.
- Decode only while the wire is high, and simulate the wire with small time steps. A coarse test once hid a
  bug that made the box deaf to every message.
- Pin numbers here are "best tree": male pin tips, 1 = single pin at top, then 2-13 left to right.
  Older docs in this repo use other numbering. Do not mix them.
- Best tree is the owner's decision for this project. Report measurements that disagree; do not re-argue it.
- Never drive a bus wire high. Only GPIO27 drives, through a transistor, and only low.
- Unverified on hardware: bus voltage, M-Bus on pin 2, all replies on the CM5908. The code was checked against
  the real ESP32 headers (core 3.0.7) but has not run on a board yet.
- The owner thinks the changer cable is kinked with wires touching. Cable check first (`BUILD.md` step 0).
- Test without hardware: `./tests/run_tests.sh`. Run it after every code change.
- Needs ESP32 core 3.x. The ESP32-A2DP library and `PartitionScheme=huge_app` are only for the full build
  (README section 5).
- Whenever wiring or power comes up, repeat the bench rule: bench supply (-) to battery (-),
  negatives only, never (+) to (+).
- Give complete copy-paste commands with real values, no placeholders.
