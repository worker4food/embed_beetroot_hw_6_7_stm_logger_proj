#include "logger_task.h"
#include "app_msg.h"
#include "cli_console.h"
#include "flash_logger.h"
#include <stdio.h>

static void notify_app(osMessageQueueId_t outbox_q, app_msg_type_t type,
                       const flash_logger_t *log, size_t flushed, bool ok);
static void dump_records(const flash_logger_t *log, osMessageQueueId_t cli_out_q, uint32_t max_records);

void logger_task(void *argument)
{
    const logger_task_cfg_t *cfg = (const logger_task_cfg_t *)argument;
    if (cfg == NULL || cfg->inbox_q == NULL || cfg->outbox_q == NULL || cfg->cli_out_q == NULL) {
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
                log_push_status_t st = flash_logger_push(&log, msg.temp_c, msg.press_hpa, msg.hum_pct);
                if (st == LOG_PUSH_RING_FULL) {
                    size_t flushed = 0;
                    log_flush_status_t fl_st = flash_logger_flush(&log, &flushed);
                    if (fl_st == LOG_FLUSH_FLASH_FULL) {
                        notify_app(cfg->outbox_q, APP_MSG_LOG_FULL, &log, flushed, true);
                    } else if (fl_st == LOG_FLUSH_OK) {
                        flash_logger_push(&log, msg.temp_c, msg.press_hpa, msg.hum_pct);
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
                dump_records(&log, cfg->cli_out_q, msg.max_records);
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

static void dump_records(const flash_logger_t *log, osMessageQueueId_t cli_out_q, uint32_t max_records)
{
    cli_tx_msg_t out;
    uint32_t total = flash_logger_flash_count(log);

    if (total == 0) {
        snprintf(out.text, sizeof(out.text), "Flash log empty (0 records)\r\n");
        osMessageQueuePut(cli_out_q, &out, 0, osWaitForever);
        return;
    }

    uint32_t start = 0;
    if (max_records > 0 && max_records < total) {
        start = total - max_records;
    }

    snprintf(out.text, sizeof(out.text), "Dumping records %lu..%lu of %lu:\r\n",
             (unsigned long)start, (unsigned long)(total - 1), (unsigned long)total);
    osMessageQueuePut(cli_out_q, &out, 0, osWaitForever);

    log_record_t rec;
    for (uint32_t i = start; i < total; i++) {
        if (!flash_logger_read(log, i, &rec)) {
            continue;
        }

        int16_t t_whole = (int16_t)(rec.temp_c_x100 / 100);
        int16_t t_frac = (int16_t)(rec.temp_c_x100 % 100);
        if (t_frac < 0) {
            t_frac = (int16_t)(-t_frac);
        }

        uint32_t p_whole = rec.press_pa / 100U;
        uint32_t p_frac = rec.press_pa % 100U;
        uint16_t h_whole = (uint16_t)(rec.hum_pct_x100 / 100U);
        uint16_t h_frac = (uint16_t)(rec.hum_pct_x100 % 100U);

        snprintf(out.text, sizeof(out.text), "[%lu] t=%lu ms | T=%d.%02d C | P=%lu.%02lu hPa | H=%u.%02u %%\r\n",
                 (unsigned long)i, (unsigned long)rec.timestamp_ms,
                 (int)t_whole, (int)t_frac,
                 (unsigned long)p_whole, (unsigned long)p_frac,
                 (unsigned)h_whole, (unsigned)h_frac);
        osMessageQueuePut(cli_out_q, &out, 0, osWaitForever);
    }
}
