#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include "api-commands.h"
#include "api.h"
#include "button-task/button-task.h"
#include "device/device.h"
#include "firmware.h"
#include "led-task/led-task.h"
#include "pi-task/pi-task.h"
#include "platform/platform.h"
#include "profiling/profiling.h"
#include "systime/systime.h"
#include "block-task/block-task.h"

// прикидка: за член ряда 4 операции с double, 175 + 110 + 190 + 110 = 585
// тактов; 1 000 000 членов по 585 тактов при 125 МГц — около 4,7 с
static const uint32_t CALC_PI_TERMS = 1000000;
// период телеметрии по умолчанию
#define TELEMETRY_DEFAULT_PERIOD_MS 100

static bool parse_u32(const char* text, uint32_t* value) {
  // strtoul приняла бы и знак: из "-1" получилось бы 4294967295
  if (!isdigit((unsigned char)text[0])) {
    return false;
  }

  char* end;
  errno = 0;
  unsigned long number = strtoul(text, &end, 10);

  // после числа остались символы или число не поместилось
  if (*end != '\0' || errno == ERANGE || number > UINT32_MAX) {
    return false;
  }

  *value = (uint32_t)number;
  return true;
}

static void cmd_pi_start(const command_t* command) {
  uint32_t terms = CALC_PI_TERMS;

  if (command->argc != 0 &&
      (command->argc > 1 || !parse_u32(command->argv[0], &terms))) {
    printf("error: usage pi_start [<terms>]\n");
    return;
  }

  if (terms == 0) {
    printf("error: terms must be greater than 0\n");
    return;
  }

  if (pi_task_start(terms)) {
    printf("pi: started, %lu terms\n", terms);
  } else {
    printf("error: pi is busy\n");
  }
}

static void cmd_pi(const command_t* command) {
  if (!pi_task_is_started()) {
    printf("pi: not started\n");
    return;
  }
  double pi_res;
  uint64_t pi_spend_us;
  if (pi_task_get_result(&pi_res, &pi_spend_us)) {
    printf("pi: %.9f in %llu ms\n", pi_res, pi_spend_us / 1000);
  } else {
    printf("pi: running\n");
  }
}

static void cmd_info(const command_t* command) {
  // печатаем паспорт устройства
  device_info_t device_card;
  device_get_info(&device_card);

  printf("name: %s\n", FIRMWARE_NAME);
  printf("version: %s\n", FIRMWARE_VERSION);
  printf("project: %s\n", FIRMWARE_PROJECT);
  printf("repo: %s\n", FIRMWARE_REPO);
  printf("board: %s\n", device_card.board);
  printf("serial: %s\n", device_card.board_id);
  printf("chip: manufacturer 0x%03lx, part 0x%04lx, revision %u\n",
         device_card.manufacturer, device_card.part, device_card.revision);
  printf("pico-sdk: %s\n", device_card.pico_sdk);
}

static void cmd_uptime(const command_t* command) {
  printf("uptime: %llu ms\n", systime_ms());
}

static void print_led_state(void) {
  led_state_t led_state = led_task_get_state();
  printf("led: %s, period %lu ms\n",
         (led_state == LED_STATE_ON)
             ? "on"
             : ((led_state == LED_STATE_OFF) ? "off" : "blink"),
         led_task_get_period_ms());
}

static void cmd_led_enable(const command_t* command) {
  led_task_set_state(LED_STATE_ON);
  print_led_state();
}

static void cmd_led_disable(const command_t* command) {
  led_task_set_state(LED_STATE_OFF);
  print_led_state();
}

static void cmd_led_blink(const command_t* command) {
  led_task_set_state(LED_STATE_BLINK);
  print_led_state();
}

static void cmd_led_period(const command_t* command) {
  uint32_t period_ms;

  // parsing
  if (command->argc != 1 || !parse_u32(command->argv[0], &period_ms)) {
    printf("error: usage led_period <period_ms>\n");
    return;
  }

  if (!led_task_set_period_ms(period_ms)) {
    printf("error: period_ms must be greater than 0\n");
    return;
  }
  // ответ: состояние и период светодиода
  print_led_state();
}

static void cmd_button(const command_t* command) {
  printf("button: %s, presses %lu\n",
         button_task_is_pressed() ? "pressed" : "released",
         button_task_get_press_count());
}

