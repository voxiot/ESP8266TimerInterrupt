/****************************************************************************************************************************
  ESP8266_ISR_Timer-Impl.h
  For ESP8266 boards
  Written by Khoi Hoang

  Built by Khoi Hoang https://github.com/khoih-prog/ESP8266TimerInterrupt
  Fork: https://github.com/voxiot/ESP8266TimerInterrupt
  Licensed under MIT license

  The ESP8266 timers are badly designed, using only 23-bit counter along with maximum 256 prescaler. They're only better than UNO / Mega.
  The ESP8266 has two hardware timers, but timer0 has been used for WiFi and it's not advisable to use. Only timer1 is available.
  The timer1's 23-bit counter terribly can count only up to 8,388,607. So the timer1 maximum interval is very short.
  Using 256 prescaler, maximum timer1 interval is only 26.843542 seconds !!!

  Now with these new 16 ISR-based timers, the maximum interval is practically unlimited (limited only by unsigned long milliseconds)
  The accuracy is nearly perfect compared to software timers. The most important feature is they're ISR-based timers
  Therefore, their executions are not blocked by bad-behaving functions / tasks.
  This important feature is absolutely necessary for mission-critical tasks.

  Based on SimpleTimer - A timer library for Arduino.
  Author: mromani@ottotecnica.com
  Copyright (c) 2010 OTTOTECNICA Italy

  Based on BlynkTimer.h
  Author: Volodymyr Shymanskyy

  Version: 1.6.0

  Version Modified By   Date      Comments
  ------- -----------  ---------- -----------
  1.0.0   K Hoang      23/11/2019 Initial coding
  1.0.1   K Hoang      25/11/2019 New release fixing compiler error
  1.0.2   K.Hoang      26/11/2019 Permit up to 16 super-long-time, super-accurate ISR-based timers to avoid being blocked
  1.0.3   K.Hoang      17/05/2020 Restructure code. Fix example. Enhance README.
  1.1.0   K.Hoang      27/10/2020 Restore cpp code besides Impl.h code to use if Multiple-Definition linker error.
  1.1.1   K.Hoang      06/12/2020 Add Version String and Change_Interval example to show how to change TimerInterval
  1.2.0   K.Hoang      08/01/2021 Add better debug feature. Optimize code and examples to reduce RAM usage
  1.3.0   K.Hoang      18/05/2021 Update to match new ESP8266 core v3.0.0
  1.4.0   K.Hoang      01/06/2021 Add complex examples. Fix compiler errors due to conflict to some libraries.
  1.4.1   K.Hoang      22/11/2021 Tested with core v3.0.2. Add instructions in README.md
  1.5.0   K.Hoang      18/01/2022 Fix `multiple-definitions` linker error. Fix bug and add more accurate but shorter timer
  1.6.0   K.Hoang      13/02/2022 Add example to demo how to use one-shot ISR-based timers. Optimize code
*****************************************************************************************************************************/

#pragma once

#if !defined(ESP8266)
  #error This code is designed to run on ESP8266 and ESP8266-based boards! Please check your Tools->Board setting.
#endif

#ifndef ISR_TIMER_GENERIC_IMPL_H
#define ISR_TIMER_GENERIC_IMPL_H

//#include "ESP8266_ISR_Timer.h"
#include <string.h>

// Select time function:
//static inline unsigned long elapsed() { return micros(); }
static inline unsigned long elapsed()
{
  return millis();
}

// Nesting-safe critical section helpers.
// The timer1 ISR already runs with interrupts disabled (the ESP8266 core masks them before calling
// the user callback), and the API can be called from inside a timer callback. So the interrupt state
// has to be saved/restored instead of blindly enabling interrupts on exit.
static inline uint32_t isrTimerEnterCritical()
{
#if defined(xt_rsil)
  return xt_rsil(15);
#else
  noInterrupts();
  return 0;
#endif
}

static inline void isrTimerExitCritical(uint32_t savedState)
{
#if defined(xt_wsr_ps)
  xt_wsr_ps(savedState);
#else
  (void) savedState;
  interrupts();
#endif
}


inline ESP8266_ISR_Timer::ESP8266_ISR_Timer()
  : numTimers (-1)
{
  memset((void*) timer, 0, sizeof (timer));
}

