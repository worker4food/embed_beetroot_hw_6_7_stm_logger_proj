#include "bme280.h"
#include "cmsis_os.h"

#define BME280_CHIP_ID      0x60

#define REG_CHIP_ID         0xD0
#define REG_RESET           0xE0
#define REG_CTRL_HUM        0xF2
#define REG_CTRL_MEAS       0xF4
#define REG_CONFIG          0xF5
#define REG_PRESS_MSB       0xF7
#define REG_TEMP_MSB        0xFA
#define REG_CALIB_00        0x88
#define REG_CALIB_H1        0xA1
#define REG_CALIB_H2        0xE1

static bool read_regs(const bme280_t *dev, uint8_t reg, uint8_t *buf, uint16_t len);
static bool write_reg(const bme280_t *dev, uint8_t reg, uint8_t val);
static int32_t compensate_temp(const bme280_t *dev, int32_t adc_t, int32_t *t_fine);
static uint32_t compensate_press(const bme280_t *dev, int32_t adc_p, int32_t t_fine);
static uint32_t compensate_hum(const bme280_t *dev, int32_t adc_h, int32_t t_fine);

bool bme280_init(bme280_t *dev, I2C_HandleTypeDef *hi2c, uint8_t addr_7bit)
{
    if (dev == NULL || hi2c == NULL) {
        return false;
    }

    dev->hi2c = hi2c;
    dev->addr = (uint16_t)(addr_7bit << 1);

    uint8_t id = 0;
    if (!read_regs(dev, REG_CHIP_ID, &id, 1) || id != BME280_CHIP_ID) {
        return false;
    }

    write_reg(dev, REG_RESET, 0xB6);
    osDelay(10);

    uint8_t cal[24] = {0};
    uint8_t hcal[7] = {0};
    if (!read_regs(dev, REG_CALIB_00, cal, 24) ||
        !read_regs(dev, REG_CALIB_H1, &dev->dig_h1, 1) ||
        !read_regs(dev, REG_CALIB_H2, hcal, 7)) {
        return false;
    }

    dev->dig_t1 = (uint16_t)(cal[1] << 8 | cal[0]);
    dev->dig_t2 = (int16_t)(cal[3] << 8 | cal[2]);
    dev->dig_t3 = (int16_t)(cal[5] << 8 | cal[4]);

    dev->dig_p1 = (uint16_t)(cal[7] << 8 | cal[6]);
    dev->dig_p2 = (int16_t)(cal[9] << 8 | cal[8]);
    dev->dig_p3 = (int16_t)(cal[11] << 8 | cal[10]);
    dev->dig_p4 = (int16_t)(cal[13] << 8 | cal[12]);
    dev->dig_p5 = (int16_t)(cal[15] << 8 | cal[14]);
    dev->dig_p6 = (int16_t)(cal[17] << 8 | cal[16]);
    dev->dig_p7 = (int16_t)(cal[19] << 8 | cal[18]);
    dev->dig_p8 = (int16_t)(cal[21] << 8 | cal[20]);
    dev->dig_p9 = (int16_t)(cal[23] << 8 | cal[22]);

    dev->dig_h2 = (int16_t)(hcal[1] << 8 | hcal[0]);
    dev->dig_h3 = hcal[2];
    dev->dig_h4 = (int16_t)((hcal[3] << 4) | (hcal[4] & 0x0F));
    dev->dig_h5 = (int16_t)((hcal[5] << 4) | (hcal[4] >> 4));
    dev->dig_h6 = (int8_t)hcal[6];

    write_reg(dev, REG_CTRL_HUM, 0x01);
    write_reg(dev, REG_CONFIG, 0xA0);
    write_reg(dev, REG_CTRL_MEAS, 0x27);

    return true;
}

