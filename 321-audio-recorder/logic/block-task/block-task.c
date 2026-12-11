#include "block-task.h"

#include <stdio.h>

#include "platform.h"
#include "systime/systime.h"

typedef enum {
  BLOCK_STATE_IDLE,
  BLOCK_STATE_RUN,
} block_state_t;

static uint32_t block_count;
static block_state_t block_state = BLOCK_STATE_IDLE;
static block_task_callback_t task_on_block;

// block_task_start(): захват уже идёт или platform его не начал — false;
// запомнить число отсчётов и функцию
bool block_task_start(uint32_t count, block_task_callback_t on_block) {
  if (!platform_block_start(count)) {
    return false;
  }
  block_count = count;
  block_state = BLOCK_STATE_RUN;
  task_on_block = on_block;
  return true;
}

// block_task_handle(): функции нет или блок не готов — выйти;
// забыть функцию, затем вызвать её с отсчётами, числом и временем
void block_task_handle(void) {
  if (!task_on_block) {
    return;
  }
  switch (block_state) {
    case BLOCK_STATE_IDLE:
      return;
      break;
    case BLOCK_STATE_RUN:
      if (!platform_block_done()) {
        printf("task on block\n");
        task_on_block(platform_block_samples(), block_count,
                            platform_block_time_us());
        block_state = BLOCK_STATE_IDLE;
      }
      break;
  }
}