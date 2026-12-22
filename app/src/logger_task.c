#include "logger_task.h"
#include "app_msg.h"
#include "flash_logger.h"

static void notify_app(osMessageQueueId_t outbox_q, app_msg_type_t type,
                       const flash_logger_t *log, size_t flushed, bool ok);
static void dump_records(const flash_logger_t *log, osMessageQueueId_t outbox_q, uint32_t max_records);

void logger_task(void *argument)
{
    const logger_task_cfg_t *cfg = (const logger_task_cfg_t *)argument;
    if (cfg == NULL || cfg->inbox_q == NULL || cfg->outbox_q == NULL) {
        osThreadExit();
    }

    flash_logger_t log;
    flash_logger_init(&log);

    if (flash_logger_is_full(&log)) {
        notify_app(cfg->outbox_q, APP_MSG_LOG_FULL, &log, 0, true);
    }

    logger_msg_t msg;

    for (;;) {
        if (osMessageQueueGet(cfg->inbox_q, &msg, NULL, osWaitForever) != osOK) {
            continue;
        }

        switch (msg.type) {
            case LOGGER_CMD_SAMPLE: {
                log_push_status_t st = flash_logger_push(&log, msg.timestamp, msg.temp_c, msg.press_hpa, msg.hum_pct);
                if (st == LOG_PUSH_RING_FULL) {
                    size_t flushed = 0;
                    log_flush_status_t fl_st = flash_logger_flush(&log, &flushed);
                    if (fl_st == LOG_FLUSH_FLASH_FULL) {
                        notify_app(cfg->outbox_q, APP_MSG_LOG_FULL, &log, flushed, true);
                    } else if (fl_st == LOG_FLUSH_OK) {
                        flash_logger_push(&log, msg.timestamp, msg.temp_c, msg.press_hpa, msg.hum_pct);
                    }
                } else if (st == LOG_PUSH_FLASH_FULL) {
                    notify_app(cfg->outbox_q, APP_MSG_LOG_FULL, &log, 0, true);
                }
                break;
            }

            case LOGGER_CMD_FLUSH: {
                size_t flushed = 0;
                log_flush_status_t fl_st = flash_logger_flush(&log, &flushed);
                if (fl_st == LOG_FLUSH_FLASH_FULL) {
                    notify_app(cfg->outbox_q, APP_MSG_LOG_FULL, &log, flushed, true);
                } else {
                    notify_app(cfg->outbox_q, APP_MSG_LOG_FLUSHED, &log, flushed, (fl_st != LOG_FLUSH_HAL_ERR));
                }
                break;
            }

            case LOGGER_CMD_ERASE: {
                bool ok = flash_logger_erase(&log);
                notify_app(cfg->outbox_q, APP_MSG_LOG_ERASED, &log, 0, ok);
                break;
            }

            case LOGGER_CMD_STATUS:
                notify_app(cfg->outbox_q, APP_MSG_LOG_STATUS, &log, 0, true);
                break;

            case LOGGER_CMD_DUMP:
                dump_records(&log, cfg->outbox_q, msg.max_records);
                break;
        }
    }
}

static void notify_app(osMessageQueueId_t outbox_q, app_msg_type_t type,
                       const flash_logger_t *log, size_t flushed, bool ok)
{
    app_msg_t resp = {
        .type = type,
        .log_status = {
            .flushed_count = flushed,
            .ring_used = flash_logger_ring_count(log),
            .ring_capacity = LOG_RING_CAPACITY,
            .flash_records = flash_logger_flash_count(log),
            .flash_capacity = flash_logger_flash_capacity(),
            .ok = ok,
        },
    };
    osMessageQueuePut(outbox_q, &resp, 0, 0);
}

static void dump_records(const flash_logger_t *log, osMessageQueueId_t outbox_q, uint32_t max_records)
{
    uint32_t total = flash_logger_flash_count(log);
    uint32_t start = 0;
    if (max_records > 0 && max_records < total) {
        start = total - max_records;
    }

    // Block when the queue is full so that no record is lost.
    app_msg_t resp = {
        .type = APP_MSG_LOG_DUMP_BEGIN,
        .dump_begin = { .start = start, .total = total },
    };
    osMessageQueuePut(outbox_q, &resp, 0, osWaitForever);

    resp.type = APP_MSG_LOG_DUMP_RECORD;
    for (uint32_t i = start; i < total; i++) {
        resp.dump_record.index = i;
        if (flash_logger_read(log, i, &resp.dump_record.rec)) {
            osMessageQueuePut(outbox_q, &resp, 0, osWaitForever);
        }
    }
}
