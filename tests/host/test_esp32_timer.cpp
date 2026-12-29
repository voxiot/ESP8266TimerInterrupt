// Host-side tests for src/ESP32TimerInterrupt.h (ESP32 hardware timer driver) using a stub of
// the ESP-IDF timer driver API. Build and run with tests/host/run_tests.ps1
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "Arduino.h"
#include <driver/timer.h>

// ---- simulated FreeRTOS critical section (non-recursive spinlock) ----
int g_recursiveLockDetected = 0;
int g_lockDepth             = 0;
int g_lockCalls             = 0;

void hostPortEnterCritical(portMUX_TYPE* mux)
{
  g_lockCalls++;

  if (mux->locked)
  {
    mux->recursiveEntries++;
    g_recursiveLockDetected++;   // real hardware would spin here forever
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

static unsigned long g_millis = 0;

unsigned long millis()
{
  return g_millis;
}

HostSerialStub Serial;

// ---- ESP-IDF timer driver simulation ----
static int        g_timerInitCalls         = 0;
static int        g_timerStartCalls        = 0;
static int        g_timerPauseCalls        = 0;
static int        g_intrEnableCalls        = 0;
static int        g_intrDisableCalls       = 0;
static int        g_groupIntrEnableCalls   = 0;
static int        g_groupIntrDisableCalls  = 0;
static int        g_callbackAddCalls       = 0;
static int        g_callbackRemoveCalls    = 0;
static int        g_removeWithoutCallback  = 0;
static int        g_invalidGroupCalls      = 0;
static uint64_t   g_lastAlarmValue         = 0;
static timer_isr_t g_registeredIsr         = NULL;
static void*      g_registeredArg          = NULL;
static timer_group_t g_registeredGroup     = TIMER_GROUP_MAX;
static timer_idx_t   g_registeredTimer     = TIMER_MAX;
static bool       g_initialized[2][2]      = { { false, false }, { false, false } };

static bool isValidTimer(timer_group_t group_num, timer_idx_t timer_num)
{
  if ( (group_num >= TIMER_GROUP_MAX) || (timer_num >= TIMER_MAX) )
  {
    g_invalidGroupCalls++;
    return false;
  }

  return true;
}

esp_err_t timer_init(timer_group_t group_num, timer_idx_t timer_num, const timer_config_t *config)
{
  if (!isValidTimer(group_num, timer_num) || (config == NULL))
    return ESP_ERR_INVALID_ARG;

  g_timerInitCalls++;
  g_initialized[group_num][timer_num] = true;
  return ESP_OK;
}

esp_err_t timer_set_counter_value(timer_group_t group_num, timer_idx_t timer_num, uint64_t load_value)
{
  (void) load_value;

  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num])
    return ESP_ERR_INVALID_ARG;

  return ESP_OK;
}

esp_err_t timer_set_alarm_value(timer_group_t group_num, timer_idx_t timer_num, uint64_t alarm_value)
{
  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num])
    return ESP_ERR_INVALID_ARG;

  g_lastAlarmValue = alarm_value;
  return ESP_OK;
}

esp_err_t timer_enable_intr(timer_group_t group_num, timer_idx_t timer_num)
{
  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num])
    return ESP_ERR_INVALID_ARG;

  g_intrEnableCalls++;
  return ESP_OK;
}

esp_err_t timer_disable_intr(timer_group_t group_num, timer_idx_t timer_num)
{
  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num])
    return ESP_ERR_INVALID_ARG;

  g_intrDisableCalls++;
  return ESP_OK;
}

esp_err_t timer_group_intr_enable(timer_group_t group_num, timer_intr_t intr_mask)
{
  (void) intr_mask;

  if (group_num >= TIMER_GROUP_MAX)
  {
    g_invalidGroupCalls++;
    return ESP_ERR_INVALID_ARG;
  }

  g_groupIntrEnableCalls++;
  return ESP_OK;
}

esp_err_t timer_group_intr_disable(timer_group_t group_num, timer_intr_t intr_mask)
{
  (void) intr_mask;

  if (group_num >= TIMER_GROUP_MAX)
  {
    g_invalidGroupCalls++;
    return ESP_ERR_INVALID_ARG;
  }

  g_groupIntrDisableCalls++;
  return ESP_OK;
}

esp_err_t timer_start(timer_group_t group_num, timer_idx_t timer_num)
{
  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num])
    return ESP_ERR_INVALID_ARG;

  g_timerStartCalls++;
  return ESP_OK;
}

esp_err_t timer_pause(timer_group_t group_num, timer_idx_t timer_num)
{
  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num])
    return ESP_ERR_INVALID_ARG;

  g_timerPauseCalls++;
  return ESP_OK;
}

