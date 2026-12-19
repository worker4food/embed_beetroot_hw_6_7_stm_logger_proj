#include "sensor_task.h"
#include "app_msg.h"

void sensor_task(void *argument)
{
    const sensor_task_cfg_t *cfg = (const sensor_task_cfg_t *)argument;
    if (cfg == NULL || cfg->bme == NULL || cfg->out_queue == NULL || cfg->period_ms == 0) {
        osThreadExit();
        return;
    }

    app_msg_t out = {0};

    switch (cfg->type) {
        case SENSOR_TYPE_TEMP:  out.type = APP_MSG_TEMP;  break;
        case SENSOR_TYPE_PRESS: out.type = APP_MSG_PRESS; break;
        case SENSOR_TYPE_HUM:   out.type = APP_MSG_HUM;   break;
        default:
            osThreadExit();
            return;
    }

    for (;;) {
        if (cfg->i2c_mutex != NULL) {
            osMutexAcquire(cfg->i2c_mutex, osWaitForever);
        }

        switch (cfg->type) {
            case SENSOR_TYPE_TEMP:
                out.sensor.ok = bme280_read_temp(cfg->bme, &out.sensor.value);
                break;
            case SENSOR_TYPE_PRESS:
                out.sensor.ok = bme280_read_press(cfg->bme, &out.sensor.value);
                break;
            case SENSOR_TYPE_HUM:
                out.sensor.ok = bme280_read_hum(cfg->bme, &out.sensor.value);
                break;
            default:
                out.sensor.ok = false;
                break;
        }

        if (cfg->i2c_mutex != NULL) {
            osMutexRelease(cfg->i2c_mutex);
        }

        osMessageQueuePut(cfg->out_queue, &out, 0, 0);
        osDelay(cfg->period_ms);
    }
}
