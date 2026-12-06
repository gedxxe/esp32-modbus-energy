// SPDX-License-Identifier: GPL-3.0-only
// Install the supplied FortMeter 4.2.0-rc.12 library ZIP in Arduino IDE before compiling.
#include <Arduino.h>
#include <FortDiagnostics.h>
#include <HeltecBoardPins.h>
HardwareSerial fortUART(1);
char fortLog[8192]={};
fort::FortDiagnostics debug(fortUART,fortLog,sizeof(fortLog));
void setBoardDefaults(){
  debug.options=fort::FortDiagnostics::DebugOptions{};
  debug.options.manualDirection=true;
  debug.options.rx=heltec_board::PIN_RX;
  debug.options.tx=heltec_board::PIN_TX;
  debug.options.dir=heltec_board::PIN_RS485_DE;
  debug.pinReserved=heltec_board::diagnosticPinReserved;
}
void setup(){
  Serial.begin(115200); // UART0 via the CP2102.
  debug.serialInputEnabled=true;debug.serialOutput=true;
  setBoardDefaults();
  debug.onResume=[](){
    debug.emergencyStop();setBoardDefaults();debug.current=fort::FortDiagnostics::Link{};
    debug.activeBaud=0;debug.openLink(debug.current);debug.logf("[RESUMED] Standalone startup settings restored. Use status to inspect them.\n");
  };
  debug.openLink(debug.current);debug.help();debug.showStatus();
}
void loop(){debug.tick();debug.drainSerial();delay(5);}