inline void IRAM_ATTR ESP8266_ISR_Timer::init()
{
  uint32_t savedState = isrTimerEnterCritical();

  unsigned long current_millis = millis();   //elapsed();

  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    memset((void*) &timer[i], 0, sizeof (timer_t));
    timer[i].prev_millis = current_millis;
  }

  numTimers = 0;

  isrTimerExitCritical(savedState);
}


inline void IRAM_ATTR ESP8266_ISR_Timer::run()
{
  unsigned long current_millis;

  // get current time
  current_millis = millis();   //elapsed();

  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    timer_callback  callback = NULL;
    void*           param    = NULL;
    bool            hasParam = false;

    uint32_t savedState = isrTimerEnterCritical();

    // no callback == no timer, i.e. jump over empty slots
    if (timer[i].callback != NULL)
    {
      // is it time to process this timer ?
      // see http://arduino.cc/forum/index.php/topic,124048.msg932592.html#msg932592

      if ( (timer[i].delay > 0) && ((current_millis - timer[i].prev_millis) >= timer[i].delay) )
      {
        unsigned long skipTimes = (current_millis - timer[i].prev_millis) / timer[i].delay;
        // update time
        timer[i].prev_millis += timer[i].delay * skipTimes;

        // check if the timer callback has to be executed
        if (timer[i].enabled)
        {
          bool runOnce = false;
          bool lastRun = false;

          // "run forever" timers must always be executed
          if (timer[i].maxNumRuns == TIMER_RUN_FOREVER)
          {
            runOnce = true;
          }
          // other timers get executed the specified number of times
          else if (timer[i].numRuns < timer[i].maxNumRuns)
          {
            runOnce = true;
            timer[i].numRuns++;

            // after the last run, delete the timer
            if (timer[i].numRuns >= timer[i].maxNumRuns)
            {
              lastRun = true;
            }
          }

          if (runOnce)
          {
            callback = (timer_callback) timer[i].callback;
            param    = timer[i].param;
            hasParam = timer[i].hasParam;

            // Free the slot before invoking the callback, so a one-shot callback can re-arm itself
            // into the same slot. deleteTimer() is nesting-safe because the interrupt state is saved/restored.
            if (lastRun)
            {
              deleteTimer(i);
            }
          }
        }
      }
    }

    isrTimerExitCritical(savedState);

    // Invoke the callback outside the critical section, so callbacks can safely use the API
    if (callback != NULL)
    {
      if (hasParam)
        (*(timer_callback_p) callback)(param);
      else
        (*callback)();
    }
  }
}


// find the first available slot
// return -1 if none found
inline int8_t IRAM_ATTR ESP8266_ISR_Timer::findFirstFreeSlot()
{
  // all slots are used
  if (numTimers >= MAX_NUMBER_TIMERS)
  {
    return -1;
  }

  // return the first slot with no callback (i.e. free)
  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    if (timer[i].callback == NULL)
    {
      return i;
    }
  }

  // no free slots found
  return -1;
}


inline int8_t IRAM_ATTR ESP8266_ISR_Timer::setupTimer(const unsigned long& d, void* f, void* p, bool h, const unsigned& n)
{
  // A zero delay would make run() divide by zero, and a NULL callback has nothing to run
  if ( (f == NULL) || (d == 0) )
  {
    return -1;
  }

  if (numTimers < 0)
  {
    init();
  }

  int8_t freeTimer = -1;

  uint32_t savedState = isrTimerEnterCritical();

  freeTimer = findFirstFreeSlot();

  if (freeTimer >= 0)
  {
    timer[freeTimer].delay = d;
    timer[freeTimer].callback = f;
    timer[freeTimer].param = p;
    timer[freeTimer].hasParam = h;
    timer[freeTimer].maxNumRuns = n;
    timer[freeTimer].enabled = true;
    timer[freeTimer].prev_millis = elapsed();

    numTimers++;
  }

  isrTimerExitCritical(savedState);

  return freeTimer;
}


inline int IRAM_ATTR ESP8266_ISR_Timer::setTimer(const unsigned long& d, const timer_callback& f, const unsigned& n)
{
  return setupTimer(d, (void *)f, NULL, false, n);
}

inline int IRAM_ATTR ESP8266_ISR_Timer::setTimer(const unsigned long& d, const timer_callback_p& f, void* p, const unsigned& n)
{
  return setupTimer(d, (void *)f, p, true, n);
}

inline int IRAM_ATTR ESP8266_ISR_Timer::setInterval(const unsigned long& d, const timer_callback& f)
{
  return setupTimer(d, (void *)f, NULL, false, TIMER_RUN_FOREVER);
}

