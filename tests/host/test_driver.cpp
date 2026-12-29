// Host-side tests for src/ESP8266TimerInterrupt.h (ESP8266 hardware timer driver).
// Build and run with tests/host/run_tests.ps1
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "Arduino.h"

// ---- simulated interrupt state ----
int g_interruptLevel = 0;
int g_xtRsilCalls    = 0;

uint32_t host_xt_rsil(int level)
{
  uint32_t previous = (uint32_t) g_interruptLevel;
  g_interruptLevel = level;
  g_xtRsilCalls++;
  return previous;
}

void host_xt_wsr_ps(uint32_t state)
{
  g_interruptLevel = (int) state;
}

unsigned long millis()
{
  return 0;
}

HostSerialStub Serial;

// ---- Timer1 hardware simulation ----
static int      hwAttachCalls  = 0;
static int      hwDetachCalls  = 0;
static int      hwEnableCalls  = 0;
static int      hwDisableCalls = 0;
static uint32_t hwTicks        = 0;
static uint8_t  hwDivider      = 0xFF;
static void   (*hwCallback)()  = NULL;

bool timer1_attachInterrupt(void (*userFunc)(void))
{
  hwCallback = userFunc;
  hwAttachCalls++;
  return true;
}

void timer1_detachInterrupt()
{
  hwCallback = NULL;
  hwDetachCalls++;
}

void timer1_enable(uint8_t divider, uint8_t int_type, uint8_t reload)
{
  (void) int_type;
  (void) reload;
  hwDivider = divider;
  hwEnableCalls++;
}

void timer1_disable()
{
  hwDisableCalls++;
}

void timer1_write(uint32_t ticks)
{
  hwTicks = ticks;
}

#include "ESP8266TimerInterrupt.h"

static int g_failures = 0;
static int g_checks   = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    g_checks++;                                                            \
    if (!(cond)) {                                                         \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
      g_failures++;                                                        \
    }                                                                      \
  } while (0)

static void dummyCallback()
{
}

static void otherCallback()
{
}

static void resetHardware()
{
  hwAttachCalls  = 0;
  hwDetachCalls  = 0;
  hwEnableCalls  = 0;
  hwDisableCalls = 0;
  hwTicks        = 0;
  hwDivider      = 0xFF;
  hwCallback     = NULL;
}

