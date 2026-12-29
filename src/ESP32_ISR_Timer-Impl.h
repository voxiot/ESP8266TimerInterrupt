/****************************************************************************************************************************
  ESP32_ISR_Timer-Impl.h
  For ESP32, ESP32_S2, ESP32_S3, ESP32_C3 boards with ESP32 core v2.0.2+
  Written by Khoi Hoang

  Built by Khoi Hoang https://github.com/khoih-prog/ESP32TimerInterrupt
  Fork: https://github.com/voxiot/ESP8266TimerInterrupt
  Licensed under MIT license

  The ESP32, ESP32_S2, ESP32_S3, ESP32_C3 have two timer groups, TIMER_GROUP_0 and TIMER_GROUP_1
  1) each group of ESP32, ESP32_S2, ESP32_S3 has two general purpose hardware timers, TIMER_0 and TIMER_1
  2) each group of ESP32_C3 has ony one general purpose hardware timer, TIMER_0

  All the timers are based on 64-bit counters (except 54-bit counter for ESP32_S3 counter) and 16 bit prescalers.
  The timer counters can be configured to count up or down and support automatic reload and software reload.
  They can also generate alarms when they reach a specific value, defined by the software.
  The value of the counter can be read by the software program.

  Now even you use all these new 16 ISR-based timers,with their maximum interval practically unlimited (limited only by
  unsigned long miliseconds), you just consume only one ESP32-S2 timer and avoid conflicting with other cores' tasks.
  The accuracy is nearly perfect compared to software timers. The most important feature is they're ISR-based timers
  Therefore, their executions are not blocked by bad-behaving functions / tasks.
  This important feature is absolutely necessary for mission-critical tasks.

  Based on SimpleTimer - A timer library for Arduino.
  Author: mromani@ottotecnica.com
  Copyright (c) 2010 OTTOTECNICA Italy

  Based on BlynkTimer.h
  Author: Volodymyr Shymanskyy

  Version: 2.3.0

  Version Modified By   Date      Comments
  ------- -----------  ---------- -----------
  1.0.0   K Hoang      23/11/2019 Initial coding
  1.0.1   K Hoang      27/11/2019 No v1.0.1. Bump up to 1.0.2 to match ESP8266_ISR_TimerInterupt library
  1.0.2   K.Hoang      03/12/2019 Permit up to 16 super-long-time, super-accurate ISR-based timers to avoid being blocked
  1.0.3   K.Hoang      17/05/2020 Restructure code. Add examples. Enhance README.
  1.1.0   K.Hoang      27/10/2020 Restore cpp code besides Impl.h code to use if Multiple-Definition linker error.
  1.1.1   K.Hoang      06/12/2020 Add Version String and Change_Interval example to show how to change TimerInterval
  1.2.0   K.Hoang      08/01/2021 Add better debug feature. Optimize code and examples to reduce RAM usage
  1.3.0   K.Hoang      06/05/2021 Add support to ESP32-S2
  1.4.0   K.Hoang      01/06/2021 Add complex examples. Fix compiler errors due to conflict to some libraries.
  1.4.1   K.Hoang      14/11/2021 Avoid using D1 in examples due to issue with core v2.0.0 and v2.0.1
  1.5.0   K.Hoang      18/01/2022 Fix `multiple-definitions` linker error
  2.0.0   K Hoang      13/02/2022 Add support to new ESP32-S3. Restructure library.
  2.0.1   K Hoang      13/03/2022 Add example to demo how to use one-shot ISR-based timers. Optimize code
  2.0.2   K Hoang      16/06/2022 Add support to new Adafruit boards
  2.1.0   K Hoang      03/08/2022 Suppress errors and warnings for new ESP32 core
  2.2.0   K Hoang      11/08/2022 Add support and suppress warnings for ESP32_C3, ESP32_S2 and ESP32_S3 boards
  2.3.0   K Hoang      16/11/2022 Fix doubled time for ESP32_C3, ESP32_S2 and ESP32_S3
*****************************************************************************************************************************/

#pragma once

#ifndef ISR_TIMER_GENERIC_IMPL_H
#define ISR_TIMER_GENERIC_IMPL_H

#include <string.h>

