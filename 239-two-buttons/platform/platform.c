#include "platform.h"

#include "pico/stdlib.h"

static const uint LED_PIN = 25;      // 9
static const uint BUTTON1_PIN = 15;  // 11
static const uint BUTTON2_PIN = 14;  // 11

void platform_init(void) {
  // stdio
  stdio_init_all();
  // led
  gpio_init(LED_PIN);
  gpio_set_dir(LED_PIN, GPIO_OUT);
  // button
  gpio_init(BUTTON1_PIN);
  gpio_set_dir(BUTTON1_PIN, GPIO_IN);
  gpio_pull_up(BUTTON1_PIN);
  gpio_init(BUTTON2_PIN);
  gpio_set_dir(BUTTON2_PIN, GPIO_IN);
  gpio_pull_up(BUTTON2_PIN);
}

void platform_led_set(bool on) { gpio_put(LED_PIN, on); }

bool platform_button_read(platform_button_t button) {
  return (button == PLATFORM_BUTTON_LED) ? gpio_get(BUTTON1_PIN) : gpio_get(BUTTON2_PIN);
}
