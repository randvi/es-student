#pragma once

#include <stdbool.h>

#define PLATFORM_BUTTON_COUNT 2

typedef enum platform_button_t {
  PLATFORM_BUTTON_LED,
  PLATFORM_BUTTON_PERIOD
} platform_button_t;

// запускает стандартный ввод-вывод и настраивает выводы
void platform_init(void);

void platform_led_set(bool on);

// нажата ли кнопка сейчас, без подавления дребезга
bool platform_button_read(platform_button_t button);

