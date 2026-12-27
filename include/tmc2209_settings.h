// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMC2209_SETTINGS_H
#define TMC2209_SETTINGS_H
#include "tmotor_motion.h"
#include <JsonParser.h>
#include <cstdio>
#include <cstring>
namespace tmotor {
// Shared strict parsing for console, HTTP and persistent data. No exponent,
// NaN, sign, truncation or accepting a numeric prefix of malformed input.
inline bool unsignedValue(const char* text,uint32_t& result) {
  if(!text || !*text) return false;
  uint32_t value=0;
  for(const char* p=text;*p;++p) {
    if(*p<'0' || *p>'9' || value>(UINT32_MAX-uint32_t(*p-'0'))/10) return false;
    value=value*10+(*p-'0');
  }
  result=value; return true;
}
inline bool rsenseValue(const char* text,uint32_t& result) {
  if(!text || !*text || strlen(text)>9) return false;
  uint32_t whole=0, fraction=0, scale=1000000;
  const char* p=text;
  if(*p<'0' || *p>'9') return false;
  while(*p>='0' && *p<='9') { whole=whole*10+(*p++-'0'); if(whole>1) return false; }
  if(*p=='.') {
    ++p;
    if(!*p) return false;
    while(*p>='0' && *p<='9') {
      if(scale==1) return false;
      scale/=10; fraction+=(*p++-'0')*scale;
    }
  }
  if(*p) return false;
  result=whole*1000000+fraction;
  return result>=10000 && result<=1000000;
}
inline const char* setSetting(MotionSettings& s,const char* key,const char* text) {
  uint32_t v=0;
  if(!strcmp(key,"Rsense")) {
    if(!rsenseValue(text,v)) return "RsenseRange_0.01_1.0_Ohm";
    s.rsense_uohm=v; s.rsense_set=true; return "None";
  }
  if(!strcmp(key,"Mode")) {
    if(!strcasecmp(text,"SpreadCycle")) s.spread=true;
    else if(!strcasecmp(text,"StealthChop")) s.spread=false;
    else return "ExpectedSpreadCycleOrStealthChop";
    return "None";
  }
  if(!unsignedValue(text,v)) return "InvalidUnsignedInteger";
  if(!strcmp(key,"Speed")) { if(v<1 || v>MaxSpeed) return "SpeedRange_1_200000"; s.speed=v; }
  else if(!strcmp(key,"Accel")) { if(v<1 || v>1000000) return "AccelRange_1_1000000"; s.accel=v; }
  else if(!strcmp(key,"Microsteps")) { if(!v || v>256 || (v&(v-1))) return "MicrostepsPowerOfTwo_1_256"; s.microsteps=v; }
  else if(!strcmp(key,"Current")) { if(v<29 || v>1000) return "CurrentRange_29_1000"; s.run=v; }
  else if(!strcmp(key,"HoldCurrent")) { if(v<29 || v>1000) return "HoldCurrentRange_29_1000"; s.hold=v; }
  else if(!strcmp(key,"CurrentLimit")) { if(v<29 || v>1000) return "CurrentLimitRange_29_1000"; s.current_limit=v; }
  else if(!strcmp(key,"Address")) { if(v>3) return "AddressRange_0_3"; s.address=v; }
  else if(!strcmp(key,"Interpolation")) { if(v>1) return "Expected_0_1"; s.interpolate=v; }
  else if(!strcmp(key,"HoldAfterMove")) { if(v>1) return "Expected_0_1"; s.hold_after_move=v; }
  else if(!strcmp(key,"Reverse")) { if(v>1) return "Expected_0_1"; s.reverse=v; }
  else return "UnknownSetting";
  return "None";
}
inline bool encodeSettings(const MotionSettings& s,char* out,size_t size) {
  const int n=snprintf(out,size,"{\"Version\":3,\"Interpolation\":%u,\"HoldAfterMove\":%u,\"Address\":%u,\"Rsense\":%u.%06u,\"RsenseSet\":%u,\"Microsteps\":%u,\"Reverse\":%u,\"Current\":%u,\"HoldCurrent\":%u,\"CurrentLimit\":%u,\"Mode\":\"%s\",\"Speed\":%u,\"Accel\":%u}",
      s.interpolate?1:0,s.hold_after_move?1:0,s.address,s.rsense_uohm/1000000,s.rsense_uohm%1000000,s.rsense_set?1:0,s.microsteps,s.reverse?1:0,
      s.run,s.hold,s.current_limit,s.spread?"SpreadCycle":"StealthChop",s.speed,s.accel);
  return n>0 && size_t(n)<size;
}
inline bool decodeSettings(char* json,MotionSettings& result) {
  if(!json || strlen(json)>=384) return false;
  JsonParser parser(json); auto root=parser.getRootObject();
  if(!root || !root["Version"].isNum()) return false;
  uint32_t version;
  if(!unsignedValue(root["Version"].getStr(),version) || version<1 || version>3 || root.size()!=11+version) return false;
  const bool legacy=version==1;
  MotionSettings s; // Version 1 defaults to HoldAfterMove=false; no boot rewrite.
  if(version==3) {
    auto interpolation=root["Interpolation"];
    if(!interpolation.isNum() || strcmp(setSetting(s,"Interpolation",interpolation.getStr()),"None")) return false;
  }
  if(!legacy) {
    auto hold=root["HoldAfterMove"];
    if(!hold.isNum() || strcmp(setSetting(s,"HoldAfterMove",hold.getStr()),"None")) return false;
  }
  const char* keys[]={"Address","Rsense","Microsteps","Reverse","Current","HoldCurrent","CurrentLimit","Mode","Speed","Accel"};
  for(const char* key:keys) {
    auto token=root[key];
    if(!token || (!strcmp(key,"Mode") ? !token.isStr() : !token.isNum())) return false;
    if(strcmp(setSetting(s,key,token.getStr()),"None")) return false;
  }
  uint32_t v;
  if(!root["RsenseSet"].isNum() || !unsignedValue(root["RsenseSet"].getStr(),v) || v>1) return false;
  s.rsense_set=true; // Accept legacy RsenseSet=0/1; hardware value is authoritative.
  if(validateMotion(s)) return false;
  result=s; return true;
}
}
#endif
