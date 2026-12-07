# Getting started, one step at a time

How to use this guide:

- Do **one box at a time**. Tick it, then move on.
- Each part has a **time estimate** and a **"Done when"** line. When it's true, you can stop for the day.
- Commands are complete. Copy, paste, press Enter. Nothing to fill in.
- Anything not needed right now is marked **(later)**. Skip it.

Total: about 7 short sessions. You can stop after any part.

---

## Part 1: Get the parts (10 min to order)

- [ ] Order the parts in [BOM.md](BOM.md). The short version:
  - [ ] Assorted 1/4 W metal-film resistor kit (~600 pieces)
  - [ ] 2N3904 transistors (pack of 10+)
  - [ ] CD74HC4067 mux breakout board
  - [ ] ESP32 DevKit, **classic ESP32-WROOM** (not S3, not C3)
  - [ ] Breadboard + jumper wires

**Done when:** the order is placed. You can do Part 2 and Part 3 while you wait.

---

## Part 2: Install the software on the Mac (15 min, one time)

Open **Terminal** (Cmd + Space, type `Terminal`, Enter).

- [ ] Install Homebrew (skip if `brew --version` already works):
  ```bash
  /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
  ```
- [ ] Install the Arduino command-line tool:
  ```bash
  brew install arduino-cli
  ```
- [ ] Add ESP32 support (takes a few minutes):
  ```bash
  arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json && arduino-cli core install esp32:esp32 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
  ```
- [ ] Get this project onto the Mac:
  ```bash
  cd ~ && git clone https://github.com/danmoussa/mbus_probe_CM5908.git
  ```
- [ ] Make sure **Google Chrome** is installed (the app needs Chrome or Edge, not Safari).

**Done when:** all four commands finished without a red error.

---

## Part 3: Try the app with no hardware (5 min)

- [ ] Open the app:
  ```bash
  open -a "Google Chrome" ~/mbus_probe_CM5908/app/index.html
  ```
- [ ] Click **Demo mode**.
- [ ] Click **Autoscan (13 pins)**. Watch the pin map fill in. Pin 7 turns purple (that's the fake bus).
- [ ] Click **Sniff**, then **Auto-reply 982**. Watch the packet log: `18A` (radio ping) → `982` (your reply) → `199` (radio's next question).
- [ ] Click **Stop demo**.

**Done when:** you've seen all three. You now know what success looks like.

---

## Part 4: Flash the ESP32 (10 min)

- [ ] Plug the ESP32 into the Mac with a **data** USB cable (some cables only charge).
- [ ] Build and upload:
  ```bash
  cd ~/mbus_probe_CM5908 && git pull && PORT=$(ls /dev/cu.usbserial-* /dev/cu.wchusbserial* /dev/cu.SLAB_USBtoUART 2>/dev/null | head -n1); echo "Using $PORT"; arduino-cli compile --fqbn esp32:esp32:esp32 firmware/mbus_probe && arduino-cli upload -p "$PORT" --fqbn esp32:esp32:esp32 firmware/mbus_probe
  ```

If it says `Using` with nothing after it: the Mac can't see the board. Try another cable, then run
`ls /dev/cu.*` and send the output to Claude.

If upload fails with "Failed to connect": hold the **BOOT** button on the ESP32, run the command again, let go when you see `Connecting...`.

- [ ] Open the app, click **Connect ESP32**, pick the port that looks like `usbserial` or `wchusbserial`.
- [ ] The console shows `=== CM5908 M-Bus probe ===`.

**Done when:** the header says **Connected**.

---

## Part 5: Map the 13 pins with autoscan (45 min)

Needs: resistors + mux board. **No transistors yet.**

Safety first:
- [ ] Radio on a **fused** 12 V supply.
- [ ] Pioneer changer **unplugged** from the radio.
- [ ] Nothing from the radio socket goes straight into the ESP32. Every pin goes through its divider.

Wiring (see the README "All 13 pins at once" drawing):
- [ ] Mux board: VCC → 3V3, GND → GND, EN → GND.
- [ ] Mux board: S0 → GPIO16, S1 → GPIO17, S2 → GPIO18, S3 → GPIO19, SIG → GPIO35.
- [ ] ESP32 GND → the radio's **ground wire** (power harness).
- [ ] For pins 1 to 13, one at a time (tick each):
  socket pin → **47k** → mux channel → **4.7k** → GND. Pin 1 → C0, pin 2 → C1 … pin 13 → C12.
  - [ ] 1 [ ] 2 [ ] 3 [ ] 4 [ ] 5 [ ] 6 [ ] 7 [ ] 8 [ ] 9 [ ] 10 [ ] 11 [ ] 12 [ ] 13

Run it:
- [ ] App → **Connect ESP32** → **Autoscan (13 pins)**.
- [ ] Turn the radio off and on 3 times. Press the CD button a few times.
- [ ] Look for a purple row (pulses). That's the bus.
- [ ] Type a label for every pin (ground, power, bus, audio?...).
- [ ] Click **Export CSV** under the pin map.

**Done when:** you have the CSV. Send it to Claude.

---

## Part 6: Listen to the bus (30 min)

Needs: 2N3904 transistors. Wiring: README "Bus pin only" drawing.

- [ ] Build the **receive** part only (Q1, 22k, two 10k) plus the **voltage sense** (100k + 10k).
- [ ] Connect wire **P** to the bus pin you found in Part 5.
- [ ] App → **Sniff**. Turn on **Pulse widths**.
- [ ] Turn the radio off and on. Press CD.
- [ ] Watch the packet log for `18A` from radio. The header should switch to **Bus confirmed**.
- [ ] (Optional) Logic analyzer: CH0 → GPIO27, GND → ESP32 GND. Record 20 s in PulseView while you power-cycle the radio. Save the `.sr` file.
- [ ] Packet log → **Export CSV**.

**Done when:** you have the packet CSV (and the `.sr` file if you made one). Send them to Claude.

---

## Part 7: Answer the radio (20 min)

- [ ] Add the **transmit** part (Q2, 1k, 10k, 100Ω).
- [ ] App → **Auto-reply 982** on.
- [ ] Press CD on the radio.
- [ ] Watch what the radio sends after the `982`. Write it down or export the log.

**Done when:** you have a log of what the radio says next. Send it to Claude. The next firmware update adds those replies.

---

## Saving results to the repo (5 min, any time)

- [ ] Put exported files in a `captures` folder and push:
  ```bash
  mkdir -p ~/mbus_probe_CM5908/captures && mv ~/Downloads/cm5908-*.csv ~/Downloads/cm5908-*.txt ~/mbus_probe_CM5908/captures/ 2>/dev/null; cd ~/mbus_probe_CM5908 && git add captures && git commit -m "Add bench captures" && git push
  ```

---

## If something goes wrong

| What you see | Do this |
|---|---|
| Radio won't power on | Unplug everything from the changer socket. Recheck that every pin goes through its divider. |
| App: "Web Serial needs Chrome" | Open the page in Chrome, not Safari. |
| App can't connect | Close any other serial monitor. Unplug and replug the ESP32. |
| All pins read 0 V in autoscan | ESP32 GND isn't connected to the radio's ground, or the mux EN isn't on GND. |
| `TX blocked` | Normal. The ESP32 won't transmit until it has heard a real packet. |
| Anything else | Copy the console (**Save .txt**) and send it to Claude. |
