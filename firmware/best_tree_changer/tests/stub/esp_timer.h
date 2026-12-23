#pragma once
#include "Arduino.h"
extern uint64_t HI;
inline int64_t esp_timer_get_time(){static uint32_t l=0; if(NOW<l)HI+=1ull<<32; l=NOW; return HI+NOW;}
