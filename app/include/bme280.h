#pragma once

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint16_t addr;
    uint16_t dig_t1;
    int16_t  dig_t2, dig_t3;
    uint16_t dig_p1;
    int16_t  dig_p2, dig_p3, dig_p4, dig_p5, dig_p6, dig_p7, dig_p8, dig_p9;
    uint8_t  dig_h1, dig_h3;
    int16_t  dig_h2, dig_h4, dig_h5;
    int8_t   dig_h6;
} bme280_t;

bool bme280_init(bme280_t *dev, I2C_HandleTypeDef *hi2c, uint8_t addr_7bit);
bool bme280_read_temp(const bme280_t *dev, float *temp_c);
bool bme280_read_press(const bme280_t *dev, float *press_hpa);
bool bme280_read_hum(const bme280_t *dev, float *hum_pct);