int main()
{
  const float clockFreq = (float) TIM_CLOCK_FREQ;
  const float minFreq   = clockFreq / MAX_ESP8266_COUNT;

  printf("ESP8266TimerInterrupt host tests (TIM_CLOCK_FREQ = %.1f Hz, minFreq = %.9f Hz)\n",
         (double) clockFreq, (double) minFreq);

  // ---- invalid parameters are rejected without touching state or hardware ----
  resetHardware();
  {
    ESP8266TimerInterrupt timer;

    CHECK(timer.attachInterruptInterval(0, dummyCallback) == false);
    CHECK(timer.setInterval(0, dummyCallback) == false);
    CHECK(timer.attachInterrupt(0.0f, dummyCallback) == false);
    CHECK(timer.attachInterrupt(-1.0f, dummyCallback) == false);
    CHECK(timer.attachInterrupt(NAN, dummyCallback) == false);
    CHECK(timer.attachInterrupt(INFINITY, dummyCallback) == false);
    CHECK(timer.attachInterrupt(-INFINITY, dummyCallback) == false);
    CHECK(timer.attachInterrupt(minFreq * 0.99f, dummyCallback) == false);
    CHECK(timer.attachInterrupt(clockFreq * 2.0f, dummyCallback) == false);
    CHECK(timer.attachInterrupt(1.0f, NULL) == false);
    CHECK(timer.attachInterruptInterval(1000, NULL) == false);
    // 1 us is faster than the slowest timer clock tick (3.2 us with TIM_DIV256)
    CHECK(timer.attachInterruptInterval(1, dummyCallback) == false);

    CHECK(hwAttachCalls == 0);
    CHECK(hwEnableCalls == 0);
    CHECK(hwTicks == 0);

    // A rejected configuration must not leave anything for enableTimer()/reattachInterrupt()
    timer.enableTimer();
    timer.reattachInterrupt();
    CHECK(hwEnableCalls == 0);
    CHECK(hwAttachCalls == 0);
  }

  // ---- valid boundary frequencies ----
  resetHardware();
  {
    ESP8266TimerInterrupt timer;

    CHECK(timer.attachInterrupt(minFreq, dummyCallback) == true);
    CHECK(hwEnableCalls == 1);
    CHECK(hwTicks == (uint32_t) MAX_ESP8266_COUNT);
    CHECK(hwDivider == TIM_DIV);
    CHECK(hwCallback == dummyCallback);

    CHECK(timer.attachInterrupt(clockFreq, dummyCallback) == true);
    CHECK(hwTicks == 1);

    CHECK(timer.attachInterrupt(10.0f, otherCallback) == true);
    CHECK(hwTicks == 31250);
    CHECK(hwCallback == otherCallback);
  }

  // ---- interval validation, rounding and no side effects on error ----
  resetHardware();
  {
    ESP8266TimerInterrupt timer;

    // 1 ms at TIM_DIV256 = 312.5 ticks -> rounded to 313
    CHECK(timer.attachInterruptInterval(1000, dummyCallback) == true);
    CHECK(hwTicks == 313);

    // A failed call keeps the previous configuration intact
    const uint32_t ticksBefore   = hwTicks;
    const int      enablesBefore = hwEnableCalls;
    CHECK(timer.attachInterruptInterval(30000000UL, otherCallback) == false);
    CHECK(timer.attachInterruptInterval(0, otherCallback) == false);
    CHECK(timer.attachInterrupt(-10.0f, otherCallback) == false);
    CHECK(hwTicks == ticksBefore);
    CHECK(hwEnableCalls == enablesBefore);
    CHECK(hwCallback == dummyCallback);

    timer.disableTimer();
    timer.enableTimer();
    CHECK(hwEnableCalls == enablesBefore + 1);
    CHECK(hwTicks == ticksBefore);
    CHECK(hwCallback == dummyCallback);

    // Largest accepted interval
    CHECK(timer.attachInterruptInterval(26843542UL, dummyCallback) == true);
    CHECK(hwTicks == (uint32_t) MAX_ESP8266_COUNT);

    // Larger than the timer can handle (27 s > 26.843542 s)
    CHECK(timer.attachInterruptInterval(27000000UL, dummyCallback) == false);
    CHECK(timer.attachInterruptInterval(0xFFFFFFFFUL, dummyCallback) == false);
  }

  // ---- detach / disable / enable / stop / restart ----
  resetHardware();
  {
    ESP8266TimerInterrupt timer;

    CHECK(timer.setInterval(1000, dummyCallback) == true);
    CHECK(hwEnableCalls == 1);
    CHECK(hwTicks == 313);

    timer.disableTimer();
    CHECK(hwDisableCalls == 1);
    timer.enableTimer();
    CHECK(hwEnableCalls == 2);
    CHECK(hwCallback == dummyCallback);
    CHECK(hwTicks == 313);

    timer.stopTimer();
    CHECK(hwDisableCalls == 2);
    timer.restartTimer();
    CHECK(hwEnableCalls == 3);
    CHECK(hwTicks == 313);

    timer.detachInterrupt();
    CHECK(hwDisableCalls == 3);
    CHECK(hwDetachCalls == 1);
    CHECK(hwCallback == NULL);

    // After detachInterrupt(), enabling does nothing
    const int enablesAfterDetach = hwEnableCalls;
    const int attachsAfterDetach = hwAttachCalls;
    timer.enableTimer();
    timer.reattachInterrupt();
    timer.restartTimer();
    CHECK(hwEnableCalls == enablesAfterDetach);
    CHECK(hwAttachCalls == attachsAfterDetach);

    // A new attach works after detachInterrupt()
    CHECK(timer.attachInterrupt(10.0f, otherCallback) == true);
    CHECK(hwEnableCalls == enablesAfterDetach + 1);
    CHECK(hwCallback == otherCallback);
    CHECK(hwTicks == 31250);
  }

  printf("%d checks, %d failure(s)\n", g_checks, g_failures);

  return (g_failures == 0) ? 0 : 1;
}
