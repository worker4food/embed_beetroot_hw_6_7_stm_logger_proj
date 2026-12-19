#pragma once

#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

#define SSD1306_WIDTH       128
#define SSD1306_HEIGHT      64
#define SSD1306_BUFFER_SIZE (SSD1306_WIDTH * SSD1306_HEIGHT / 8)

typedef struct {
    I2C_HandleTypeDef *hi2c;
    uint16_t i2c_addr;
    uint8_t buffer[SSD1306_BUFFER_SIZE];
} ssd1306_t;

bool ssd1306_init(ssd1306_t *dev, I2C_HandleTypeDef *hi2c, uint16_t i2c_addr);
void ssd1306_clear(ssd1306_t *dev);
void ssd1306_draw_char(ssd1306_t *dev, uint8_t x, uint8_t y, char c);
void ssd1306_draw_string(ssd1306_t *dev, uint8_t x, uint8_t y, const char *str);
bool ssd1306_update(ssd1306_t *dev);