bool bme280_read_temp(const bme280_t *dev, float *temp_c)
{
    uint8_t raw[3] = {0};
    if (dev == NULL || dev->hi2c == NULL || temp_c == NULL || !read_regs(dev, REG_TEMP_MSB, raw, 3)) {
        return false;
    }

    int32_t adc_t = (int32_t)(((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4) | ((uint32_t)raw[2] >> 4));
    int32_t t_fine = 0;
    int32_t t = compensate_temp(dev, adc_t, &t_fine);
    *temp_c = t / 100.0f;
    return true;
}

bool bme280_read_press(const bme280_t *dev, float *press_hpa)
{
    uint8_t raw[6] = {0};
    if (dev == NULL || dev->hi2c == NULL || press_hpa == NULL || !read_regs(dev, REG_PRESS_MSB, raw, 6)) {
        return false;
    }

    int32_t adc_p = (int32_t)(((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4) | ((uint32_t)raw[2] >> 4));
    int32_t adc_t = (int32_t)(((uint32_t)raw[3] << 12) | ((uint32_t)raw[4] << 4) | ((uint32_t)raw[5] >> 4));
    int32_t t_fine = 0;
    compensate_temp(dev, adc_t, &t_fine);
    uint32_t p = compensate_press(dev, adc_p, t_fine);
    *press_hpa = (p / 256.0f) / 100.0f;
    return true;
}

bool bme280_read_hum(const bme280_t *dev, float *hum_pct)
{
    uint8_t raw[5] = {0};
    if (dev == NULL || dev->hi2c == NULL || hum_pct == NULL || !read_regs(dev, REG_TEMP_MSB, raw, 5)) {
        return false;
    }

    int32_t adc_t = (int32_t)(((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4) | ((uint32_t)raw[2] >> 4));
    int32_t adc_h = (int32_t)(((uint32_t)raw[3] << 8) | (uint32_t)raw[4]);
    int32_t t_fine = 0;
    compensate_temp(dev, adc_t, &t_fine);
    uint32_t h = compensate_hum(dev, adc_h, t_fine);
    *hum_pct = h / 1024.0f;
    return true;
}

static bool read_regs(const bme280_t *dev, uint8_t reg, uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Read(dev->hi2c, dev->addr, reg, I2C_MEMADD_SIZE_8BIT, buf, len, 100) == HAL_OK;
}

static bool write_reg(const bme280_t *dev, uint8_t reg, uint8_t val)
{
    return HAL_I2C_Mem_Write(dev->hi2c, dev->addr, reg, I2C_MEMADD_SIZE_8BIT, &val, 1, 100) == HAL_OK;
}

static int32_t compensate_temp(const bme280_t *dev, int32_t adc_t, int32_t *t_fine)
{
    int32_t var1 = ((((adc_t >> 3) - ((int32_t)dev->dig_t1 << 1))) * ((int32_t)dev->dig_t2)) >> 11;
    int32_t var2 = (((((adc_t >> 4) - ((int32_t)dev->dig_t1)) * ((adc_t >> 4) - ((int32_t)dev->dig_t1))) >> 12) * ((int32_t)dev->dig_t3)) >> 14;
    *t_fine = var1 + var2;
    return (*t_fine * 5 + 128) >> 8;
}

static uint32_t compensate_press(const bme280_t *dev, int32_t adc_p, int32_t t_fine)
{
    int64_t var1 = ((int64_t)t_fine) - 128000;
    int64_t var2 = var1 * var1 * (int64_t)dev->dig_p6;
    var2 = var2 + ((var1 * (int64_t)dev->dig_p5) << 17);
    var2 = var2 + (((int64_t)dev->dig_p4) << 35);
    var1 = ((var1 * var1 * (int64_t)dev->dig_p3) >> 8) + ((var1 * (int64_t)dev->dig_p2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)dev->dig_p1) >> 33;
    if (var1 == 0) {
        return 0;
    }
    int64_t p = 1048576 - adc_p;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)dev->dig_p9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)dev->dig_p8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)dev->dig_p7) << 4);
    return (uint32_t)p;
}

static uint32_t compensate_hum(const bme280_t *dev, int32_t adc_h, int32_t t_fine)
{
    int32_t v_x1 = (t_fine - ((int32_t)76800));
    v_x1 = (((((adc_h << 14) - (((int32_t)dev->dig_h4) << 20) - (((int32_t)dev->dig_h5) * v_x1)) +
              ((int32_t)16384)) >> 15) *
            (((((((v_x1 * ((int32_t)dev->dig_h6)) >> 10) *
                 (((v_x1 * ((int32_t)dev->dig_h3)) >> 11) + ((int32_t)32768))) >> 10) +
               ((int32_t)2097152)) * ((int32_t)dev->dig_h2) + 8192) >> 14));
    v_x1 = (v_x1 - (((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * ((int32_t)dev->dig_h1)) >> 4));
    v_x1 = (v_x1 < 0 ? 0 : v_x1);
    v_x1 = (v_x1 > 419430400 ? 419430400 : v_x1);
    return (uint32_t)(v_x1 >> 12);
}
