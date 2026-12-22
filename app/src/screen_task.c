#include "screen_task.h"
#include "ssd1306.h"
#include <stdio.h>
#include <string.h>

#define MAX_SLOTS 4

typedef struct {
    char label[16];
    char line[36];
} screen_slot_t;

static void render_slots(ssd1306_t *oled, const screen_slot_t slots[MAX_SLOTS], size_t count);

void screen_task(void *argument)
{
    const screen_task_cfg_t *cfg = (const screen_task_cfg_t *)argument;
    if (cfg == NULL || cfg->hi2c == NULL || cfg->i2c_mutex == NULL || cfg->inbox_q == NULL) {
        osThreadExit();
    }

    ssd1306_t oled;
    osMutexAcquire(cfg->i2c_mutex, osWaitForever);
    bool ok = ssd1306_init(&oled, cfg->hi2c, cfg->i2c_addr);
    osMutexRelease(cfg->i2c_mutex);

    if (!ok) {
        osThreadExit();
    }

    screen_slot_t slots[MAX_SLOTS] = {0};
    size_t slot_count = 0;
    screen_msg_t msg;

    for (;;) {
        if (osMessageQueueGet(cfg->inbox_q, &msg, NULL, osWaitForever) != osOK) {
            continue;
        }

        msg.label[sizeof(msg.label) - 1] = '\0';
        msg.unit[sizeof(msg.unit) - 1] = '\0';
        msg.text[sizeof(msg.text) - 1] = '\0';

        size_t idx = slot_count;
        for (size_t i = 0; i < slot_count; i++) {
            if (strncmp(slots[i].label, msg.label, sizeof(slots[i].label)) == 0) {
                idx = i;
                break;
            }
        }

        if (idx == slot_count) {
            if (slot_count >= MAX_SLOTS) {
                continue;
            }
            memcpy(slots[idx].label, msg.label, sizeof(slots[idx].label));
            slot_count++;
        }

        if (msg.text[0] != '\0') {
            snprintf(slots[idx].line, sizeof(slots[idx].line), "%s", msg.text);
        } else {
            snprintf(slots[idx].line, sizeof(slots[idx].line), "%.15s: %.2f %.7s",
                     msg.label, (double)msg.val, msg.unit);
        }

        // A full redraw takes ~100 ms on I2C: do it once per batch of lines.
        if (osMessageQueueGetCount(cfg->inbox_q) > 0) {
            continue;
        }

        render_slots(&oled, slots, slot_count);

        osMutexAcquire(cfg->i2c_mutex, osWaitForever);
        ssd1306_update(&oled);
        osMutexRelease(cfg->i2c_mutex);
    }
}

static void render_slots(ssd1306_t *oled, const screen_slot_t slots[MAX_SLOTS], size_t count)
{
    ssd1306_clear(oled);
    for (size_t i = 0; i < count; i++) {
        ssd1306_draw_string(oled, 0, (uint8_t)(i * 16), slots[i].line);
    }
}