esp_err_t timer_isr_callback_add(timer_group_t group_num, timer_idx_t timer_num, timer_isr_t isr_handler,
                                 void *args, int intr_alloc_flags)
{
  (void) intr_alloc_flags;

  if (!isValidTimer(group_num, timer_num) || !g_initialized[group_num][timer_num] || (isr_handler == NULL))
    return ESP_ERR_INVALID_ARG;

  g_callbackAddCalls++;

  // Real timer_isr_register() fails (and timer_isr_callback_add() hides it) if an ISR is already allocated
  if (g_registeredIsr != NULL)
    return ESP_ERR_INVALID_STATE;

  g_registeredIsr   = isr_handler;
  g_registeredArg   = args;
  g_registeredGroup = group_num;
  g_registeredTimer = timer_num;
  return ESP_OK;
}

esp_err_t timer_isr_callback_remove(timer_group_t group_num, timer_idx_t timer_num)
{
  if (!isValidTimer(group_num, timer_num))
    return ESP_ERR_INVALID_ARG;

  g_callbackRemoveCalls++;

  if (g_registeredIsr == NULL)
  {
    g_removeWithoutCallback++;
    return ESP_ERR_INVALID_STATE;
  }

  g_registeredIsr = NULL;
  g_registeredArg = NULL;
  return ESP_OK;
}

#include "ESP32TimerInterrupt.h"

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

static bool cbTimer(void* arg)
{
  (void) arg;
  return false;
}

static bool cbOther(void* arg)
{
  (void) arg;
  return false;
}

static void resetDriver()
{
  g_timerInitCalls        = 0;
  g_timerStartCalls       = 0;
  g_timerPauseCalls       = 0;
  g_intrEnableCalls       = 0;
  g_intrDisableCalls      = 0;
  g_groupIntrEnableCalls  = 0;
  g_groupIntrDisableCalls = 0;
  g_callbackAddCalls      = 0;
  g_callbackRemoveCalls   = 0;
  g_removeWithoutCallback = 0;
  g_invalidGroupCalls     = 0;
  g_lastAlarmValue        = 0;
  g_registeredIsr         = NULL;
  g_registeredArg         = NULL;

  for (int g = 0; g < 2; g++)
    for (int t = 0; t < 2; t++)
      g_initialized[g][t] = false;
}

