#pragma once
#include "Arduino.h"
extern uint64_t TIME;
inline int64_t esp_timer_get_time() { return (int64_t)TIME; }
