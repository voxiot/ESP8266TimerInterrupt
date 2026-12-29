/****************************************************************************************************************************
  multiFileProject.cpp
  For ESP8266 boards
  Written by Khoi Hoang

  Built by Khoi Hoang https://github.com/khoih-prog/ESP8266TimerInterrupt
  Fork: https://github.com/voxiot/ESP8266TimerInterrupt
  Licensed under MIT license
*****************************************************************************************************************************/

// To demo how to include files in multi-file Projects

#include "multiFileProject.h"

ESP8266Timer ITimer;
ESP8266_ISR_Timer ISR_Timer;

volatile uint32_t timerHandlerCount    = 0;
volatile uint32_t doingSomething0Count = 0;

void IRAM_ATTR TimerHandler()
{
  ISR_Timer.run();

  // Serial.print() and friends must not be called from the ISR, so just count
  timerHandlerCount++;
}

void doingSomething0()
{
  doingSomething0Count++;
}

void setupISR()
{
  if (ITimer.attachInterruptInterval(1000 * 1000, TimerHandler))
  {
    Serial.print(F("Starting ITimer OK"));
  }
  else
    Serial.println(F("Can't set ITimer. Select another freq. or timer"));

  ISR_Timer.setInterval(3000, doingSomething0);
}
