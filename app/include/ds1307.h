#pragma once

#include "main.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DS1307_STR_LEN 15 // "YYYYMMDDHHMMSS" + '\0'

bool ds1307_init(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, uint32_t timeout_ms);
bool ds1307_get_timestamp(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, char *buf, size_t buf_size);
