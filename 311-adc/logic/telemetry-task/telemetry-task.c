#include "telemetry-task.h"

#include "platform.h"
#include "systime/systime.h"

static uint64_t telemetry_period_us;
static uint64_t last_telemetry_action_us;
static telemetry_state_t telemetry_state;
static telemetry_task_callback_t telemetry_task_on_record;

// telemetry_task_init(): запомнить функцию для записей, состояние IDLE
void telemetry_task_init(telemetry_task_callback_t on_record) {
  telemetry_task_on_record = on_record;
  telemetry_state = TELEMETRY_STATE_IDLE;
  telemetry_period_us = 0;
  last_telemetry_action_us = 0;
}

// telemetry_task_start(): период меньше 10 мс не принять,
// запомнить период, первую запись — на ближайшей итерации, состояние RUN
bool telemetry_task_start(uint32_t period_ms) { 
  if (period_ms < 10) {
    return false;
  }
  if (telemetry_state == TELEMETRY_STATE_IDLE) {
    telemetry_state = TELEMETRY_STATE_RUN;
  }
  telemetry_period_us = period_ms * 1000; 
  last_telemetry_action_us = 0;
  return true;
}

// telemetry_task_stop(): состояние IDLE
void telemetry_task_stop(void) { telemetry_state = TELEMETRY_STATE_IDLE; }

// telemetry_task_handle():
// в состоянии RUN, если прошёл период:
//     записать время systime_us(), напряжение и температуру у platform
//     отдать запись функции, полученной при запуске
void telemetry_task_handle(void) {
  switch (telemetry_state) {
    case TELEMETRY_STATE_IDLE:
      return;
      break;
    case TELEMETRY_STATE_RUN:
       if (systime_period_elapsed(&last_telemetry_action_us, telemetry_period_us)) {
        telemetry_record_t tm_record;
        tm_record.time_us = systime_us();
        tm_record.voltage_v = platform_voltage_read();
        tm_record.temp_c =  platform_temp_read();
        telemetry_task_on_record(&tm_record);
       }
      break;
  }
}

telemetry_state_t telemetry_task_get_state(void) { return telemetry_state; }

uint32_t telemetry_task_get_period_ms(void) { return telemetry_period_us/1000; }