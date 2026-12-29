// Host-side tests for src/ESP8266_ISR_Timer.h (ISR based software timers, run from the timer ISR).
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

// ---- simulated clock ----
static unsigned long g_millis = 0;

unsigned long millis()
{
  return g_millis;
}

HostSerialStub Serial;

#include "ESP8266_ISR_Timer.h"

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

// ---- callbacks used by the tests ----
static ESP8266_ISR_Timer ISR_Timer;

static int g_cbACalls     = 0;
static int g_cbBCalls     = 0;
static int g_cbCCalls     = 0;
static int g_plainCalls   = 0;
static int g_paramCalls   = 0;
static void* g_paramLast  = NULL;
static int g_rearmCalls   = 0;

static void cbA()     { g_cbACalls++; }
static void cbB()     { g_cbBCalls++; }
static void cbC()     { g_cbCCalls++; }
static void cbPlain() { g_plainCalls++; }

static void cbParam(void* p)
{
  g_paramCalls++;
  g_paramLast = p;
}

// One-shot interval style callback (void*) that re-arms itself from inside the callback
static void cbRearmParam(void* p)
{
  int* counter = (int*) p;
  (*counter)++;
  ISR_Timer.setTimeout(100, cbRearmParam, p);
}

static void cbRearmNoParam()
{
  g_rearmCalls++;
  ISR_Timer.setTimeout(100, cbRearmNoParam);
}

struct ReentrancyCtx
{
  int calls;
  int slotToDelete;
  int slotToChange;
  int slotToAdd;
  bool apiInIsrOk;
};

static ReentrancyCtx g_ctx;

static void cbReentrant(void* p)
{
  ReentrancyCtx* ctx = (ReentrancyCtx*) p;
  ctx->calls++;

  if (ctx->slotToDelete >= 0)
  {
    ISR_Timer.deleteTimer(ctx->slotToDelete);
    ctx->slotToDelete = -1;
  }

  if (ctx->slotToChange >= 0)
  {
    ctx->apiInIsrOk = ctx->apiInIsrOk && ISR_Timer.changeInterval(ctx->slotToChange, 250);
    ctx->slotToChange = -1;
  }

  if (ctx->slotToAdd >= 0)
  {
    // Reuses the slot just freed above
    ctx->apiInIsrOk = ctx->apiInIsrOk && (ISR_Timer.setInterval(1000, cbPlain) == ctx->slotToAdd);
    ctx->slotToAdd = -1;
  }

  // API calls made from the ISR callback must not re-enable interrupts
  ctx->apiInIsrOk = ctx->apiInIsrOk && (g_interruptLevel == 15);
}

