#include "ds1307.h"
#include "cmsis_os.h"
#include <stdio.h>

#define DS1307_REG_SECONDS  0x00
#define DS1307_DATETIME_LEN 7
#define DS1307_CH_BIT       0x80
#define DS1307_I2C_TIMEOUT  100
#define DS1307_MIN_YEAR     2024

typedef struct {
    uint8_t sec;
    uint8_t min;
    uint8_t hour;
    uint8_t date;
    uint8_t month;
    uint16_t year;
} ds1307_raw_dt_t;

static inline uint8_t bcd_to_dec(uint8_t val)
{
    return ((val >> 4) * 10) + (val & 0x0F);
}

static bool read_valid_datetime(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, ds1307_raw_dt_t *dt)
{
    uint8_t raw[DS1307_DATETIME_LEN] = {0};

    if (HAL_I2C_Mem_Read(hi2c, (uint16_t)(i2c_addr << 1), DS1307_REG_SECONDS,
                         I2C_MEMADD_SIZE_8BIT, raw, sizeof(raw), DS1307_I2C_TIMEOUT) != HAL_OK) {
        return false;
    }

    if (raw[0] & DS1307_CH_BIT) {
        return false;
    }

    dt->sec   = bcd_to_dec(raw[0] & 0x7F);
    dt->min   = bcd_to_dec(raw[1] & 0x7F);
    dt->hour  = bcd_to_dec(raw[2] & 0x3F);
    dt->date  = bcd_to_dec(raw[4] & 0x3F);
    dt->month = bcd_to_dec(raw[5] & 0x1F);
    dt->year  = 2000 + bcd_to_dec(raw[6]);

    if (dt->year < DS1307_MIN_YEAR ||
        dt->month < 1 || dt->month > 12 ||
        dt->date < 1 || dt->date > 31 ||
        dt->hour > 23 || dt->min > 59 || dt->sec > 59) {
        return false;
    }

    return true;
}

bool ds1307_init(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, uint32_t timeout_ms)
{
    ds1307_raw_dt_t dt;
    uint32_t start = osKernelGetTickCount();

    while ((osKernelGetTickCount() - start) < timeout_ms) {
        if (read_valid_datetime(hi2c, i2c_addr, &dt)) {
            return true;
        }
        osDelay(200);
    }

    return false;
}

bool ds1307_get_timestamp(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr, char *buf, size_t buf_size)
{
    if (buf == NULL || buf_size < DS1307_STR_LEN) {
        return false;
    }

    ds1307_raw_dt_t dt;
    if (!read_valid_datetime(hi2c, i2c_addr, &dt)) {
        return false;
    }

    int written = snprintf(buf, buf_size, "%04u%02u%02u%02u%02u%02u",
                           dt.year, dt.month, dt.date, dt.hour, dt.min, dt.sec);

    return (written == (DS1307_STR_LEN - 1));
}
