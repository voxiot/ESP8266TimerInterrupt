// First translation unit for the ESP8266 multi-TU test (see test_multi_tu_other.cpp).
// Both TUs include ESP8266TimerInterrupt.h and ESP8266_ISR_Timer.h and are linked together:
// all functions must be inline to avoid `Multiple Definitions` Linker errors.
#include <stdio.h>
#include <string.h>

#include "Arduino.h"
#include "ESP8266TimerInterrupt.h"
#include "ESP8266_ISR_Timer.h"

// ---- shared stubs (defined once, in this TU) ----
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

static unsigned long g_millis = 1000;

unsigned long millis()
{
  return g_millis;
}

void hostAdvanceMillis(unsigned long ms)
{
  g_millis += ms;
}

HostSerialStub Serial;

static uint32_t g_lastTicks = 0;

bool timer1_attachInterrupt(void (*)(void)) { return true; }
void timer1_detachInterrupt() {}
void timer1_enable(uint8_t, uint8_t, uint8_t) {}
void timer1_disable() {}
void timer1_write(uint32_t ticks) { g_lastTicks = ticks; }

// ---- helpers implemented in the other TU ----
int  otherTuRunIsrTimer();
bool otherTuAttachDriver();

static int g_mainCbCalls = 0;

static void mainCallback()
{
  g_mainCbCalls++;
}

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

int main()
{
  printf("ESP8266 multi-TU include/link test\n");

  // Same class used from this TU
  {
    ESP8266_ISR_Timer t;

    g_millis = 1000;
    g_mainCbCalls = 0;
    CHECK(t.setInterval(100, mainCallback) == 0);
    hostAdvanceMillis(100);
    t.run();
    CHECK(g_mainCbCalls == 1);
  }

  // Same class (and inline functions) compiled in the other TU, linked with this one
  CHECK(otherTuRunIsrTimer() == 2);

  // Driver class from the other TU
  CHECK(otherTuAttachDriver() == true);
  CHECK(g_lastTicks == 313);

  printf("%d checks, %d failure(s)\n", g_checks, g_failures);

  return (g_failures == 0) ? 0 : 1;
}
