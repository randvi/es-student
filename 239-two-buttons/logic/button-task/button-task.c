#include "button-task.h"

#include "systime/systime.h"

typedef enum {
  BUTTON_STATE_RELEASED,
  BUTTON_STATE_PRESS,
  BUTTON_STATE_PRESSED,
  BUTTON_STATE_RELEASE,
} button_state_t;

const unsigned int DEBOUNCE_US = 20000;

static button_state_t button_state[PLATFORM_BUTTON_COUNT];
static uint32_t presses[PLATFORM_BUTTON_COUNT] = {0, 0};
static uint64_t last_button_action_us[PLATFORM_BUTTON_COUNT];
static button_task_callback_t button_task_on_press[PLATFORM_BUTTON_COUNT];

void button_task_init(platform_button_t button,
                      button_task_callback_t on_press) {
  button_task_on_press[button] = on_press;
  button_state[button] = BUTTON_STATE_RELEASED;
}

static bool period_elapsed(uint64_t* last_us) {
  uint64_t now_us = systime_us();

  if (now_us - *last_us < DEBOUNCE_US) {
    return false;
  }

  return true;
}

void button_task_handle(void) {
  // читаем уровень: нажатая кнопка замыкает вывод на землю и даёт ноль
  // читаем часы
  bool state;
  uint64_t now_us = systime_us();
  
  for(int btn = 0; btn < PLATFORM_BUTTON_COUNT; btn++) {
    state = platform_button_read(btn);
  switch (button_state[btn]) {
    // переходы по таблице; при переходе в «нажата»
    // увеличиваем счётчик и вызываем led_task_next_state()
    case BUTTON_STATE_RELEASED:
      if (!state) {
        last_button_action_us[btn] = now_us;
        button_state[btn] = BUTTON_STATE_PRESS;
      }
      break;
    case BUTTON_STATE_PRESS:
      if (state) {
        button_state[btn] = BUTTON_STATE_RELEASED;
      } else {
        if (period_elapsed(&last_button_action_us[btn])) {
          button_state[btn] = BUTTON_STATE_PRESSED;
          presses[btn]++;
          button_task_on_press[btn]();
        }
      }
      break;
    case BUTTON_STATE_PRESSED:
      if (state) {
        last_button_action_us[btn] = now_us;
        button_state[btn] = BUTTON_STATE_RELEASE;
      }
      break;

    case BUTTON_STATE_RELEASE:
      if (!state) {
        button_state[btn] = BUTTON_STATE_PRESSED;
      } else {
        if (period_elapsed(&last_button_action_us[btn])) {
          button_state[btn] = BUTTON_STATE_RELEASED;
        }
      }
      break;
  } // switch
} // for
}

uint32_t button_task_get_press_count(platform_button_t button) {
  return presses[button];
}

bool button_task_is_pressed(platform_button_t button) {
  return (button_state[button] == BUTTON_STATE_PRESSED ||
          button_state[button] == BUTTON_STATE_RELEASE);
}
