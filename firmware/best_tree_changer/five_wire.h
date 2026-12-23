// The five-wire bus on car pins 1 to 5: Clock, BDATA, BRXEN, BRST, BSRQ.
//
// Where this comes from. None of it has been seen on the CM5908 yet.
//   Who drives which wire: Pioneer service manual, CD controller PE5011C. A changer
//     listens on BRST, talks on BSRQ, and does both on BSCK, BDATA and BRXEN.
//   The messages: https://maakbaas.com/logs/from-idea-to-prototype/ (another BMW radio,
//     Philips PH7850). The radio asks and the changer answers every time.
//   Not published anywhere: clock speed, which clock edge counts, and who clocks the
//     answer. The sketch learns those from the radio's own messages.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace five {

constexpr size_t kMaxReply = 11;

struct Reply {
  uint8_t b[kMaxReply] = {0};
  size_t len = 0;
};

enum class Action : uint8_t { None, Next, Previous, Disc, CdOn, CdOff };

// Only these are ever answered: 06 00, and 06 with 00 (radio off) or 01 (on) and a button.
inline bool isRequest(const uint8_t* b, size_t n) {
  return (n == 2 && b[0] == 0x06 && b[1] == 0x00) || (n == 3 && b[0] == 0x06 && b[1] <= 1);
}

// The two greetings the radio sends before it starts polling.
inline bool isHello(const uint8_t* b, size_t n) {
  return isRequest(b, n) && (n == 2 || b[2] == 0xF6);
}

// Returns a name for a message we recognise, or nullptr.
inline const char* describe(const uint8_t* b, size_t n) {
  if (isRequest(b, n)) {
    if (n == 2) return "radio: hello 1";
    if (b[2] == 0xF6) return "radio: hello 2";
    if (b[2] == 0x00) return b[1] ? "radio: poll, radio on" : "radio: poll, radio off";
    if (b[2] == 0x26) return "radio: NEXT";
    if (b[2] == 0x27) return "radio: PREVIOUS";
    if (b[2] >= 0x31 && b[2] <= 0x36) return "radio: DISC button";
    if (b[2] == 0x06) return "radio: CD mode ON";
    if (b[2] == 0x16) return "radio: CD mode OFF";
    return "radio: a button we don't know yet, please save this";
  }
  if (n == 3 && b[0] == 0x60 && b[1] == 0x01 && b[2] == 0x18) return "changer: hello 1 answer";
  if (n == 4 && b[0] == 0x60 && b[1] == 0x02 && b[2] == 0x18) return "changer: hello 2 answer";
  if (n == 11 && b[0] == 0x61) return "changer: playing";
  if (n == 11 && b[0] == 0x60) return "changer: not playing";
  return nullptr;
}

class Changer {
 public:
  // One complete message from the radio. Fills in the answer and returns the button.
  Action onRequest(const uint8_t* b, size_t n, Reply& out) {
    if (n == 2) {
      last_ = 0;
      const uint8_t r[] = {0x60, 0x01, 0x18};
      set(out, r, sizeof r);
      return Action::None;
    }
    if (b[2] == 0xF6) {
      last_ = 0;
      const uint8_t r[] = {0x60, 0x02, 0x18, 0x00};
      set(out, r, sizeof r);
      return Action::None;
    }
    // The radio repeats a button while it is held, so only a change is a new press.
    const Action a = b[2] == last_ ? Action::None : press(b[2]);
    last_ = b[2];
    const uint8_t r[] = {(uint8_t)(cd_ ? 0x61 : 0x60), 0x09, 0x08, 0x04, (uint8_t)(0xF0 | disc_),
                         bcd(seconds_ / 60), bcd(seconds_ % 60), bcd(track_), 0xFF, 0x3F, 0x3F};
    set(out, r, sizeof r);
    return a;
  }

  void tick1s(bool phonePlaying) {
    if (cd_ && phonePlaying) seconds_ = (uint16_t)((seconds_ + 1) % 6000);
  }
  void setCd(bool on) { cd_ = on; }
  void reset() { last_ = 0; }  // the radio starts over with its greetings

  bool cd() const { return cd_; }
  uint8_t disc() const { return disc_; }
  uint8_t track() const { return track_; }
  uint16_t seconds() const { return seconds_; }

 private:
  static uint8_t bcd(unsigned v) { return (uint8_t)((v / 10 % 10) << 4 | v % 10); }
  static void set(Reply& out, const uint8_t* b, size_t n) {
    for (size_t i = 0; i < n; ++i) out.b[i] = b[i];
    out.len = n;
  }
  void go(uint8_t disc, uint8_t track) {
    disc_ = disc;
    track_ = track;
    seconds_ = 0;
    cd_ = true;
  }
  Action press(uint8_t button) {
    if (button == 0x26) { go(disc_, track_ < 99 ? track_ + 1 : 1); return Action::Next; }
    if (button == 0x27) { go(disc_, track_ > 1 ? track_ - 1 : 99); return Action::Previous; }
    if (button >= 0x31 && button <= 0x36) { go(button & 0x0F, 1); return Action::Disc; }
    if (button == 0x06) { cd_ = true; return Action::CdOn; }
    if (button == 0x16) { cd_ = false; return Action::CdOff; }
    return Action::None;
  }
  uint8_t disc_ = 1, track_ = 1, last_ = 0;
  uint16_t seconds_ = 0;
  bool cd_ = false;
};

}  // namespace five