inline int IRAM_ATTR ESP8266_ISR_Timer::setInterval(const unsigned long& d, const timer_callback_p& f, void* p)
{
  return setupTimer(d, (void *)f, p, true, TIMER_RUN_FOREVER);
}

inline int IRAM_ATTR ESP8266_ISR_Timer::setTimeout(const unsigned long& d, const timer_callback& f)
{
  return setupTimer(d, (void *)f, NULL, false, TIMER_RUN_ONCE);
}

inline int IRAM_ATTR ESP8266_ISR_Timer::setTimeout(const unsigned long& d, const timer_callback_p& f, void* p)
{
  return setupTimer(d, (void *)f, p, true, TIMER_RUN_ONCE);
}

inline bool IRAM_ATTR ESP8266_ISR_Timer::changeInterval(const unsigned& numTimer, const unsigned long& d)
{
  // d == 0 would make run() divide by zero
  if ( (numTimer >= MAX_NUMBER_TIMERS) || (d == 0) )
  {
    return false;
  }

  bool result = false;

  uint32_t savedState = isrTimerEnterCritical();

  // Updates interval of existing specified timer
  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].delay = d;
    timer[numTimer].prev_millis = elapsed();
    result = true;
  }

  isrTimerExitCritical(savedState);

  // false return for non-used numTimer, no callback
  return result;
}

inline void IRAM_ATTR ESP8266_ISR_Timer::deleteTimer(const unsigned& timerId)
{
  if (timerId >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  uint32_t savedState = isrTimerEnterCritical();

  // nothing to delete if no timers are in use, and don't decrease the number of timers
  // if the specified slot is already empty
  if ( (numTimers > 0) && (timer[timerId].callback != NULL) )
  {
    memset((void*) &timer[timerId], 0, sizeof (timer_t));
    timer[timerId].prev_millis = elapsed();

    // update number of timers
    numTimers--;
  }

  isrTimerExitCritical(savedState);
}


// function contributed by code@rowansimms.com
inline void IRAM_ATTR ESP8266_ISR_Timer::restartTimer(const unsigned& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  uint32_t savedState = isrTimerEnterCritical();

  timer[numTimer].prev_millis = elapsed();

  isrTimerExitCritical(savedState);
}


inline bool IRAM_ATTR ESP8266_ISR_Timer::isEnabled(const unsigned& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return false;
  }

  uint32_t savedState = isrTimerEnterCritical();

  bool enabled = timer[numTimer].enabled;

  isrTimerExitCritical(savedState);

  return enabled;
}


inline void IRAM_ATTR ESP8266_ISR_Timer::enable(const unsigned& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  uint32_t savedState = isrTimerEnterCritical();

  // Only timers with a callback assigned (used) can be enabled
  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].enabled = true;
  }

  isrTimerExitCritical(savedState);
}


inline void IRAM_ATTR ESP8266_ISR_Timer::disable(const unsigned& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  uint32_t savedState = isrTimerEnterCritical();

  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].enabled = false;
  }

  isrTimerExitCritical(savedState);
}

inline void IRAM_ATTR ESP8266_ISR_Timer::enableAll()
{
  uint32_t savedState = isrTimerEnterCritical();

  // Enable all timers with a callback assigned (used)
  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    if (timer[i].callback != NULL)
    {
      timer[i].enabled = true;
    }
  }

  isrTimerExitCritical(savedState);
}

inline void IRAM_ATTR ESP8266_ISR_Timer::disableAll()
{
  uint32_t savedState = isrTimerEnterCritical();

  // Disable all timers with a callback assigned (used)
  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    if (timer[i].callback != NULL)
    {
      timer[i].enabled = false;
    }
  }

  isrTimerExitCritical(savedState);
}

inline void IRAM_ATTR ESP8266_ISR_Timer::toggle(const unsigned& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  uint32_t savedState = isrTimerEnterCritical();

  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].enabled = !timer[numTimer].enabled;
  }

  isrTimerExitCritical(savedState);
}


inline int8_t IRAM_ATTR ESP8266_ISR_Timer::getNumTimers()
{
  uint32_t savedState = isrTimerEnterCritical();

  int8_t result = numTimers;

  isrTimerExitCritical(savedState);

  return result;
}

#endif    // ISR_TIMER_GENERIC_IMPL_H
