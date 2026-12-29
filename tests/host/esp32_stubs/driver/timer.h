// Minimal host-side stub of the ESP-IDF driver/timer.h API used by ESP32TimerInterrupt.hpp
#pragma once

#include "Arduino.h"

#ifndef TIMER_BASE_CLK
  #define TIMER_BASE_CLK    ( 80000000UL )
#endif

typedef enum
{
  TIMER_GROUP_0 = 0,
  TIMER_GROUP_1 = 1,
  TIMER_GROUP_MAX,
} timer_group_t;

typedef enum
{
  TIMER_0 = 0,
  TIMER_1 = 1,
  TIMER_MAX,
} timer_idx_t;

typedef enum
{
  TIMER_COUNT_DOWN = 0,
  TIMER_COUNT_UP = 1,
  TIMER_COUNT_MAX
} timer_count_dir_t;

typedef enum
{
  TIMER_PAUSE = 0,
  TIMER_START = 1,
} timer_start_t;

typedef enum
{
  TIMER_ALARM_DIS = 0,
  TIMER_ALARM_EN = 1,
  TIMER_ALARM_MAX
} timer_alarm_t;

typedef enum
{
  TIMER_INTR_LEVEL = 0,
  TIMER_INTR_MAX
} timer_intr_mode_t;

typedef enum
{
  TIMER_AUTORELOAD_DIS = 0,
  TIMER_AUTORELOAD_EN = 1,
  TIMER_AUTORELOAD_MAX,
} timer_autoreload_t;

typedef struct
{
  timer_alarm_t       alarm_en;
  timer_start_t       counter_en;
  timer_intr_mode_t   intr_type;
  timer_count_dir_t   counter_dir;
  timer_autoreload_t  auto_reload;
  uint32_t            divider;
} timer_config_t;

typedef uint32_t timer_intr_t;
#define TIMER_INTR_T0     ( 1U << 0 )
#define TIMER_INTR_T1     ( 1U << 1 )

typedef bool (*timer_isr_t)(void *);

esp_err_t timer_init(timer_group_t group_num, timer_idx_t timer_num, const timer_config_t *config);
esp_err_t timer_set_counter_value(timer_group_t group_num, timer_idx_t timer_num, uint64_t load_value);
esp_err_t timer_set_alarm_value(timer_group_t group_num, timer_idx_t timer_num, uint64_t alarm_value);
esp_err_t timer_enable_intr(timer_group_t group_num, timer_idx_t timer_num);
esp_err_t timer_disable_intr(timer_group_t group_num, timer_idx_t timer_num);
esp_err_t timer_group_intr_enable(timer_group_t group_num, timer_intr_t intr_mask);
esp_err_t timer_group_intr_disable(timer_group_t group_num, timer_intr_t intr_mask);
esp_err_t timer_start(timer_group_t group_num, timer_idx_t timer_num);
esp_err_t timer_pause(timer_group_t group_num, timer_idx_t timer_num);
esp_err_t timer_isr_callback_add(timer_group_t group_num, timer_idx_t timer_num, timer_isr_t isr_handler,
                                 void *args, int intr_alloc_flags);
esp_err_t timer_isr_callback_remove(timer_group_t group_num, timer_idx_t timer_num);