int main()
{
  printf("ESP32TimerInterrupt host tests (TIMER_SCALE = %lu ticks/s)\n", (unsigned long) TIMER_SCALE);

  // ---- timer index/group mapping ----
  {
    ESP32TimerInterrupt t0(0);
    ESP32TimerInterrupt t1(1);
    ESP32TimerInterrupt t2(2);
    ESP32TimerInterrupt t3(3);

    CHECK(t0.getTimer() == 0);
    CHECK(t0.getTimerGroup() == 0);
    CHECK(t1.getTimer() == 1);
    CHECK(t1.getTimerGroup() == 0);
    CHECK(t2.getTimer() == 0);
    CHECK(t2.getTimerGroup() == 1);
    CHECK(t3.getTimer() == 1);
    CHECK(t3.getTimerGroup() == 1);
  }

  // ---- invalid timerNo: every member is initialized and no driver call is made ----
  resetDriver();
  {
    ESP32TimerInterrupt bad(MAX_ESP32_NUM_TIMERS);

    CHECK(bad.getTimer() == 0);
    CHECK(bad.getTimerGroup() == 0);

    CHECK(bad.setFrequency(10.0f, cbTimer) == false);
    CHECK(bad.setInterval(1000, cbTimer) == false);
    CHECK(bad.attachInterruptInterval(1000, cbTimer) == false);

    bad.enableTimer();
    bad.disableTimer();
    bad.reattachInterrupt();
    bad.detachInterrupt();
    bad.stopTimer();
    bad.restartTimer();

    CHECK(g_lockCalls == 0);
    CHECK(g_timerInitCalls == 0);
    CHECK(g_timerStartCalls == 0);
    CHECK(g_timerPauseCalls == 0);
    CHECK(g_groupIntrEnableCalls == 0);
    CHECK(g_groupIntrDisableCalls == 0);
    CHECK(g_invalidGroupCalls == 0);
    CHECK(g_callbackRemoveCalls == 0);
  }

  // ---- invalid parameters are rejected without touching the hardware ----
  resetDriver();
  {
    ESP32TimerInterrupt t(0);

    CHECK(t.setFrequency(0.0f, cbTimer) == false);
    CHECK(t.setFrequency(-1.0f, cbTimer) == false);
    CHECK(t.setFrequency(NAN, cbTimer) == false);
    CHECK(t.setFrequency(INFINITY, cbTimer) == false);
    CHECK(t.setFrequency(-INFINITY, cbTimer) == false);
    CHECK(t.setFrequency((float) TIMER_SCALE + 0.5f, cbTimer) == false);   // alarm < 1 tick
    CHECK(t.setFrequency(2.0f * TIMER_SCALE, cbTimer) == false);
    CHECK(t.setFrequency(1e-12f, cbTimer) == false);                       // alarm >> 2^53 - 1
    CHECK(t.setInterval(0, cbTimer) == false);
    CHECK(t.attachInterruptInterval(0, cbTimer) == false);
    CHECK(t.setFrequency(10.0f, NULL) == false);
    CHECK(t.setInterval(1000, NULL) == false);

    CHECK(g_timerInitCalls == 0);
    CHECK(g_timerStartCalls == 0);
    CHECK(g_callbackAddCalls == 0);
    CHECK(g_lastAlarmValue == 0);

    t.enableTimer();
    t.reattachInterrupt();
    CHECK(g_groupIntrEnableCalls == 0);
  }

  // ---- valid configuration: alarm value, rounding and registration ----
  resetDriver();
  {
    ESP32TimerInterrupt t(1);

    CHECK(t.setFrequency(1.0f, cbTimer) == true);
    CHECK(g_timerInitCalls == 1);
    CHECK(g_lastAlarmValue == 1000000ULL);
    CHECK(g_callbackAddCalls == 1);
    CHECK(g_timerStartCalls == 1);
    CHECK(g_registeredIsr == cbTimer);
    CHECK(g_registeredArg == (void*) (uint32_t) 1);
    CHECK(g_registeredGroup == TIMER_GROUP_0);
    CHECK(g_registeredTimer == TIMER_1);
    CHECK(g_invalidGroupCalls == 0);

    // Rounding: 3 Hz -> 333333.33 ticks -> 333333
    CHECK(t.setFrequency(3.0f, cbOther) == true);
    CHECK(g_lastAlarmValue == 333333ULL);
    CHECK(g_registeredIsr == cbOther);

    CHECK(t.setInterval(1000, cbTimer) == true);
    CHECK(g_lastAlarmValue == 1000ULL);
    CHECK(g_registeredIsr == cbTimer);

    // Fastest valid frequency: 1 tick = 1 us
    CHECK(t.setFrequency((float) TIMER_SCALE, cbTimer) == true);
    CHECK(g_lastAlarmValue == 1ULL);

    // Very low but valid frequency (1 nHz -> 1e15 ticks, still below 2^53 - 1)
    CHECK(t.setFrequency(1e-9f, cbTimer) == true);
    CHECK(g_lastAlarmValue == (uint64_t) ( (double) TIMER_SCALE / (double) 1e-9f + 0.5 ));

    CHECK(g_removeWithoutCallback == 0);
  }

  // ---- reconfiguring while attached replaces the handler (remove before add) ----
  resetDriver();
  {
    ESP32TimerInterrupt t(2);

    CHECK(t.setFrequency(1000.0f, cbTimer) == true);
    CHECK(g_callbackAddCalls == 1);
    CHECK(g_callbackRemoveCalls == 0);
    CHECK(g_registeredIsr == cbTimer);

    CHECK(t.setFrequency(2000.0f, cbOther) == true);
    CHECK(g_callbackAddCalls == 2);
    CHECK(g_callbackRemoveCalls == 1);
    CHECK(g_registeredIsr == cbOther);
    CHECK(g_lastAlarmValue == 500ULL);
    CHECK(g_removeWithoutCallback == 0);
    CHECK(g_invalidGroupCalls == 0);
  }

  // ---- detachInterrupt() removes the handler; enable/reattach do nothing after detach ----
  resetDriver();
  {
    ESP32TimerInterrupt t(3);

    CHECK(t.setInterval(1000, cbTimer) == true);
    CHECK(g_registeredIsr == cbTimer);

    t.disableTimer();
    CHECK(g_groupIntrDisableCalls == 1);
    t.enableTimer();
    CHECK(g_groupIntrEnableCalls == 1);
    t.reattachInterrupt();
    CHECK(g_groupIntrEnableCalls == 2);

    t.stopTimer();
    CHECK(g_timerPauseCalls == 1);
    t.restartTimer();
    CHECK(g_timerStartCalls == 2);

    t.detachInterrupt();
    CHECK(g_groupIntrDisableCalls == 2);
    CHECK(g_callbackRemoveCalls == 1);
    CHECK(g_registeredIsr == NULL);

    // After detachInterrupt(), enabling does nothing
    t.enableTimer();
    t.reattachInterrupt();
    CHECK(g_groupIntrEnableCalls == 2);

    // A new attach works after detachInterrupt() (no remove call needed)
    CHECK(t.setFrequency(500.0f, cbOther) == true);
    CHECK(g_callbackRemoveCalls == 1);
    CHECK(g_callbackAddCalls == 2);
    CHECK(g_registeredIsr == cbOther);
    CHECK(g_lastAlarmValue == 2000ULL);

    CHECK(g_removeWithoutCallback == 0);
    CHECK(g_invalidGroupCalls == 0);
    CHECK(g_lockDepth == 0);
    CHECK(g_recursiveLockDetected == 0);
  }

  printf("%d checks, %d failure(s)\n", g_checks, g_failures);

  return (g_failures == 0) ? 0 : 1;
}
