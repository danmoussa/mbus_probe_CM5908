#pragma once
enum{I2S_MODE_STD};enum{I2S_DATA_BIT_WIDTH_16BIT};enum{I2S_SLOT_MODE_STEREO};
struct I2SClass{void setPins(int8_t,int8_t,int8_t){} bool begin(int,uint32_t,int,int){return true;} bool configureTX(uint32_t,int,int){return true;}};
