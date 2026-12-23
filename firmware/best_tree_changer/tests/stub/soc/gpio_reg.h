#pragma once
#include "../Arduino.h"
#define GPIO_IN_REG 0
#define GPIO_OUT_W1TS_REG 1
#define GPIO_OUT_W1TC_REG 2
#define REG_READ(r) GPIOREG
inline void REG_WRITE(int reg, uint32_t mask) {
  for (int p = 0; p < 32; ++p) if (mask >> p & 1) pinWritten(p, reg == GPIO_OUT_W1TS_REG);
}
