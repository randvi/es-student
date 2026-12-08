#include "platform.h"

#include "hardware/adc.h"
#include "pico/stdlib.h"

static const uint LED_PIN = 25;     // 9
static const uint BUTTON_PIN = 15;  // 11

// вход АЦП: вывод GP26, канал 0
#define ADC_PIN 26
#define ADC_CHANNEL 0

#define ADC_VREF_V 3.3f
#define ADC_LEVELS 4096

// встроенный датчик температуры — канал 4
#define ADC_TEMP_CHANNEL 4

// вывод, через резистор заряжающий конденсатор RC-цепи
#define CHARGE_PIN 22

// кто сейчас работает с АЦП; меняют и функции, и обработчики прерываний
typedef enum {
  ADC_FREE,
  ADC_CAPTURE,
} adc_user_t;

static repeating_timer_t blink_timer;
static bool blink_running;
static volatile bool blink_on;
static volatile uint32_t blink_toggles;

static volatile adc_user_t adc_user;

static repeating_timer_t capture_timer;
static uint16_t capture_samples[PLATFORM_CAPTURE_MAX];
static uint32_t capture_times[PLATFORM_CAPTURE_MAX];
static uint32_t capture_count;
static uint32_t capture_period_us;
static volatile uint32_t capture_index;
static volatile uint32_t capture_handler_us;

void platform_init(void) {
  // stdio
  stdio_init_all();
  // led
  gpio_init(LED_PIN);
  gpio_set_dir(LED_PIN, GPIO_OUT);
  // button
  gpio_init(BUTTON_PIN);
  gpio_set_dir(BUTTON_PIN, GPIO_IN);
  gpio_pull_up(BUTTON_PIN);

  // charge pin
  gpio_init(CHARGE_PIN);
  gpio_set_dir(CHARGE_PIN, GPIO_OUT);
  platform_charge_set(CHARGE_OFF);

  // adc
  adc_init();
  adc_set_temp_sensor_enabled(true);
  adc_gpio_init(ADC_PIN);
}

void platform_led_set(bool on) { gpio_put(LED_PIN, on); }

bool platform_button_read(void) { return gpio_get(BUTTON_PIN); }

float platform_voltage_read(void) {
  adc_select_input(ADC_CHANNEL);
  return adc_read() * ADC_VREF_V / ADC_LEVELS;
}

// температура кристалла по встроенному датчику, градусы Цельсия
float platform_temp_read(void) {
  adc_select_input(ADC_TEMP_CHANNEL);
  float temp_volt = adc_read() * ADC_VREF_V / ADC_LEVELS;
  return 27 - (temp_volt - 0.706) / 0.001721;
}

void platform_charge_set(bool on) { gpio_put(CHARGE_PIN, on); }

// обработчик будильника индикатора
static bool on_blink(repeating_timer_t* timer) {
  blink_on = !blink_on;
  gpio_put(LED_PIN, blink_on);
  blink_toggles++;

  // true — вызвать снова через тот же период
  return true;
}

bool platform_blink_start(uint32_t period_ms) {
  if (period_ms < 10 || period_ms > 60000) {
    return false;
  }

  platform_blink_stop();
  blink_toggles = 0;

  // минус перед периодом — отсчитывать от начала прошлого вызова
  blink_running =
      add_repeating_timer_ms(-(int32_t)period_ms, on_blink, NULL, &blink_timer);
  return blink_running;
}

uint32_t platform_blink_stop(void) {
  if (blink_running) {
    cancel_repeating_timer(&blink_timer);
    blink_running = false;
  }

  blink_on = false;
  gpio_put(LED_PIN, 0);
  return blink_toggles;
}

// обработчик будильника захвата: время и отсчёт, затем время своей работы
static bool on_capture(repeating_timer_t* timer) {
  uint32_t start_us = time_us_32();
  capture_times[capture_index] = start_us;
  capture_samples[capture_index] = adc_read();
  capture_index++;
  capture_handler_us += time_us_32() - start_us;

  if (capture_index < capture_count) {
    return true;
  }

  // захват окончен: АЦП свободен, будильник снимается
  adc_user = ADC_FREE;
  return false;
}

bool platform_capture_start(uint32_t count, uint32_t period_us) {
  if (adc_user != ADC_FREE || count == 0 || count > PLATFORM_CAPTURE_MAX ||
      period_us == 0) {
    return false;
  }

  adc_select_input(ADC_CHANNEL);
  capture_count = count;
  capture_period_us = period_us;
  capture_index = 0;
  capture_handler_us = 0;
  adc_user = ADC_CAPTURE;

  if (!add_repeating_timer_us(-(int64_t)period_us, on_capture, NULL,
                              &capture_timer)) {
    adc_user = ADC_FREE;
    return false;
  }
  return true;
}

bool platform_adc_busy(void) { return adc_user == ADC_CAPTURE; }

bool platform_capture_done(void) {
  return (capture_count != 0) && (adc_user == ADC_FREE);
}

void platform_capture_get(platform_capture_t* capture) {
  capture->samples = capture_samples;
  capture->count = capture_count;
  capture->period_us = capture_period_us;
  if (capture_count != 1) {
    uint32_t min_us = capture_times[1] -  capture_times[0];
    uint32_t max_us = capture_times[1] -  capture_times[0];
    
    for (uint32_t i = 1; i + 1 < capture_count; i++) {
      uint32_t dif = capture_times[i+1] - capture_times[i];
      if(dif < min_us) {
        min_us = dif;
      }
      if(dif > max_us) {
        max_us = dif;
      }
    }
    capture->min_interval_us = min_us;
    capture->max_interval_us = max_us;
    capture->handler_percent =
        (float)capture_handler_us /
        (capture_times[capture_count - 1] - capture_times[0]) * 100;
  } else {
    capture->min_interval_us = 0;
    capture->max_interval_us = 0;
    capture->handler_percent = 0;
  }
}