#pragma once

#include "cmsis_os.h"
#include "bme280.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool ok;
    float temp_c;
    float press_hpa;
    float hum_pct;
} sensor_resp_t;

typedef struct {
    const bme280_t *bme;
    osMutexId_t i2c_mutex;
    osMessageQueueId_t req_q;   // uint8_t, any value: read the BME280 once
    osMessageQueueId_t reply_q; // sensor_resp_t, exactly one per request, also on error
} sensor_task_cfg_t;

void sensor_task(void *argument);
