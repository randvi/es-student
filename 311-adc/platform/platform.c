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