static void cmd_profiling(const command_t* command) {
  if (PROFILING_ENABLED == 0) {
    printf("profiling is disabled in this build\n");
    return;
  }
  profiling_result_t result;
  for (uint32_t i = 0; i < profiling_stopwatch_count; i++) {
    if (profiling_get(i, &result)) {
      printf("%-12s count %-12lu mean %.2f us  max %lu us \n", result.name,
             result.count, result.avg_us, result.max_us);
    }
  }
}

static void cmd_profiling_reset(const command_t* command) {
  profiling_reset();
  printf("profiling reset\n");
}

static void cmd_get_voltage(const command_t* command) {
  if (platform_adc_busy()) {
    printf("error: adc busy\n");
    return;
  }
  printf("voltage: %.3f V\n", platform_voltage_read());
}

// температура у platform, ответ temp: <температура> C
static void cmd_get_temp(const command_t* command) {
  if (platform_adc_busy()) {
    printf("error: adc busy\n");
    return;
  }
  printf("temp: %.1f C\n", platform_temp_read());
}

// api_print_telemetry(): строка tm: <время> <напряжение %.3f> <температура
// %.1f>
void api_print_telemetry(const telemetry_record_t* record) {
  printf("tm: %llu %.3f %.1f\n", record->time_us, record->voltage_v,
         record->temp_c);
}

// cmd_tm_start(): аргументов больше одного или аргумент не число — error: usage
// период не принят задачей — error: period_ms must be at least 10
// иначе ответ telemetry: started, period <период> ms
static void cmd_tm_start(const command_t* command) {
  uint32_t period_ms = 100;

  if (platform_adc_busy()) {
    printf("error: adc busy\n");
    return;
  }
  // parsing
  if (command->argc != 0 &&
      (command->argc > 1 || !parse_u32(command->argv[0], &period_ms))) {
    printf("error: usage tm_start [<period_ms>]\n");
    return;
  }

  if (!telemetry_task_start(period_ms)) {
    printf("error: period_ms must be at least 10\n");
    return;
  }

  printf("telemetry: started, period %lu ms\n", telemetry_task_get_period_ms());
}

// cmd_tm_stop(): остановить задачу, ответ telemetry: stopped
static void cmd_tm_stop(const command_t* command) {
  telemetry_task_stop();
  printf("telemetry: stopped\n");
}

// cmd_charge_on(): включить заряд, ответ charge: on
static void cmd_charge_on(const command_t* command) {
  platform_charge_set(CHARGE_ON);
  printf("charge: on\n");
}

// cmd_charge_off(): выключить заряд, ответ charge: off
static void cmd_charge_off(const command_t* command) {
  platform_charge_set(CHARGE_OFF);
  printf("charge: off\n");
}

// cmd_timer_blink_start(): аргумент не один или не число — error: usage
// platform не принял период — error: period_ms must be 10..60000
// задачу светодиода — в состояние «выключен»
// ответ timer_blink: started, period <период> ms
static void cmd_timer_blink_start(const command_t* command) {
  uint32_t period_ms;

  // parsing
  if (command->argc != 1 || !parse_u32(command->argv[0], &period_ms)) {
    printf("error: usage timer_blink_start <period_ms>\n");
    return;
  }

  if (!platform_blink_start(period_ms)) {
    printf("error: period_ms must be 10..60000\n");
    return;
  }
  led_task_set_state(LED_STATE_OFF);
  printf("timer_blink: started, period %lu ms\n", period_ms);
}

// cmd_timer_blink_stop(): ответ timer_blink: stopped, <число> toggles
static void cmd_timer_blink_stop(const command_t* command) {
  printf("timer_blink: stopped, %lu toggles\n", platform_blink_stop());
}

//
static void cmd_cap_start(const command_t* command) {
  uint32_t count = 0;
  uint32_t period_us = 0;

  if ((command->argc != 2 || !parse_u32(command->argv[0], &count) ||
       !parse_u32(command->argv[1], &period_us))) {
    printf("error: usage cap_start <N> <period_us>\n");
    return;
  }

  if (count == 0 || count > PLATFORM_CAPTURE_MAX || period_us < 10) {
    printf("error: N must be 1..2000, period_us at least 10\n");
    return;
  }

  if (!platform_capture_start(count, period_us)) {
    printf("error: adc busy\n");
    return;
  }

  printf("capture: started, %lu samples, period %lu us\n", count, period_us);
}

