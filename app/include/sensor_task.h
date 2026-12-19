#pragma once

#include "cmsis_os.h"
#include "bme280.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SENSOR_TYPE_TEMP = 0,
    SENSOR_TYPE_PRESS,
    SENSOR_TYPE_HUM,
} sensor_type_t;

typedef struct {
    sensor_type_t type;
    bool ok;
    float value;
} sensor_resp_t;

typedef struct {
    const bme280_t *bme;
    sensor_type_t type;
    osMutexId_t i2c_mutex;
    osMessageQueueId_t out_queue;
    uint32_t period_ms;
} sensor_task_cfg_t;

void sensor_task(void *argument);
