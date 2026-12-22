#pragma once

#include "ds1307_task.h"
#include "flash_logger.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    APP_MSG_TEMP = 0,
    APP_MSG_PRESS,
    APP_MSG_HUM,
    APP_MSG_DATETIME,
    APP_MSG_CLI_STATUS,
    APP_MSG_CLI_LOG_SET,
    APP_MSG_CLI_FLUSH,
    APP_MSG_CLI_ERASE,
    APP_MSG_CLI_DUMP,
    APP_MSG_LOG_FULL,
    APP_MSG_LOG_FLUSHED,
    APP_MSG_LOG_ERASED,
    APP_MSG_LOG_STATUS,
    APP_MSG_LOG_DUMP_BEGIN,
    APP_MSG_LOG_DUMP_RECORD,
} app_msg_type_t;

typedef struct {
    app_msg_type_t type;
    union {
        struct {
            float value;
            bool ok;
        } sensor;
        struct {
            ds1307_datetime_t value;
            bool ok;
        } datetime;
        bool log_enable;
        uint32_t dump_count;
        struct {
            size_t flushed_count;
            size_t ring_used;
            size_t ring_capacity;
            uint32_t flash_records;
            uint32_t flash_capacity;
            bool ok;
        } log_status;
        struct {
            uint32_t start;
            uint32_t total; // 0 if the log is empty
        } dump_begin;
        struct {
            uint32_t index;
            log_record_t rec;
        } dump_record;
    };
} app_msg_t;
