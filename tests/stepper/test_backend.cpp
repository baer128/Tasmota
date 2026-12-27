// SPDX-License-Identifier: GPL-3.0-or-later
#define USE_TMC2209
#define USE_UFILESYS
#define USE_GENERIC_STEPPER
#define ESP32
#include "fakes/sdk.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdarg>
fake::State fake::state;
#include "../../tasmota/tmotor_backend.cpp"
#define PROGMEM
#define PSTR(x) x
constexpr uint32_t FUNC_COMMAND=1,FUNC_ACTIVE=2,FUNC_LOOP=3,FUNC_SLEEP_LOOP=4,FUNC_ABOUT_TO_RESTART=5,FUNC_INTERRUPT_STOP=6,FUNC_SAVE_SETTINGS=7,FUNC_SAVE_BEFORE_RESTART=8,FUNC_PRE_INIT=9,FUNC_JSON_APPEND=10,FUNC_RESET_SETTINGS=11,FUNC_WEB_ADD_BUTTON=12,FUNC_WEB_ADD_HANDLER=13,FUNC_INTERRUPT_START=14,GPIO_NONE=0;
struct { char* data; size_t data_len; } XdrvMailbox;
bool pin_conflict=false;
enum { GPIO_TMC2209_STEP=900,GPIO_TMC2209_DIR,GPIO_TMC2209_EN,GPIO_TMC2209_RX,GPIO_TMC2209_TX };
std::map<unsigned,unsigned> pinmap={{23,GPIO_TMC2209_STEP<<5},{18,GPIO_TMC2209_DIR<<5},{2,GPIO_TMC2209_EN<<5},{26,GPIO_TMC2209_RX<<5},{27,GPIO_TMC2209_TX<<5}};
uint32_t GetPin(uint32_t p) { return pin_conflict?1:pinmap[p]; }
int Pin(unsigned role) { for(unsigned p=0;p<40;++p) if(GetPin(p)==(role<<5)) return p; return -1; }
bool PinUsed(unsigned role) { return Pin(role)>=0; }
std::map<std::string,std::string> files;
bool save_fail=false,rename_fail=false,short_write=false;
void (*save_callback)()=nullptr;
bool TfsFileExists(const char* p) { return files.count(p); }
String TfsLoadString(const char* p) { return files.count(p) ? files[p] : ""; }
bool TfsSaveFile(const char* p,const uint8_t* b,unsigned n) {
  if(save_callback) save_callback();
  if(save_fail) return false;
  files[p]=std::string(reinterpret_cast<const char*>(b),short_write?n/2:n); return true;
}
bool TfsRenameFile(const char* from,const char* to) {
  if(rename_fail || !files.count(from)) return false;
  files[to]=files[from]; files.erase(from); return true;
}
std::vector<std::string> events;
constexpr unsigned RESULT_OR_STAT=0;

