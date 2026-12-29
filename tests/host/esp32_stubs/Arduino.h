// Minimal host-side Arduino / FreeRTOS stub, only used by the ESP32 tests in tests/host
// to compile the ISR timer logic without the ESP32 toolchain.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#ifndef ARDUINO
  #define ARDUINO 10819
#endif

// The ESP32 headers use GCC function attributes; ignore them when compiling with MSVC
#if defined(_MSC_VER) && !defined(__attribute__)
  #define __attribute__(x)
#endif

#ifndef IRAM_ATTR
  #define IRAM_ATTR
#endif

#ifndef F
  #define F(s) (s)
#endif

typedef int esp_err_t;
#define ESP_OK                   0
#define ESP_FAIL                 -1
#define ESP_ERR_INVALID_ARG      0x102
#define ESP_ERR_INVALID_STATE    0x103

// ---- FreeRTOS critical section simulation ----
// The real portMUX spinlock is NOT recursive: acquiring it twice on the same core deadlocks.
// The host implementation records that situation instead of hanging, so tests can detect it.
typedef struct
{
  int locked;
  int recursiveEntries;
} portMUX_TYPE;

#define portMUX_INITIALIZER_UNLOCKED { 0, 0 }

extern int g_recursiveLockDetected;
extern int g_lockDepth;
extern int g_lockCalls;

void hostPortEnterCritical(portMUX_TYPE* mux);
void hostPortExitCritical(portMUX_TYPE* mux);

// Same convention as the ESP-IDF macros: the argument is a pointer to a portMUX_TYPE
#define portENTER_CRITICAL_SAFE(mux)   hostPortEnterCritical(mux)
#define portEXIT_CRITICAL_SAFE(mux)    hostPortExitCritical(mux)
#define portENTER_CRITICAL(mux)        hostPortEnterCritical(mux)
#define portEXIT_CRITICAL(mux)         hostPortExitCritical(mux)
#define portENTER_CRITICAL_ISR(mux)    hostPortEnterCritical(mux)
#define portEXIT_CRITICAL_ISR(mux)     hostPortExitCritical(mux)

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