// cmd_cap_dump(): захвата не было — error: no capture
// строка capture: <N> samples, period <период> us, interval <мин>..<макс> us,
// handler <доля> % коды строками cap: по 16
static void cmd_cap_dump(const command_t* command) {
  if (!platform_capture_done()) {
    printf("error: no capture\n");
    return;
  }
  platform_capture_t capture;
  platform_capture_get(&capture);
  printf(
      "capture: %lu samples, period %lu us, interval %lu..%lu us, handler %.1f "
      "%%\n",
      capture.count, capture.period_us, capture.min_interval_us,
      capture.max_interval_us, capture.handler_percent);

  uint32_t i = 0;
  for (; i + 16 <= capture.count; i += 16) {
    printf("cap: ");
    for (uint32_t j = 0; j < 15; ++j) {
      printf("%u ", capture.samples[i + j]);
    }
    printf("%u\n", capture.samples[i + 15]);
  }

  if (i < capture.count) {
    printf("cap: ");
    for (; i + 1 < capture.count; ++i) {
      printf("%u ", capture.samples[i]);
    }
    printf("%u\n", capture.samples[i]);
  }
}

void print_dma_cap(const uint16_t *samples, uint32_t count, uint32_t time_us) {
  uint64_t dma_time_expexted_us = count * 1000000 / PLATFORM_SAMPLE_RATE_HZ;
  uint32_t total_sum = 0;
  uint16_t min_el = samples[0];
  uint16_t max_el = samples[0];
  for (uint32_t i = 1; i < count; i++) {
    if (samples[i] < min_el) min_el = samples[i];
    if (samples[i] > max_el) max_el = samples[i];
    total_sum += samples[i];
  } 

  printf("print_dma_cap_after_for, count : %lu\n", count );
  /*
  printf("dma_cap: %lu samples in %lu us, expected %llu us, min %u max %u mean %.1f\n", count, time_us, dma_time_expexted_us, min_el, max_el, (float)total_sum/count);
  */

  printf("dma_cap: %lu samples in %lu us\n", count, time_us);
}

static void cmd_dma_cap(const command_t* command) {
  uint32_t count = 0;

  if (command->argc != 1 || !parse_u32(command->argv[0], &count)) {
    printf("error: usage dma_cap <N>\n");
    return;
  }

  if (count == 0 || count > PLATFORM_BLOCK_MAX) {
    printf("eerror: N must be 1..8192\n");
    return;
  }

  if (!block_task_start(count, print_dma_cap)) {
    printf("error: adc busy\n");
  }

}

const api_command_t api_commands[] = {
    {"info", "device passport", cmd_info},
    {"uptime", "time since reset", cmd_uptime},
    {"pi_start", "start calculate pi: pi_start [<terms>]", cmd_pi_start},
    {"pi", "get pi result or state", cmd_pi},
    {"led_enable", "set the led state on", cmd_led_enable},
    {"led_disable", "set the led state off", cmd_led_disable},
    {"led_blink", "set the led state blink", cmd_led_blink},
    {"led_period", "set led period blink", cmd_led_period},
    {"button", "button state and number of presses", cmd_button},
    {"profiling", "shows all started stopwatch results since reset",
     cmd_profiling},
    {"profiling_reset", "reset all stopwatch", cmd_profiling_reset},
    {"get_voltage", "voltage on GP26, ADC input 0", cmd_get_voltage},
    {"get_temp", "chip temperature, degrees Celsius", cmd_get_temp},
    {"tm_start", "start or restart telemetry with a period in ms",
     cmd_tm_start},
    {"tm_stop", "stops telemetry", cmd_tm_stop},
    {"charge_on", "enable charge on GP22", cmd_charge_on},
    {"charge_off", "disable charge on GP22", cmd_charge_off},
    {"timer_blink_start", "blink led by timer: timer_blink_start <period_ms>",
     cmd_timer_blink_start},
    {"timer_blink_stop", "stop timer blink, number of toggles",
     cmd_timer_blink_stop},
    {"cap_start", "capture start", cmd_cap_start},
    {"cap_dump", "capture dump", cmd_cap_dump},
    {"dma_cap", "dma capture", cmd_dma_cap},

};

const uint32_t api_command_count =
    sizeof(api_commands) / sizeof(api_commands[0]);