// Critical section that can be entered from task or ISR context. Newer ESP-IDF versions provide
// the *_SAFE variants; older ones map the task and ISR variants to the same implementation.
// The ESP-IDF macros take a pointer to the portMUX_TYPE, hence the &(mux) below.
#if defined(portENTER_CRITICAL_SAFE)
  #define ISR_TIMER_ENTER_CRITICAL(mux)   portENTER_CRITICAL_SAFE(&(mux))
  #define ISR_TIMER_EXIT_CRITICAL(mux)    portEXIT_CRITICAL_SAFE(&(mux))
#else
  #define ISR_TIMER_ENTER_CRITICAL(mux)   portENTER_CRITICAL(&(mux))
  #define ISR_TIMER_EXIT_CRITICAL(mux)    portEXIT_CRITICAL(&(mux))
#endif

inline ESP32_ISR_Timer::ESP32_ISR_Timer()
  : numTimers (-1)
{
  memset((void*) timer, 0, sizeof (timer));
}

inline void ESP32_ISR_Timer::init()
{
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  unsigned long current_millis = millis();   //elapsed();

  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    memset((void*) &timer[i], 0, sizeof (timer_t));
    timer[i].prev_millis = current_millis;
  }

  numTimers = 0;

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}

inline void IRAM_ATTR ESP32_ISR_Timer::run()
{
  unsigned long current_millis;

  // get current time
  current_millis = millis();   //elapsed();

  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    timer_callback  callback = NULL;
    void*           param    = NULL;
    bool            hasParam = false;

    // ESP32 is a multi core / multi processing chip. It is mandatory to disable task switches during ISR.
    // Only the shared state is accessed inside the critical section. User callbacks are invoked outside it,
    // because the spinlock is not recursive: calling the API (changeInterval, deleteTimer, enableAll, ...)
    // from a callback would deadlock if the lock were still held.
    ISR_TIMER_ENTER_CRITICAL(timerMux);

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

            // Remove the slot before invoking the callback (without calling deleteTimer(), which would
            // re-enter the non-recursive spinlock). A one-shot callback can now re-arm itself into
            // the same slot.
            if (lastRun)
            {
              memset((void*) &timer[i], 0, sizeof (timer_t));
              timer[i].prev_millis = current_millis;

              if (numTimers > 0)
              {
                numTimers--;
              }
            }
          }
        }
      }
    }

    ISR_TIMER_EXIT_CRITICAL(timerMux);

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
inline int8_t ESP32_ISR_Timer::findFirstFreeSlot()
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


inline int8_t ESP32_ISR_Timer::setupTimer(const unsigned long& delay, void* callback, void* param, bool hasParam,
                                   const uint32_t& numRuns)
{
  // A zero delay would make run() divide by zero, and a NULL callback has nothing to run
  if ( (callback == NULL) || (delay == 0) )
  {
    return -1;
  }

  if (numTimers < 0)
  {
    init();
  }

  int8_t freeTimer = -1;
  unsigned long current_millis = millis();

  ISR_TIMER_ENTER_CRITICAL(timerMux);

  freeTimer = findFirstFreeSlot();

  if (freeTimer >= 0)
  {
    timer[freeTimer].delay        = delay;
    timer[freeTimer].callback     = callback;
    timer[freeTimer].param        = param;
    timer[freeTimer].hasParam     = hasParam;
    timer[freeTimer].maxNumRuns   = numRuns;
    timer[freeTimer].enabled      = true;
    timer[freeTimer].prev_millis  = current_millis;

    numTimers++;
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);

  return freeTimer;
}


inline int ESP32_ISR_Timer::setTimer(const unsigned long& delay, const timer_callback& callback, const uint32_t& numRuns)
{
  return setupTimer(delay, (void *)callback, NULL, false, numRuns);
}

inline int ESP32_ISR_Timer::setTimer(const unsigned long& delay, const timer_callback_p& callback, void* param,
                              const uint32_t& numRuns)
{
  return setupTimer(delay, (void *)callback, param, true, numRuns);
}

inline int ESP32_ISR_Timer::setInterval(const unsigned long& delay, const timer_callback& callback)
{
  return setupTimer(delay, (void *)callback, NULL, false, TIMER_RUN_FOREVER);
}

