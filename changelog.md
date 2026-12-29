# ESP8266TimerInterrupt Library

[![arduino-library-badge](https://www.ardu-badge.com/badge/ESP8266TimerInterrupt.svg?)](https://www.ardu-badge.com/ESP8266TimerInterrupt)
[![GitHub release](https://img.shields.io/github/release/voxiot/ESP8266TimerInterrupt.svg)](https://github.com/voxiot/ESP8266TimerInterrupt/releases)
[![GitHub](https://img.shields.io/github/license/mashape/apistatus.svg)](https://github.com/voxiot/ESP8266TimerInterrupt/blob/master/LICENSE)
[![contributions welcome](https://img.shields.io/badge/contributions-welcome-brightgreen.svg?style=flat)](#Contributing)
[![GitHub issues](https://img.shields.io/github/issues/voxiot/ESP8266TimerInterrupt.svg)](https://github.com/voxiot/ESP8266TimerInterrupt/issues)


<a href="https://www.buymeacoffee.com/khoihprog6" title="Donate to my libraries using BuyMeACoffee"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Donate to my libraries using BuyMeACoffee" style="height: 50px !important;width: 181px !important;" ></a>
<a href="https://www.buymeacoffee.com/khoihprog6" title="Donate to my libraries using BuyMeACoffee"><img src="https://img.shields.io/badge/buy%20me%20a%20coffee-donate-orange.svg?logo=buy-me-a-coffee&logoColor=FFDD00" style="height: 20px !important;width: 200px !important;" ></a>

---
---

* [Changelog](#changelog)
  * [Releases v2.0.1](#releases-v201)
  * [Releases v2.0.0](#releases-v200)
  * [Releases v1.6.0](#releases-v160)
  * [Releases v1.5.0](#releases-v150)
  * [Releases v1.4.1](#releases-v141)
  * [Releases v1.4.0](#releases-v140)
  * [Releases v1.3.0](#releases-v130)
  * [Releases v1.2.0](#releases-v120)
  * [Releases v1.1.1](#releases-v111)
  * [Releases v1.1.0](#releases-v110)
  * [Releases v1.0.3](#releases-v103)
  * [Releases v1.0.2](#releases-v102)

---
---

## Changelog

### Releases v2.0.1

1. Fix the `Multiple Definitions` Linker Error at the root: all member functions defined out-of-line in `ESP8266_ISR_Timer-Impl.h` / `ESP32_ISR_Timer-Impl.h` are now `inline`. `ESP8266_ISR_Timer.h` / `ESP32_ISR_Timer.h` (and the `.hpp` headers) can be included in any number of `.h`, `.cpp` or `.ino` files, so the `HOWTO Fix Multiple Definitions Linker Error` workaround is no longer needed. The `multiFileProject` example was simplified accordingly
2. Add multi-translation-unit link tests to `tests/host` (`test_multi_tu*`, `test_esp32_multi_tu*`)
3. Update the `ESP8266_TIMER_INTERRUPT_VERSION` macros (still `v1.6.0`) to `v2.0.1`
4. Fork metadata: `maintainer` changed to Guilherme Roberge Daleffe, and the `url` / `repository` / `homepage` fields, badges and documentation links now point to [https://github.com/voxiot/ESP8266TimerInterrupt](https://github.com/voxiot/ESP8266TimerInterrupt). Original author Khoi Hoang is kept in `author` / `authors`, copyright and source headers (`Fork:` line added)

### Releases v2.0.0

1. Fix `ESP8266TimerInterrupt` input validation: reject a `NULL` callback, frequencies out of range (including `NaN`, `+/-Inf`, `<= 0` and values whose tick count would be `0`), `interval == 0` and intervals longer than the hardware limit. State and hardware are no longer modified when `setFrequency()` fails
2. Fix `ESP8266TimerInterrupt::detachInterrupt()` to really detach the callback (`timer1_detachInterrupt()` + clear the stored configuration). `reattachInterrupt()` / `enableTimer()` reuse the stored tick count and do nothing after `detachInterrupt()`
3. Round the tick count to the nearest tick instead of truncating it (e.g. 1 ms with `TIM_DIV256` is now 313 ticks instead of 312)
4. Fix `ESP8266_ISR_Timer` and `ESP32_ISR_Timer`
   - reject `delay == 0` in `setInterval()`, `setTimeout()`, `setTimer()` and `changeInterval()` (it caused a division by zero in `run()`)
   - make `run()` safe for reentrant callbacks: the slot of a one-shot timer is freed before its callback is invoked, so it can re-arm itself (even with all 16 slots in use), and callbacks are invoked outside the critical section
   - protect all public methods with a nesting-safe critical section. On ESP32 the non-recursive `timerMux` spinlock is no longer acquired recursively (which deadlocked on the first one-shot or when a callback called the API)
   - fix `enableAll()` / `disableAll()` so they also apply to finite timers created with `setTimer()`
   - `enable()` / `disable()` / `toggle()` no longer change empty slots; `deleteTimer()` checks and updates the state inside the critical section
   - zero-initialize the timer table in the constructor
5. Fix `ESP32TimerInterrupt`: initialize all members (an invalid `timerNo` no longer leaves the timer group/index uninitialized), validate frequency/callback/alarm limits, check the ESP-IDF return codes, remove the previous ISR callback before registering a new one, and make `detachInterrupt()` remove the callback
6. Add host-side tests in [tests/host](tests/host) (build and run with `tests/host/run_tests.ps1`) and a PlatformIO example build script in [tests/pio](tests/pio) (`tests/pio/run_examples.ps1`)
7. Examples: `multiFileProject` no longer calls `Serial.print()` from the ISR (counters are printed from `loop()`); `ISR_16_Timers_Array_OneShot` shows a one-shot timer re-arming itself from its own callback

### Releases v1.6.0

1. Add example [ISR_16_Timers_Array_OneShot](examples/ISR_16_Timers_Array_OneShot) to demo how to use `one-shot ISR-based timer`
2. Add example [multiFileProject](examples/multiFileProject) to demo for multiple-file project
3. Optimize code by using passing by `reference` instead of by `value`

### Releases v1.5.0

1. Fix `multiple-definitions` linker error. Drop `src_cpp` and `src_h` directories
2. Add feature to select among highest, medium or lowest accuracy for Timers for shortest, medium or longest time
3. Fix reattachInterrupt() bug. Check [bugfix: reattachInterrupt() pass wrong frequency value to setFrequency() #19](https://github.com/khoih-prog/ESP8266TimerInterrupt/pull/19)
4. Update examples

### Releases v1.4.1

1. Examples modified and tested with core v3.0.2
2. Add instructions in `README.md`
3. Add `changelog.md`
4. Delete Blynk-related examples

### Releases v1.4.0

1. Fix compiler errors due to conflict to some libraries.
2. Add complex examples.

### Releases v1.3.0

1. Update to match new ESP8266 core v3.0.0

### Releases v1.2.0

1. Add better debug feature.
2. Optimize code and examples to reduce RAM usage

### Releases v1.1.1

1. Add [**Change_Interval**](examples/Change_Interval) example to show how to change TimerInterval on-the-fly
2. Add Version String

### Releases v1.1.0

1. Restore cpp code besides Impl.h code to use if Multiple-Definition linker error.
2. Update examples.
3. Enhance README.

### Releases v1.0.3

1. Restructure code.
2. Fix example.
3. Enhance README.

### Releases v1.0.2

1. Basic hardware timers for ESP8266.
2. Fix compatibility issue causing compiler error while using Arduino IDEs before 1.8.10 and ESP8266 cores 2.5.2 and before
3. More hardware-initiated software-enabled timers
4. Longer time interval

