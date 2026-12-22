#include "sensor_task.h"

void sensor_task(void *argument)
{
    const sensor_task_cfg_t *cfg = (const sensor_task_cfg_t *)argument;
    if (cfg == NULL || cfg->bme == NULL || cfg->i2c_mutex == NULL ||
        cfg->req_q == NULL || cfg->reply_q == NULL) {
        osThreadExit();
        return;
    }

    uint8_t req;

    for (;;) {
        if (osMessageQueueGet(cfg->req_q, &req, NULL, osWaitForever) != osOK) {
            continue;
        }

        sensor_resp_t resp = {0};

        osMutexAcquire(cfg->i2c_mutex, osWaitForever);
        resp.ok = bme280_read_temp(cfg->bme, &resp.temp_c) &&
                  bme280_read_press(cfg->bme, &resp.press_hpa) &&
                  bme280_read_hum(cfg->bme, &resp.hum_pct);
        osMutexRelease(cfg->i2c_mutex);

        osMessageQueuePut(cfg->reply_q, &resp, 0, osWaitForever);
    }
}
