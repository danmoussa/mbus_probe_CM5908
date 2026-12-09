// Bluetooth A2DP sink -> I2S DAC, plus AVRCP controls for the radio buttons.
#pragma once

namespace bt {

void begin();
bool connected();
bool streaming();  // phone is sending audio
void play();
void pause();
void next();
void previous();

}  // namespace bt
