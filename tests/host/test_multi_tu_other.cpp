// Second translation unit for the ESP8266 multi-TU test: includes the library headers directly,
// just like any other .cpp of a sketch. If any function in ESP8266_ISR_Timer-Impl.h were not
// inline, linking this file together with test_multi_tu_main.cpp would fail with
// "multiple definition" errors.
#include "Arduino.h"
#include "ESP8266TimerInterrupt.h"
#include "ESP8266_ISR_Timer.h"

static int g_otherTuCbCalls = 0;

static void otherTuCallback()
{
  g_otherTuCbCalls++;
}

extern void hostAdvanceMillis(unsigned long ms);

int otherTuRunIsrTimer()
{
  ESP8266_ISR_Timer localTimer;

  g_otherTuCbCalls = 0;
  localTimer.setInterval(100, otherTuCallback);
  hostAdvanceMillis(100);
  localTimer.run();                               // fires once
  localTimer.deleteTimer(0);
  localTimer.setTimeout(50, otherTuCallback);
  hostAdvanceMillis(50);
  localTimer.run();                               // fires once and frees the slot
  localTimer.run();                               // nothing left to fire

  return g_otherTuCbCalls;
}

bool otherTuAttachDriver()
{
  ESP8266TimerInterrupt localDriver;

  return localDriver.attachInterruptInterval(1000, otherTuCallback);
}