char response[4096];
void Response_P(const char* fmt,...) { va_list ap;va_start(ap,fmt);vsnprintf(response,sizeof(response),fmt,ap);va_end(ap); }
void ResponseAppend_P(const char* fmt,...) { size_t n=strlen(response);va_list ap;va_start(ap,fmt);vsnprintf(response+n,sizeof(response)-n,fmt,ap);va_end(ap); }
void (*event_callback)()=nullptr;
void MqttPublishPrefixTopicRulesProcess_P(unsigned,const char*) { events.emplace_back(response); if(event_callback) event_callback(); }
std::string requested_command;
unsigned command_dispatches=0;
bool DecodeCommand(const char* names,void (* const handlers[])(void)) {
  std::string table=names;
  size_t from=table.find('|')+1; unsigned index=0;
  while(from<table.size()) {
    size_t end=table.find('|',from); if(end==std::string::npos) end=table.size();
    if(table.substr(from,end-from)==requested_command) { ++command_dispatches;handlers[index]();return true; }
    ++index;from=end+1;
  }
  return false;
}
#ifdef USE_WEBSERVER
#include "fakes/tasmota_web.h"
#endif
#include "../../tasmota/tasmota_xdrv_driver/xdrv_125_generic_stepper.ino"
unsigned settings_writes=0;
void SettingsSave(uint8_t rotate) {
  if(TmotorDeferSettingsSave(rotate)) return;
  Xdrv125(FUNC_SAVE_SETTINGS);
  ++settings_writes;
}
using generic_stepper::Error;
tmotor::Pins testPins() { tmotor::Pins p; p.step=23;p.dir=18;p.enable=2;p.rx=26;p.tx=27;return p; }
tmotor::MotionSettings diagnosticSettings() { tmotor::MotionSettings s;s.spread=TMOTOR_TEST_SPREADCYCLE;return s; }
void reset() { fake::state=fake::State{}; }
void noMotion() {
  assert(fake::state.en_low==0 && fake::state.transmissions==0 && fake::state.enabled==0);
}
void cleaned() {
  assert(!fake::state.installed[1] && !fake::state.installed[2]);
  assert(!fake::state.channel && !fake::state.encoder);
  assert(fake::state.registry.claim(2,3,0,true));
  assert(fake::state.registry.release(2,true));
  noMotion();
}
int main() {
  {
    reset();
    assert(gpio_set_level(TMOTOR_ENABLE,1)==ESP_OK);
    assert(gpio_set_direction(TMOTOR_ENABLE,GPIO_MODE_OUTPUT)==ESP_OK);
    assert(gpio_get_level(TMOTOR_ENABLE)==0);
    assert(gpio_set_direction(TMOTOR_ENABLE,GPIO_MODE_INPUT_OUTPUT)==ESP_OK);
    assert(gpio_get_level(TMOTOR_ENABLE)==1);
  }
  {
    reset(); tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(fake::state.calls.empty());
    assert(b.release() && fake::state.calls.empty());
    assert(b.reserveUart(generic_stepper::Config{})==Error::HardwareLocked);
    assert(b.verifyDriver(generic_stepper::Config{})==Error::HardwareLocked);
    assert(b.reservePulseEngine(generic_stepper::Config{})==Error::EngineUnavailable);
    generic_stepper::Controller locked(&b,false);
    assert(locked.initialize(generic_stepper::Config{})==Error::HardwareLocked);
    assert(b.diagnose(0,false,diagnosticSettings()).error==Error::HardwareLocked);
    assert(b.diagnose(4,true,diagnosticSettings()).error==Error::HardwareLocked);
    assert(!b.start(160)); assert(fake::state.calls.empty());
  }
  for(bool spread_high : {false,true}) for(uint8_t a=0;a<4;++a) {
    reset(); fake::state.address=a; fake::state.regs[6] |= a<<2;
    if(spread_high) fake::state.regs[6] |= 1U<<8;
    tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    const auto d=b.diagnose(a,true,diagnosticSettings());
    assert(d.error==(TMOTOR_TEST_SPREADCYCLE ? Error::None : Error::InvalidConfig));
    assert(d.chopper_verified && d.spreadcycle_requested==bool(TMOTOR_TEST_SPREADCYCLE));
    assert(d.communication && d.registers && d.current_write_ack && d.engine_checked && d.cleanup);
    assert(d.current.irun==6 && d.current.ihold==2 && !d.current.stealthchop_range);
    assert(d.uart_port==2);
    assert(d.ifcnt==2); // Four writes across 255 -> 0.
    assert((d.gconf&0xc3)==0xc0 && (d.chopconf&15)==0);
    assert(tmotor::spreadCycleSelected(d.gconf,d.ioin)==bool(TMOTOR_TEST_SPREADCYCLE));
    assert(((d.chopconf>>24)&15)==4 && (d.chopconf&(1U<<17)));
    assert(fake::state.regs[0x10]==0x10602);
    assert(std::find(fake::state.read_regs.begin(),fake::state.read_regs.end(),0x10)==fake::state.read_regs.end());
    assert(!b.start(-160)); cleaned();
    assert(fake::state.gpio[2]==1);
    assert(fake::state.gpio_mode[2]==GPIO_MODE_INPUT_OUTPUT);
    assert(b.release()); // Idempotent, EN remains high.
  }
  {
    reset(); fake::state.spread_changes=true; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    auto d=b.diagnose(0,true,diagnosticSettings());
    assert(d.error==Error::InvalidConfig && !strcmp(d.reason,"ChopperSelectionChanged"));
    assert(!d.chopper_verified && !d.registers && !d.engine_checked && d.cleanup);
    cleaned();
  }
  {
    reset(); fake::state.installed[2]=true; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    auto d=b.diagnose(0,true,diagnosticSettings());
    assert(d.uart_port==1 && d.cleanup && d.registers);
    assert(fake::state.installed[2] && !fake::state.installed[1]); noMotion();
  }
  for(const char* api : {"uart_driver_install","uart_param_config","uart_set_pin","uart_write_bytes",
                         "uart_wait_tx_done","uart_flush_input","uart_read_bytes",
                         "rmt_new_tx_channel","rmt_new_copy_encoder"}) {
    reset(); fake::state.fail=api; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    auto d=b.diagnose(0,true,diagnosticSettings());
    assert(d.error!=Error::None && d.cleanup);
    cleaned();
  }
  {
    reset(); fake::state.fail="uart_driver_install"; fake::state.foreign_install=true;
    tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(b.diagnose(0,true,diagnosticSettings()).error==Error::CleanupFailed);
    assert(fake::state.installed[2]);
    assert(std::find(fake::state.calls.begin(),fake::state.calls.end(),"uart_driver_delete")==fake::state.calls.end());
    fake::state.installed[2]=false; // Foreign owner removes its own driver.
    fake::state.fail.clear(); assert(b.release()); cleaned();
  }
  for(const char* api : {"gpio_set_level","gpio_set_direction"}) {
    reset(); fake::state.fail=api; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(b.diagnose(0,true,diagnosticSettings()).error==Error::CleanupFailed);
    assert(fake::state.writes==0); noMotion();
  }
  for(const char* api : {"uart_driver_delete","rmt_del_encoder","rmt_del_channel","gpio_reset_pin"}) {
    reset(); fake::state.fail=api; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    auto d=b.diagnose(0,true,diagnosticSettings());
    assert(d.error==Error::CleanupFailed && !d.cleanup);
    if(!strcmp(api,"rmt_del_encoder")) assert(fake::state.encoder && fake::state.channel);
    if(!strcmp(api,"rmt_del_channel")) assert(!fake::state.encoder && fake::state.channel);
    if(!strcmp(api,"uart_driver_delete")) assert(fake::state.installed[2]);
    if(!strcmp(api,"gpio_reset_pin")) assert(!fake::state.registry.claim(2,3,0,true));
    auto count=fake::state.calls.size();
    assert(b.diagnose(0,true,diagnosticSettings()).error==Error::CleanupFailed);
    assert(fake::state.calls.size()==count); // No allocation on dirty ownership.
    fake::state.fail.clear(); assert(b.release()); cleaned();
  }
  for(int fault=0;fault<6;++fault) {
    reset();
    if(fault==0)fake::state.bad_crc=true;
    if(fault==1)fake::state.wrong_master=true;
    if(fault==2)fake::state.drop_write=true;
    if(fault==3)fake::state.bad_gconf=true;
    if(fault==4)fake::state.regs[6]=0x20000001;
    if(fault==5)fake::state.regs[0x6f]=4;
    tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    auto d=b.diagnose(0,true,diagnosticSettings());
    assert(!d.registers && !d.engine_checked && d.cleanup); cleaned();
  }
  {
    reset(); fake::state.regs[6]=0x21000000; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(!b.diagnose(0,true,diagnosticSettings()).communication && fake::state.writes==0); cleaned();
  }
  {
    reset(); tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(!b.diagnose(1,true,diagnosticSettings()).communication && fake::state.writes==0); cleaned();
  }
  // Distinguish transport failures from valid-but-unacceptable IOIN responses.
  for(int fault=0;fault<9;++fault) {
    reset();
    const char* result="ValidReply";
    const char* reason="IoinReadFailed";
    Error expected=Error::CommunicationLost;
    if(fault==0) { fake::state.no_reply=true; fake::state.no_echo=true; result="NoBytes"; }
    if(fault==1) { fake::state.address=3; result="EchoOnly"; }
    if(fault==2) { fake::state.bad_crc=true; result="CrcMismatch"; }
    if(fault==3) { fake::state.wrong_master=true; result="MasterMismatch"; }
    if(fault==4) { fake::state.regs[6]=0; reason="VersionMismatch"; expected=Error::DriverUnavailable; }
    if(fault==5) { fake::state.regs[6]=0x21000005; reason="AddressMismatch"; expected=Error::DriverUnavailable; }
    if(fault==6) { fake::state.regs[6]=0x21000000; reason="EnnLow"; expected=Error::DriverUnavailable; }
    if(fault==7) { fake::state.wrong_register=true; result="RegisterMismatch"; }
    if(fault==8) { fake::state.truncated_reply=true; result="NoValidFrame"; }
    tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    auto d=b.diagnose(0,true,diagnosticSettings());
    assert(d.error==expected && d.uart_ready && !d.communication && d.cleanup);
    assert(d.ioin_read==(fault>=4 && fault<=6) && d.read_register==6);
    assert(!strcmp(d.stage,"Identity") && !strcmp(d.reason,reason) && !strcmp(d.read_result,result));
    assert(d.rx_bytes==unsigned(fault==0?0:fault==1?4:fault==8?7:12));
    assert(fake::state.writes==0); cleaned();
  }
  {
    reset(); fake::state.no_echo=true; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    const auto d=b.diagnose(0,true,diagnosticSettings());
    assert(d.registers && d.ioin_read && d.rx_bytes==8 && d.cleanup);
    assert(!strcmp(d.read_result,"ValidReply")); cleaned();
  }
  {
    reset(); fake::state.installed[1]=fake::state.installed[2]=true;
    tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(b.diagnose(0,true,diagnosticSettings()).error==Error::UartUnavailable);
    assert(fake::state.installed[1] && fake::state.installed[2]);
    assert(std::find(fake::state.calls.begin(),fake::state.calls.end(),"uart_driver_delete")==fake::state.calls.end());
    noMotion();
  }
  {
    reset(); fake::state.force_en_low=true; tmotor::HardwareBackend b; assert(b.setPins(testPins()));
    assert(b.diagnose(0,true,diagnosticSettings()).error==Error::CleanupFailed);
    assert(fake::state.writes==0); noMotion();
  }
  {
    reset(); CmndStepperStatus(); assert(strstr(response,"\"HardwareBackend\":true"));
    for(const char* text : {"","0","4 CONFIRM_POWER_WIRING_EN","0 CONFIRM_POWER_WIRING_EN extra"}) {
      XdrvMailbox.data=const_cast<char*>(text); XdrvMailbox.data_len=strlen(text);
      CmndStepperHardwareTest(); assert(strstr(response,"ExplicitConfirmationRequired"));
    }
    assert(fake::state.calls.empty());
    const char* text="0 CONFIRM_POWER_WIRING_EN";
    XdrvMailbox.data=const_cast<char*>(text); XdrvMailbox.data_len=strlen(text);
    pin_conflict=true; CmndStepperHardwareTest(); assert(strstr(response,"PinsMissingOrInvalid"));
    assert(fake::state.calls.empty());
    pin_conflict=false; CmndStepperHardwareTest();
    assert(strstr(response,"NotSupported_WriteOnly") && strstr(response,"\"HardwareLocked\":true"));
    assert(strstr(response,"\"IRUN\":6") && strstr(response,"\"IHOLD\":2")); cleaned();
    assert(strstr(response,"\"ReadResult\":\"ValidReply\"") && strstr(response,"\"IOINRead\":true"));
    assert(strlen(response)<sizeof(response)-1);
    CmndStepperMove(); noMotion();
  }
  for(unsigned i=0;i<160;++i) {
    auto ticks=tmotor::pulsePeriod(i,160,1000,1000);
    assert(ticks>=1000 && ticks<=32767);
    assert(ticks==tmotor::pulsePeriod(159-i,160,1000,1000));
  }
  assert(tmotor::pulsePeriod(0,160,1,1)==0);
  assert(tmotor::pulsePeriod(0,257,1000,1000)==0);
  puts("PASS: real backend with injected SDK faults, wire replies, IF count wrap, register mismatch, cleanup, EN lock, explicit command, bounded RMT preparation");
  return 0;
}
