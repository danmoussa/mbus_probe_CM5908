#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <string>
#define IRAM_ATTR
#define INPUT 1
#define OUTPUT 2
#define INPUT_PULLUP 5
#define CHANGE 3
extern uint32_t NOW, GPIOREG; extern std::string OUT;
inline uint32_t micros(){return NOW;}
inline void pinMode(int p,int m){ if(m==OUTPUT&&(p==18||p==19||p==23||p==4||p==13)){puts("BUS PIN DRIVEN");exit(1);} }
#define LOW 0
#define HIGH 1
void txPin(int v);
inline void digitalWrite(int p,int v){ if(p==27)txPin(v); else if(p!=21&&p!=2){puts("BAD WRITE");exit(1);} }
void advance(uint32_t us);  // the test moves time, so other devices can act meanwhile
inline void delayMicroseconds(uint32_t u){advance(u);}
inline uint32_t analogReadMilliVolts(uint8_t){return 2105;}
extern std::string a2dpCalls;
inline int digitalPinToInterrupt(int p){return p;}
inline void attachInterrupt(int,void(*)(),int){}
struct S{ std::string in; void begin(int){} int available(){return in.size();} int read(){char c=in[0];in.erase(0,1);return c;}
 void println(const char*s){OUT+=s;OUT+="\n";}
 void printf(const char*f,...){char b[300];va_list a;va_start(a,f);vsnprintf(b,300,f,a);va_end(a);OUT+=b;} };
extern S Serial;
