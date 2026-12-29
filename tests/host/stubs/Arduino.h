// Minimal host-side Arduino stub, only used by the tests in tests/host to compile the
// library logic without the ESP8266 toolchain. It emulates the parts of the ESP8266 core
// that the library touches (interrupt state via xt_rsil/xt_wsr_ps, millis(), Serial and Timer1).
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#ifndef ARDUINO
  #define ARDUINO 10819
#endif

#ifndef IRAM_ATTR
  #define IRAM_ATTR
#endif

#ifndef F
  #define F(s) (s)
#endif

// ---- Simulated interrupt state ----
// Same semantics as the ESP8266 core macros in core_esp8266_features.h: xt_rsil(level) returns
// the previous state and sets the new level (0 = enabled, 15 = all interrupts disabled);
// xt_wsr_ps(state) restores a previously saved state.
extern int g_interruptLevel;
extern int g_xtRsilCalls;

uint32_t host_xt_rsil(int level);
void     host_xt_wsr_ps(uint32_t state);

#define xt_rsil(level)    host_xt_rsil(level)
#define xt_wsr_ps(state)  host_xt_wsr_ps(state)
#define noInterrupts()    host_xt_rsil(15)
#define interrupts()      host_xt_rsil(0)

// Time base, provided by each test
unsigned long millis();

// Serial stub: accepts anything and does nothing
class HostSerialStub
{
  public:
    template <typename T> void print(const T&) {}
    template <typename T> void println(const T&) {}
    void println() {}
};

extern HostSerialStub Serial;

// ---- Timer1 hardware simulation (ESP8266 core API) ----
enum
{
  TIM_DIV1   = 0,
  TIM_DIV16  = 1,
  TIM_DIV256 = 3
};

#define TIM_EDGE    0
#define TIM_LEVEL   1
#define TIM_SINGLE  0
#define TIM_LOOP    1

bool timer1_attachInterrupt(void (*userFunc)(void));
void timer1_detachInterrupt();
void timer1_enable(uint8_t divider, uint8_t int_type, uint8_t reload);
void timer1_disable();
void timer1_write(uint32_t ticks);