inline int ESP32_ISR_Timer::setInterval(const unsigned long& delay, const timer_callback_p& callback, void* param)
{
  return setupTimer(delay, (void *)callback, param, true, TIMER_RUN_FOREVER);
}

inline int ESP32_ISR_Timer::setTimeout(const unsigned long& delay, const timer_callback& callback)
{
  return setupTimer(delay, (void *)callback, NULL, false, TIMER_RUN_ONCE);
}

inline int ESP32_ISR_Timer::setTimeout(const unsigned long& delay, const timer_callback_p& callback, void* param)
{
  return setupTimer(delay, (void *)callback, param, true, TIMER_RUN_ONCE);
}

inline bool IRAM_ATTR ESP32_ISR_Timer::changeInterval(const uint8_t& numTimer, const unsigned long& delay)
{
  // delay == 0 would make run() divide by zero
  if ( (numTimer >= MAX_NUMBER_TIMERS) || (delay == 0) )
  {
    return false;
  }

  bool result = false;

  // ESP32 is a multi core / multi processing chip. It is mandatory to disable task switches during modifying shared vars
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  // Updates interval of existing specified timer
  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].delay = delay;
    timer[numTimer].prev_millis = millis();
    result = true;
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);

  // false return for non-used numTimer, no callback
  return result;
}

inline void ESP32_ISR_Timer::deleteTimer(const uint8_t& timerId)
{
  if (timerId >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  // ESP32 is a multi core / multi processing chip. It is mandatory to disable task switches during modifying shared vars
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  // nothing to delete if no timers are in use, and don't decrease the number of timers
  // if the specified slot is already empty
  if ( (numTimers > 0) && (timer[timerId].callback != NULL) )
  {
    memset((void*) &timer[timerId], 0, sizeof (timer_t));
    timer[timerId].prev_millis = millis();

    // update number of timers
    numTimers--;
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}

// function contributed by code@rowansimms.com
inline void ESP32_ISR_Timer::restartTimer(const uint8_t& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  // ESP32 is a multi core / multi processing chip. It is mandatory to disable task switches during modifying shared vars
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  timer[numTimer].prev_millis = millis();

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}


inline bool ESP32_ISR_Timer::isEnabled(const uint8_t& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return false;
  }

  ISR_TIMER_ENTER_CRITICAL(timerMux);

  bool enabled = timer[numTimer].enabled;

  ISR_TIMER_EXIT_CRITICAL(timerMux);

  return enabled;
}


inline void ESP32_ISR_Timer::enable(const uint8_t& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  ISR_TIMER_ENTER_CRITICAL(timerMux);

  // Only timers with a callback assigned (used) can be enabled
  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].enabled = true;
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}


inline void ESP32_ISR_Timer::disable(const uint8_t& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  ISR_TIMER_ENTER_CRITICAL(timerMux);

  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].enabled = false;
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}

inline void ESP32_ISR_Timer::enableAll()
{
  // ESP32 is a multi core / multi processing chip. It is mandatory to disable task switches during modifying shared vars
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  // Enable all timers with a callback assigned (used)
  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    if (timer[i].callback != NULL)
    {
      timer[i].enabled = true;
    }
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}

inline void ESP32_ISR_Timer::disableAll()
{
  // ESP32 is a multi core / multi processing chip. It is mandatory to disable task switches during modifying shared vars
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  // Disable all timers with a callback assigned (used)
  for (uint8_t i = 0; i < MAX_NUMBER_TIMERS; i++)
  {
    if (timer[i].callback != NULL)
    {
      timer[i].enabled = false;
    }
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}

inline void ESP32_ISR_Timer::toggle(const uint8_t& numTimer)
{
  if (numTimer >= MAX_NUMBER_TIMERS)
  {
    return;
  }

  ISR_TIMER_ENTER_CRITICAL(timerMux);

  if (timer[numTimer].callback != NULL)
  {
    timer[numTimer].enabled = !timer[numTimer].enabled;
  }

  ISR_TIMER_EXIT_CRITICAL(timerMux);
}


inline int8_t ESP32_ISR_Timer::getNumTimers()
{
  ISR_TIMER_ENTER_CRITICAL(timerMux);

  int8_t result = numTimers;

  ISR_TIMER_EXIT_CRITICAL(timerMux);

  return result;
}

#endif    // ISR_TIMER_GENERIC_IMPL_H

