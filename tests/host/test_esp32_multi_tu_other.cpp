// Second translation unit for the ESP32 multi-TU test: includes the library headers directly,
// just like any other .cpp of a sketch. If any function in ESP32_ISR_Timer-Impl.h were not
// inline, linking this file together with test_esp32_multi_tu_main.cpp would fail with
// "multiple definition" errors.
#include "Arduino.h"
#include <driver/timer.h>
#include "ESP32TimerInterrupt.h"
#include "ESP32_ISR_Timer.h"

static int g_otherTuCbCalls = 0;

static void otherTuCallback()
{
  g_otherTuCbCalls++;
}

extern void hostAdvanceMillis(unsigned long ms);

int otherTuRunIsrTimer()
{
  ESP32_ISR_Timer localTimer;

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

static bool otherTuTimerCallback(void*)
{
  return false;
}

bool otherTuAttachDriver()
{
  ESP32TimerInterrupt localDriver(0);

  return localDriver.setInterval(1000, otherTuTimerCallback);
}
