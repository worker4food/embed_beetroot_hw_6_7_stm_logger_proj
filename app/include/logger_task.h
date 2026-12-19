#pragma once

#include "cmsis_os.h"
#include <stdint.h>

typedef enum {
    LOGGER_CMD_SAMPLE = 0,
    LOGGER_CMD_FLUSH,
    LOGGER_CMD_ERASE,
    LOGGER_CMD_STATUS,
    LOGGER_CMD_DUMP,
} logger_cmd_type_t;

typedef struct {
    logger_cmd_type_t type;
    float temp_c;
    float press_hpa;
    float hum_pct;
    uint32_t max_records;
} logger_msg_t;

typedef struct {
    osMessageQueueId_t inbox_q;
    osMessageQueueId_t outbox_q;
    osMessageQueueId_t cli_out_q;
} logger_task_cfg_t;

void logger_task(void *argument);
