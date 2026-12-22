#pragma once

#include "cmsis_os.h"
#include "stm32f4xx_hal.h"
#include <stdint.h>

typedef struct {
    char label[16];
    float val;
    char unit[8];
    char text[28]; // if not empty, shown as is instead of "label: val unit"
} screen_msg_t;

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint16_t i2c_addr;
    osMutexId_t i2c_mutex;
    osMessageQueueId_t inbox_q;
    osMessageQueueId_t outbox_q;
} screen_task_cfg_t;

void screen_task(void *argument);
