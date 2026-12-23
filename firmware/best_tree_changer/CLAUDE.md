# best_tree_changer: notes for debugging

- `best_tree_changer.ino` is the sketch, `mbus_core.h` the M-Bus packets and virtual changer,
  `BUILD.md` the beginner wiring guide, `README.md` the reference.
- Pin numbers here are "best tree": male pin tips, 1 = single pin at top, then 2-13 left to right.
  Older docs in this repo use other numbering. Do not mix them.
- Best tree is the owner's decision for this project. Report measurements that disagree; do not re-argue it.
- Never drive a bus wire high. Only GPIO27 drives, through a transistor, and only low.
- Unverified on hardware: ESP32 compile, bus voltage, M-Bus on pin 2, all replies on the CM5908.
- Test without hardware: `./tests/run_tests.sh`. Run it after every code change.
- Needs ESP32 core 3.x, the ESP32-A2DP library and `PartitionScheme=huge_app` (README section 5).
- Whenever wiring or power comes up, repeat the bench rule: bench supply (-) to battery (-),
  negatives only, never (+) to (+).
- Give complete copy-paste commands with real values, no placeholders.