int main()
{
  printf("ESP8266_ISR_Timer host tests\n");

  // ---- constructor must zero the table: run() before init() is safe ----
  {
    ESP8266_ISR_Timer localTimer;
    g_millis = 1000;
    localTimer.run();
    CHECK(localTimer.getNumTimers() == -1);
    CHECK(localTimer.getNumAvailableTimers() == MAX_NUMBER_TIMERS);
  }

  // ---- delay == 0 and NULL callback are rejected ----
  {
    ESP8266_ISR_Timer t;
    g_millis = 0;

    CHECK(t.setInterval(0, cbA) == -1);
    CHECK(t.setInterval(0, cbParam, NULL) == -1);
    CHECK(t.setTimeout(0, cbA) == -1);
    CHECK(t.setTimer(0, cbA, 3) == -1);
    CHECK(t.setInterval(100, NULL) == -1);
    CHECK(t.setTimeout(100, NULL) == -1);
    CHECK(t.setTimer(100, NULL, 2) == -1);
    CHECK(t.getNumTimers() <= 0);

    // Nothing armed: run() must not call anything nor divide by zero
    g_cbACalls = 0;
    g_millis = 500;
    t.run();
    CHECK(g_cbACalls == 0);

    int idA = t.setInterval(1000, cbA);
    CHECK(idA == 0);
    CHECK(t.changeInterval(idA, 0) == false);
    CHECK(t.getNumTimers() == 1);

    // changeInterval(idA, 0) was rejected: interval is still 1000
    g_millis = 1000;      // prev_millis was 500
    t.run();
    CHECK(g_cbACalls == 0);
    g_millis = 1500;
    t.run();
    CHECK(g_cbACalls == 1);
  }

  // ---- interval, parameter and missed-tick handling ----
  {
    ESP8266_ISR_Timer t;
    int payload = 42;

    g_millis = 100;
    g_paramCalls = 0;
    g_paramLast = NULL;

    int id = t.setInterval(250, cbParam, &payload);
    CHECK(id == 0);

    t.run();
    CHECK(g_paramCalls == 0);
    g_millis = 349;
    t.run();
    CHECK(g_paramCalls == 0);
    g_millis = 350;
    t.run();
    CHECK(g_paramCalls == 1);
    CHECK(g_paramLast == &payload);

    g_millis = 600;
    t.run();
    CHECK(g_paramCalls == 2);

    // Blocked for two periods: runs once and keeps the phase
    g_millis = 1100;
    t.run();
    CHECK(g_paramCalls == 3);
    g_millis = 1349;
    t.run();
    CHECK(g_paramCalls == 3);
    g_millis = 1350;
    t.run();
    CHECK(g_paramCalls == 4);
  }

  // ---- one-shot fires once, frees its slot and can be reused ----
  {
    ESP8266_ISR_Timer t;

    g_millis = 0;
    g_cbBCalls = 0;

    int id = t.setTimeout(100, cbB);
    CHECK(id == 0);
    CHECK(t.getNumTimers() == 1);

    g_millis = 99;
    t.run();
    CHECK(g_cbBCalls == 0);
    g_millis = 100;
    t.run();
    CHECK(g_cbBCalls == 1);
    CHECK(t.getNumTimers() == 0);
    g_millis = 200;
    t.run();
    CHECK(g_cbBCalls == 1);

    CHECK(t.setInterval(1000, cbA) == 0);
  }

  // ---- reentrancy: one-shot re-arms itself from inside its own callback ----
  {
    ISR_Timer.init();
    g_millis = 0;
    g_rearmCalls = 0;

    CHECK(ISR_Timer.setTimeout(100, cbRearmNoParam) == 0);

    for (int round = 1; round <= 4; round++)
    {
      g_millis += 100;
      ISR_Timer.run();
      CHECK(g_rearmCalls == round);
      CHECK(ISR_Timer.getNumTimers() == 1);       // slot reused, no slot leak
      CHECK(ISR_Timer.getNumTimers() == 1);
    }

    ISR_Timer.deleteTimer(0);
    CHECK(ISR_Timer.getNumTimers() == 0);

    // Same with the (void*) variant
    int counter = 0;
    g_millis = 1000;
    CHECK(ISR_Timer.setTimeout(100, cbRearmParam, &counter) == 0);

    for (int round = 1; round <= 5; round++)
    {
      g_millis += 100;
      ISR_Timer.run();
      CHECK(counter == round);
      CHECK(ISR_Timer.getNumTimers() == 1);
    }

    ISR_Timer.deleteTimer(0);
  }

  // ---- reentrancy: full table of 16 one-shots, each re-arming itself ----
  {
    ISR_Timer.init();

    int counters[16];
    for (int i = 0; i < 16; i++)
      counters[i] = 0;

    g_millis = 16000;

    for (int i = 0; i < 16; i++)
      CHECK(ISR_Timer.setTimeout(100, cbRearmParam, &counters[i]) == i);

    CHECK(ISR_Timer.getNumTimers() == 16);
    CHECK(ISR_Timer.getNumAvailableTimers() == 0);
    CHECK(ISR_Timer.setTimeout(100, cbRearmParam, &counters[0]) == -1);

    for (int round = 1; round <= 10; round++)
    {
      g_millis += 100;
      ISR_Timer.run();

      bool allOk = true;
      for (int i = 0; i < 16; i++)
      {
        if (counters[i] != round)
          allOk = false;
      }

      CHECK(allOk);
      CHECK(ISR_Timer.getNumTimers() == 16);
    }

    ISR_Timer.init();
    CHECK(ISR_Timer.getNumTimers() == 0);
  }

  // ---- enableAll()/disableAll() must also affect finite timers (setTimer) ----
  {
    ISR_Timer.init();
    g_millis = 0;
    g_cbCCalls = 0;

    int idC = ISR_Timer.setTimer(100, cbC, 4);
    CHECK(idC == 0);

    g_millis = 100;
    ISR_Timer.run();
    CHECK(g_cbCCalls == 1);

    ISR_Timer.disableAll();
    CHECK(ISR_Timer.isEnabled(idC) == false);
    g_millis = 200;
    ISR_Timer.run();
    CHECK(g_cbCCalls == 1);

    ISR_Timer.enableAll();
    CHECK(ISR_Timer.isEnabled(idC) == true);
    g_millis = 300;
    ISR_Timer.run();
    CHECK(g_cbCCalls == 2);
    g_millis = 400;
    ISR_Timer.run();
    CHECK(g_cbCCalls == 3);
    g_millis = 500;
    ISR_Timer.run();
    CHECK(g_cbCCalls == 4);

    CHECK(ISR_Timer.getNumTimers() == 0);          // deleted after the last run
    g_millis = 600;
    ISR_Timer.run();
    CHECK(g_cbCCalls == 4);
  }

  // ---- enable/disable/toggle only apply to slots with a callback ----
  {
    ESP8266_ISR_Timer t;
    g_millis = 0;

    t.enable(5);
    CHECK(t.isEnabled(5) == false);
    t.toggle(5);
    CHECK(t.isEnabled(5) == false);
    t.disable(5);
    CHECK(t.isEnabled(5) == false);

    // Out of range indexes are ignored
    t.enable(16);
    t.disable(16);
    t.toggle(16);
    t.restartTimer(16);
    t.deleteTimer(16);
    CHECK(t.changeInterval(16, 100) == false);
    CHECK(t.isEnabled(16) == false);
    CHECK(t.getNumTimers() <= 0);

    CHECK(t.setInterval(100, cbA) == 0);
    CHECK(t.isEnabled(0) == true);
    t.disable(0);
    CHECK(t.isEnabled(0) == false);
    t.toggle(0);
    CHECK(t.isEnabled(0) == true);
    t.toggle(0);
    CHECK(t.isEnabled(0) == false);
    t.enable(0);
    CHECK(t.isEnabled(0) == true);
  }

  // ---- deleteTimer() bookkeeping, slot reuse and full table ----
  {
    ESP8266_ISR_Timer t;
    g_millis = 0;

    int id0 = t.setInterval(100, cbA);
    int id1 = t.setInterval(200, cbB);
    CHECK( (id0 == 0) && (id1 == 1) );
    CHECK(t.getNumTimers() == 2);
    CHECK(t.getNumAvailableTimers() == MAX_NUMBER_TIMERS - 2);

    t.deleteTimer(0);
    CHECK(t.getNumTimers() == 1);
    t.deleteTimer(0);                 // already empty: no double decrement
    CHECK(t.getNumTimers() == 1);

    int id2 = t.setInterval(300, cbC);   // reuses the lowest free slot
    CHECK(id2 == 0);
    CHECK(t.getNumTimers() == 2);

    for (int i = 2; i < MAX_NUMBER_TIMERS; i++)
      CHECK(t.setInterval(1000, cbA) == i);

    CHECK(t.getNumTimers() == MAX_NUMBER_TIMERS);
    CHECK(t.getNumAvailableTimers() == 0);
    CHECK(t.setInterval(1000, cbA) == -1);
    CHECK(t.setTimeout(1000, cbA) == -1);

    t.deleteTimer(7);
    CHECK(t.getNumTimers() == MAX_NUMBER_TIMERS - 1);
    CHECK(t.setInterval(1000, cbA) == 7);
    CHECK(t.getNumTimers() == MAX_NUMBER_TIMERS);
  }

  // ---- reentrancy: callback deletes/changes/adds other timers, running inside the ISR ----
  {
    ISR_Timer.init();
    g_millis = 0;
    g_plainCalls = 0;

    g_ctx.calls        = 0;
    g_ctx.slotToDelete = 2;
    g_ctx.slotToChange = 3;
    g_ctx.slotToAdd    = 2;     // the slot freed by slotToDelete
    g_ctx.apiInIsrOk   = true;

    CHECK(ISR_Timer.setInterval(100, cbReentrant, &g_ctx) == 0);
    CHECK(ISR_Timer.setInterval(100, cbPlain) == 1);
    CHECK(ISR_Timer.setInterval(500, cbPlain) == 2);
    CHECK(ISR_Timer.setInterval(500, cbPlain) == 3);
    CHECK(ISR_Timer.getNumTimers() == 4);

    // Simulate the timer1 ISR: the core calls the handler with interrupts disabled
    g_millis = 100;
    g_interruptLevel = 15;
    ISR_Timer.run();
    CHECK(g_interruptLevel == 15);          // API calls from the callback must not re-enable interrupts
    CHECK(g_ctx.apiInIsrOk == true);
    g_interruptLevel = 0;                   // ISR exit (core restores the saved PS)

    CHECK(g_ctx.calls == 1);
    CHECK(g_plainCalls == 1);               // slot 1 fired in the same run
    CHECK(ISR_Timer.getNumTimers() == 4);   // slot 2 deleted, then reused by the new 1000ms timer

    // t = 200: slots 0 and 1 fire
    g_millis = 200;
    g_interruptLevel = 15;
    ISR_Timer.run();
    CHECK(g_interruptLevel == 15);
    g_interruptLevel = 0;
    CHECK(g_ctx.calls == 2);
    CHECK(g_plainCalls == 2);

    // t = 350: slot 3 fires (its interval was changed to 250 at t = 100) and slot 1 fires again
    g_millis = 350;
    g_interruptLevel = 15;
    ISR_Timer.run();
    CHECK(g_interruptLevel == 15);
    g_interruptLevel = 0;
    CHECK(g_ctx.calls == 3);
    CHECK(g_plainCalls == 4);

    // t = 1100: the timer added by the callback (slot 2, 1000ms, armed at t = 100) fires
    g_millis = 1100;
    ISR_Timer.run();
    CHECK(g_ctx.calls == 4);
    CHECK(g_plainCalls == 7);               // slots 1, 2 (new) and 3
    CHECK(ISR_Timer.getNumTimers() == 4);
  }

  // ---- interrupt state is restored after every API call ----
  {
    ISR_Timer.init();
    g_millis = 0;
    g_interruptLevel = 0;

    ISR_Timer.setInterval(1000, cbA);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.disable(0);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.enable(0);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.isEnabled(0);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.changeInterval(0, 500);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.restartTimer(0);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.enableAll();
    CHECK(g_interruptLevel == 0);
    ISR_Timer.disableAll();
    CHECK(g_interruptLevel == 0);
    ISR_Timer.toggle(0);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.getNumTimers();
    CHECK(g_interruptLevel == 0);
    ISR_Timer.deleteTimer(0);
    CHECK(g_interruptLevel == 0);
    ISR_Timer.init();
    CHECK(g_interruptLevel == 0);

    // Invalid arguments too
    ISR_Timer.setInterval(0, cbA);
    ISR_Timer.setInterval(100, NULL);
    ISR_Timer.changeInterval(20, 100);
    ISR_Timer.changeInterval(0, 0);
    ISR_Timer.deleteTimer(20);
    CHECK(g_interruptLevel == 0);
  }

  printf("%d checks, %d failure(s)\n", g_checks, g_failures);

  return (g_failures == 0) ? 0 : 1;
}
