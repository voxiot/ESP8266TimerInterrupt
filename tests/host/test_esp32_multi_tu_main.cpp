// First translation unit for the ESP32 multi-TU test (see test_esp32_multi_tu_other.cpp).
// Both TUs include ESP32TimerInterrupt.h and ESP32_ISR_Timer.h and are linked together:
// all functions must be inline to avoid `Multiple Definitions` Linker errors.
#include <stdio.h>
#include <string.h>

#include "Arduino.h"
#include <driver/timer.h>
#include "ESP32TimerInterrupt.h"
#include "ESP32_ISR_Timer.h"

// ---- shared stubs (defined once, in this TU) ----
int g_recursiveLockDetected = 0;
int g_lockDepth             = 0;
int g_lockCalls             = 0;

void hostPortEnterCritical(portMUX_TYPE* mux)
{
  g_lockCalls++;

  if (mux->locked)
  {
    mux->recursiveEntries++;
    g_recursiveLockDetected++;
    return;
  }

  mux->locked = 1;
  g_lockDepth++;
}

void hostPortExitCritical(portMUX_TYPE* mux)
{
  if (mux->recursiveEntries > 0)
  {
    mux->recursiveEntries--;
    return;
  }

  mux->locked = 0;
  g_lockDepth--;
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

static uint64_t g_lastAlarm = 0;

esp_err_t timer_init(timer_group_t, timer_idx_t, const timer_config_t*) { return ESP_OK; }
esp_err_t timer_set_counter_value(timer_group_t, timer_idx_t, uint64_t) { return ESP_OK; }
esp_err_t timer_set_alarm_value(timer_group_t, timer_idx_t, uint64_t alarm_value)
{
  g_lastAlarm = alarm_value;
  return ESP_OK;
}
esp_err_t timer_enable_intr(timer_group_t, timer_idx_t) { return ESP_OK; }
esp_err_t timer_disable_intr(timer_group_t, timer_idx_t) { return ESP_OK; }
esp_err_t timer_group_intr_enable(timer_group_t, timer_intr_t) { return ESP_OK; }
esp_err_t timer_group_intr_disable(timer_group_t, timer_intr_t) { return ESP_OK; }
esp_err_t timer_start(timer_group_t, timer_idx_t) { return ESP_OK; }
esp_err_t timer_pause(timer_group_t, timer_idx_t) { return ESP_OK; }
esp_err_t timer_isr_callback_add(timer_group_t, timer_idx_t, timer_isr_t, void*, int) { return ESP_OK; }
esp_err_t timer_isr_callback_remove(timer_group_t, timer_idx_t) { return ESP_OK; }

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
  printf("ESP32 multi-TU include/link test\n");

  // Same class used from this TU
  {
    ESP32_ISR_Timer t;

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
  CHECK(g_lastAlarm == 1000ULL);

  CHECK(g_lockDepth == 0);
  CHECK(g_recursiveLockDetected == 0);

  printf("%d checks, %d failure(s)\n", g_checks, g_failures);

  return (g_failures == 0) ? 0 : 1;
}
