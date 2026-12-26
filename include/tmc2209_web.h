// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMC2209_WEB_H
#define TMC2209_WEB_H
// Standard Tasmota webserver hooks. Only validated numeric values are echoed.
// This page configures a disabled motor; it never enables or moves it.
void TmotorWebNumber(const char* key,const char* label,uint32_t value,uint32_t min,uint32_t max) {
  WSContentSend_P(PSTR("<p><label for='%s'>%s</label><input id='%s' name='%s' type='number' required step='1' min='%u' max='%u' value='%u'></p>"),key,label,key,key,min,max,value);
}
void HandleTmc2209() {
  if(!HttpCheckPriviledgedAccess()) return;
  const char* message="None";
  if(Webserver->method()==HTTP_POST) {
    if(Webserver->arg("token")!=TmotorBootId || Webserver->arg("confirm")!="1") message="ConfirmationRequired";
    else {
      auto next=TmotorRuntime.settings();
      const char* keys[]={"Address","Rsense","Microsteps","Reverse","Current","HoldCurrent","CurrentLimit","Mode","Speed","Accel","HoldAfterMove","Interpolation"};
      for(const char* key:keys) {
        if(!Webserver->hasArg(key)) { message="MissingParameter"; break; }
        String value=Webserver->arg(key);
        message=tmotor::setSetting(next,key,value.c_str());
        if(strcmp(message,"None")) break;
      }
      if(!strcmp(message,"None")) message=TmotorApplySettings(next);
    }
  }
  WSContentStart_P(PSTR("Configure TMC2209"));
  WSContentSendStyle();
  const auto& s=TmotorRuntime.settings();
  WSContentSend_P(PSTR("<fieldset><legend>TMC2209 (one motor)</legend><p>State: %s; error: %s; storage: %s</p><p>GPIO configuration: %s. Assign STEP, DIR, EN, RX and TX in Configure Module.</p><p>Communication: %s (only monitored while enabled).</p>"),
    TmotorRuntime.state(),TmotorRuntime.error(),TmotorStorageError,TmotorPinsFree()?"Complete":"Missing or invalid",
    TmotorRuntime.enabled()&&TmotorHardware.diagnostic().communication?"Valid":"Inactive / unverified");
  WSContentSend_P(PSTR("<p>Result: %s</p><p>Check the actual sense resistors and motor/board current rating. A wrong R_SENSE can produce a higher physical current. 0.12 ohm is only a provisional default.</p><form method='post' action='tmc2209' onsubmit='return tcvalidate()'><input type='hidden' name='token' value='%s'>"),message,TmotorBootId);
  TmotorWebNumber("Address","UART address (0-3)",s.address,0,3);
  WSContentSend_P(PSTR("<p><label for='Rsense'>R_SENSE (ohm)</label><input id='Rsense' name='Rsense' type='number' required min='0.01' max='1' step='0.000001' value='%u.%06u'></p><p><label>Microsteps per full step</label><select name='Microsteps' id='Microsteps'>"),s.rsense_uohm/1000000,s.rsense_uohm%1000000);
  for(unsigned n=1;n<=256;n*=2) WSContentSend_P(PSTR("<option value='%u'%s>%u</option>"),n,n==s.microsteps?" selected":"",n);
  WSContentSend_P(PSTR("</select></p><p><label>Reverse physical direction</label><select name='Reverse'><option value='0'%s>Off</option><option value='1'%s>On</option></select></p>"),s.reverse?"":" selected",s.reverse?" selected":"");
  WSContentSend_P(PSTR("<p><label>Hold after completed move</label><select name='HoldAfterMove'><option value='0'%s>Off (disable motor)</option><option value='1'%s>On (hold current)</option></select></p>"),s.hold_after_move?"":" selected",s.hold_after_move?" selected":"");
  WSContentSend_P(PSTR("<p><label>MicroPlyer interpolation to 256</label><select name='Interpolation'><option value='0'%s>Off</option><option value='1'%s>On</option></select></p>"),s.interpolate?"":" selected",s.interpolate?" selected":"");
  TmotorWebNumber("CurrentLimit","Motor/board current limit (mA RMS)",s.current_limit,29,1000);
  TmotorWebNumber("Current","Run current (mA RMS)",s.run,29,1000);
  TmotorWebNumber("HoldCurrent","Hold current (mA RMS)",s.hold,29,1000);
  WSContentSend_P(PSTR("<p><label>Chopper mode</label><select id='Mode' name='Mode'><option value='SpreadCycle'%s>SpreadCycle</option><option value='StealthChop'%s>StealthChop</option></select></p>"),s.spread?" selected":"",s.spread?"":" selected");
  TmotorWebNumber("Speed","Speed (microsteps/s)",s.speed,1,tmotor::MaxSpeed);
  TmotorWebNumber("Accel","Acceleration (microsteps/s squared)",s.accel,1,1000000);
  const auto plan=tmotor::motionCurrent(s);
  WSContentSend_P(PSTR("<p>Nominal current (not measured): run %u uA, hold %u uA; IRUN %u, IHOLD %u, VSENSE %u.</p><p><label><input name='confirm' type='checkbox' value='1' required>I checked R_SENSE and the current limit for this board and motor.</label></p><p id='tcerror'></p><button type='submit'%s>Save configuration</button></form></fieldset>"),
    unsigned(plan.run_ma*1000),unsigned(plan.hold_ma*1000),plan.irun,plan.ihold,plan.vsense?1:0,TmotorRuntime.enabled()?" disabled":"");
  WSContentSend_P(PSTR("<script>function tcvalidate(){let v=k=>Number(document.getElementById(k).value),r=v('Current'),h=v('HoldCurrent'),s=v('Rsense'),lim=v('CurrentLimit'),u=.180/((s+.020)*Math.SQRT2*32)*1000;if(r>32*u)u=.325/((s+.020)*Math.SQRT2*32)*1000;let a=Math.floor(r/u),b=Math.floor(Math.min(r,h+.5)/u),e='';if(h>r||r>lim)e='Hold must be <= run <= motor/board limit';else if(a<1||a>32||b<1||b>32)e='Currents not representable with this R_SENSE';else if(document.getElementById('Mode').value==='StealthChop'&&a<9)e='StealthChop requires IRUN >= 8; do not increase current without checking the motor';document.getElementById('tcerror').textContent=e;return !e;}</script>"));
  WSContentSpaceButton(BUTTON_CONFIGURATION); WSContentStop();
}
#endif
