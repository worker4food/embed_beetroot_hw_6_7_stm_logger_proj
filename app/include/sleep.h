#pragma once

#include "cmsis_os.h"
#include <stdbool.h>

// Starts the 1 Hz wake-up timer: every second APP_MSG_WAKEUP is put into inbox_q.
void sleep_start(osMessageQueueId_t inbox_q);

// True once per wake-up period. APP_MSG_WAKEUP can get lost when inbox_q is full, this flag can not.
bool sleep_take_wakeup(void);

// Turns the LED indication (on while awake, off during sleep) on or off.
void sleep_led_enable(bool enable);

// Puts the MCU to sleep until the next interrupt, again and again. Create it with osPriorityIdle,
// below all other tasks, so that it runs only when they are all blocked.
//
// FreeRTOS and HAL ticks stop during sleep. Once this task exists do not use osDelay() or
// queue timeouts: they can end up to 1 s late. Wait for a message with osWaitForever.
void sleep_task(void *argument);
