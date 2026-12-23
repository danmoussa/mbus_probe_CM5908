#include <cstdlib>
#include <string>
#include <cstdint>
std::string a2dpCalls; uint64_t HI=0; std::string TXB; uint32_t tl;
#include <vector>
#include "Arduino.h"
uint32_t NOW=100000,GPIOREG=0xFFFFFFFF; std::string OUT; S Serial; void advance(uint32_t u){NOW+=u;}
#include "../best_tree_changer.ino"
void setp(int p,bool v){uint32_t o=GPIOREG; GPIOREG=!v?o|(1u<<p):o&~(1u<<p); if(o!=GPIOREG) onEdge();}
bool mouthBroken=false,mouthStuck=false;
void txPin(int v){ static int cur=0; if(v==cur)return; cur=v; if(!mouthBroken&&!(mouthStuck&&!v))setp(PIN_DATA,!v); if(v)tl=NOW; else TXB+=(NOW-tl>1200?"1":"0"); }
std::string txhex(){std::string h; for(size_t i=0;i+4<=TXB.size();i+=4)h+="0123456789ABCDEF"[std::stoi(TXB.substr(i,4),0,2)]; if(TXB.size()%4)h+="!"; TXB.clear(); return h;}
void radio(const char*h,int pin=PIN_DATA){NOW+=20000;loop();TXB.clear();for(;*h;h++){int n=std::stoi(std::string(1,*h),0,16);for(int b=3;b>=0;b--){uint32_t l=(n>>b)&1?1800:600;setp(pin,0);NOW+=l;setp(pin,1);NOW+=3000-l;}} NOW+=2000;loop();NOW+=1000;loop();}
#define EQ(got,exp) {std::string g_=got;if(g_!=exp){printf("FAIL got %s want %s\n",g_.c_str(),exp);fails++;}}
// idle-high clock: data changes on fall, valid on rise (mode 3); or idle-low, valid on fall (mode 1)
void send(std::vector<int> v,bool m3){for(int x:v){for(int i=7;i>=0;i--){NOW+=10;setp(PIN_CLK,!m3);setp(PIN_DATA,(x>>i)&1);NOW+=10;setp(PIN_CLK,m3);}NOW+=100;}}
void idle(uint32_t u){loop();NOW+=u;loop();}
#if SHORT_BUILD
#define LINK(on) (void)0
#define PRESSED(calls,log) {want(log);}
#else
#define LINK(on) (phone::linked=true,phone::streaming=(on))
#define PRESSED(calls,log) EQ(a2dpCalls,calls)
#endif
int fails=0; void want(const char*s){ if(OUT.find(s)==std::string::npos){printf("FAIL %s\n%s\n",s,OUT.c_str());fails++;} OUT.clear();}
int main(){
 // Nothing but pin 2 wired: the other ear pins rest on their pull-ups and must stay quiet.
 setup(); OUT.clear(); setp(PIN_DATA,1); idle(100000); TXB.clear(); g_lastAnnounceUs=0; idle(2100000);
 EQ(txhex(),"9F000061982"); if(OUT.find("->")!=std::string::npos||OUT.find("RISE")!=std::string::npos){puts("FAIL idle pins made noise");fails++;} OUT.clear();
 Serial.in="test\n";idle(1);want("TEST PASS"); idle(20000); if(OUT.find("MBUS RX")!=std::string::npos){puts("FAIL test seen as radio");fails++;}
 mouthBroken=true;Serial.in="test\n";idle(1);want("ear missed it 20 of 20");mouthBroken=false;
 mouthStuck=true;Serial.in="test\n";idle(1);want("stayed low after the mouth let go, 20 of 20");mouthStuck=false;
 setp(PIN_DATA,1);idle(20000);OUT.clear();TXB.clear(); setp(PIN_DATA,0);Serial.in="test\n";idle(1);want("hears LOW"); setp(PIN_DATA,1); idle(20000); TXB.clear(); GPIOREG=0xFFFFFFFF; OUT.clear();

 for(int m3=1;m3>=0;m3--){ setp(PIN_CLK,m3); setp(PIN_RXEN,1); if(m3){ setup(); Serial.in="tx off\n"; loop(); } idle(5000); OUT.clear();
  send({6,0},m3);idle(3000);want("06 00  "); send({6,0},m3);idle(3000);want("radio: hello 1");
  send({0x60,1,0x18},m3);idle(3000);want("changer: hello 1 reply");
  send({6,0,0xF6},m3);idle(3000);want("radio: hello 2");
  send({0x60,2,0x18,0},m3);idle(3000);want("changer: hello 2 reply");
  send({6,1,0x26},m3);idle(3000);want("radio: next track");
  send({0x61,9,8,4,0xF1,3,0x2A,7,0xFF,0x3F,0x3F},m3);idle(3000);want("changer: status, playing");
  send({6,1,0},m3);NOW+=2000;send({0x60,1,0x18},m3);idle(3000); // back to back, no loop between
  if(OUT.find("poll, CD on")==std::string::npos||OUT.find("hello 1 reply")==std::string::npos){puts("FAIL b2b");puts(OUT.c_str());fails++;} OUT.clear();
  send({0xAB,0xCD},m3);idle(3000);want("?"); }
 // button actions: repeats ignored, needs a phone
 a2dpCalls.clear(); LINK(true); g_lastAction=-1; for(int a:{0,0x26,0x26,0,0x27,0,0x06,0x16}){send({6,1,a},false);idle(3000);} send({0xAB,1,0x26},false);idle(3000);
 if(SHORT_BUILD){size_t n=0,at=0;while((at=OUT.find("RADIO BUTTON",at))!=std::string::npos){n++;at++;} if(n!=4){printf("FAIL %zu button lines\n",n);fails++;}}
 else if(a2dpCalls!="n p > | "){printf("FAIL actions [%s]\n",a2dpCalls.c_str());fails++;} OUT.clear();
 NOW=0xFFFFFF00; g_msg.lastUs=NOW; send({6,1,0x27},false);idle(3000);want("radio: previous track"); // micros wrap
 setp(PIN_RST,1);idle(10);want("BRST -> 1");
 for(int i=0;i<3000;i++) send({1},false); idle(3000);want("WARNING");
 Serial.in="gap 300\nlines off\nstats\n";idle(1);want("gap=300us");
 send({6,1,0x27},false);idle(3000);printf("%s",OUT.c_str());
 // --- M-Bus side ---
 setp(PIN_CLK,1);setp(PIN_DATA,1);Serial.in="tx on\nlines off\n";idle(3000000);TXB.clear();OUT.clear();g_radioSeen=false;g_lastAnnounceUs=0;
 idle(2100000); EQ(txhex(),"9F000061982"); idle(1000000);EQ(txhex(),""); idle(1100000);EQ(txhex(),"9F000061982");
 radio("18A");EQ(txhex(),"982"); idle(5000000);EQ(txhex(),"");
 radio("199");EQ(txhex(),"9F000061"); radio("18B");EQ(txhex(),"");
 a2dpCalls.clear();LINK(true);radio("111011");{auto h=txhex(); if(h.find("9940101000000016")==std::string::npos){printf("FAIL play %s\n",h.c_str());fails++;}} PRESSED("> ","RADIO BUTTON: play");
 idle(1100000);{auto h=txhex();if(h.substr(0,5)!="99401"){printf("FAIL tick %s\n",h.c_str());fails++;}} LINK(false);idle(1100000);idle(1100000);TXB.clear();
 radio("18A");EQ(txhex(),"982"); OUT.clear();radio("18A",PIN_RST);want("on pin 4");EQ(txhex(),"");
 Serial.in="tx off\n";idle(1);radio("18A");EQ(txhex(),"");want("would send 982");
 Serial.in="tx on\nline 2\n";idle(1);setp(PIN_DATA,0);TXB.clear();idle(3000000);EQ(txhex(),"");Serial.in="announce\n";idle(1);EQ(txhex(),"");want("blocked");
 setp(PIN_DATA,1);idle(100000);send({6,0},true);TXB.clear();idle(500000);EQ(txhex(),"");setp(PIN_DATA,1);
 NOW=0xFFFFF000;loop();radio("18A");{auto h=txhex();if(h.find("982")==std::string::npos){printf("FAIL wrap %s\n",h.c_str());fails++;}}
 printf(fails?"FAILED\n":"ALL PASS\n");return fails;}
