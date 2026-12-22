#pragma once

#include "cmsis_os.h"
#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DS1307_STR_LEN 15 // "YYYYMMDDHHMMSS" + '\0'

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t date;
    uint8_t hour; // 0..23
    uint8_t min;
    uint8_t sec;
} ds1307_datetime_t;

typedef struct {
    bool ok;
    ds1307_datetime_t datetime;
} ds1307_resp_t;

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint8_t i2c_addr;
    osMutexId_t i2c_mutex;
    osMessageQueueId_t req_q;   // uint8_t, any value: read the clock once
    osMessageQueueId_t reply_q; // ds1307_resp_t, exactly one per request, also on error
} ds1307_task_cfg_t;

// These access the bus directly: the caller must hold the I2C mutex once other tasks are running.
bool ds1307_init(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, uint32_t timeout_ms);
bool ds1307_read_datetime(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, ds1307_datetime_t *dt);
bool ds1307_get_timestamp(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, char *buf, size_t buf_size);

void ds1307_task(void *argument);
