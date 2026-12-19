#include "ssd1306.h"
#include "fonts.h"
#include <string.h>

#define SSD1306_CTRL_CMD    0x00
#define SSD1306_CTRL_DATA   0x40
#define SSD1306_I2C_TIMEOUT 500

static bool write_cmd(const ssd1306_t *dev, uint8_t cmd);
static bool write_cmd_list(const ssd1306_t *dev, const uint8_t *cmds, size_t len);

bool ssd1306_init(ssd1306_t *dev, I2C_HandleTypeDef *hi2c, uint16_t i2c_addr)
{
    if (dev == NULL || hi2c == NULL) {
        return false;
    }

    dev->hi2c = hi2c;
    dev->i2c_addr = (uint16_t)(i2c_addr << 1);
    memset(dev->buffer, 0, sizeof(dev->buffer));

    const uint8_t init_cmds[] = {
        0xAE,       // Display OFF
        0x20, 0x00, // Horizontal addressing mode
        0xB0,       // Page start address 0
        0xC8,       // COM output scan direction remapped (normal top-to-bottom)
        0x00,       // Low column address 0
        0x10,       // High column address 0
        0x40,       // Start line address 0
        0x81, 0x7F, // Contrast control
        0xA1,       // Segment re-map (col 127 mapped to SEG0)
        0xA6,       // Normal display (not inverted)
        0xA8, 0x3F, // Multiplex ratio (1 to 64)
        0xA4,       // Output follows RAM content
        0xD3, 0x00, // Display offset 0
        0xD5, 0x80, // Display clock divide ratio / oscillator freq
        0xD9, 0xF1, // Pre-charge period
        0xDA, 0x12, // COM pins hardware configuration (128x64)
        0xDB, 0x40, // VCOMH deselect level
        0x8D, 0x14, // Charge pump enable
        0xAF        // Display ON
    };

    if (!write_cmd_list(dev, init_cmds, sizeof(init_cmds))) {
        return false;
    }

    return ssd1306_update(dev);
}

void ssd1306_clear(ssd1306_t *dev)
{
    if (dev != NULL) {
        memset(dev->buffer, 0, sizeof(dev->buffer));
    }
}

void ssd1306_draw_char(ssd1306_t *dev, uint8_t x, uint8_t y, char c)
{
    if (dev == NULL || x > (SSD1306_WIDTH - 5) || y > (SSD1306_HEIGHT - 8)) {
        return;
    }

    const uint8_t *glyph = font_5x7_get_glyph(c);
    uint8_t page = y / 8;
    uint8_t shift = y % 8;

    for (uint8_t col = 0; col < 5; col++) {
        uint8_t bits = glyph[col];
        uint16_t idx = (uint16_t)page * SSD1306_WIDTH + x + col;
        dev->buffer[idx] |= (uint8_t)(bits << shift);

        if (shift > 0 && (page + 1) < (SSD1306_HEIGHT / 8)) {
            dev->buffer[idx + SSD1306_WIDTH] |= (uint8_t)(bits >> (8 - shift));
        }
    }
}

void ssd1306_draw_string(ssd1306_t *dev, uint8_t x, uint8_t y, const char *str)
{
    if (dev == NULL || str == NULL) {
        return;
    }

    uint8_t cursor_x = x;
    while (*str != '\0') {
        if (cursor_x > (SSD1306_WIDTH - 5)) {
            break;
        }
        ssd1306_draw_char(dev, cursor_x, y, *str);
        cursor_x += 6;
        str++;
    }
}

bool ssd1306_update(ssd1306_t *dev)
{
    if (dev == NULL || dev->hi2c == NULL) {
        return false;
    }

    const uint8_t addr_cmds[] = {
        0x21, 0x00, (SSD1306_WIDTH - 1),      // Column range: 0..127
        0x22, 0x00, (SSD1306_HEIGHT / 8) - 1  // Page range: 0..7
    };

    if (!write_cmd_list(dev, addr_cmds, sizeof(addr_cmds))) {
        return false;
    }

    return HAL_I2C_Mem_Write(dev->hi2c, dev->i2c_addr, SSD1306_CTRL_DATA,
                             I2C_MEMADD_SIZE_8BIT, dev->buffer,
                             sizeof(dev->buffer), SSD1306_I2C_TIMEOUT) == HAL_OK;
}

static bool write_cmd(const ssd1306_t *dev, uint8_t cmd)
{
    return HAL_I2C_Mem_Write(dev->hi2c, dev->i2c_addr, SSD1306_CTRL_CMD,
                             I2C_MEMADD_SIZE_8BIT, &cmd, 1,
                             SSD1306_I2C_TIMEOUT) == HAL_OK;
}

static bool write_cmd_list(const ssd1306_t *dev, const uint8_t *cmds, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (!write_cmd(dev, cmds[i])) {
            return false;
        }
    }
    return true;
}
