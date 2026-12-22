#include "app_main.h"
#include "app_msg.h"
#include "hw_config.h"
#include "cli_console_task.h"
#include "sensor_task.h"
#include "screen_task.h"
#include "logger_task.h"
#include "ds1307_task.h"
#include "sleep.h"
#include "cmsis_os.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define STACK_SIZE 2048
#define SLEEP_STACK_SIZE 512
#define SCREEN_STACK_SIZE 4096 // holds the 1 KB OLED buffer and formats floats

typedef struct {
    osMessageQueueId_t inbox_q;
    osMessageQueueId_t cli_q;
    osMessageQueueId_t screen_q;
    osMessageQueueId_t logger_q;
    osMessageQueueId_t sensor_req_q;
    osMessageQueueId_t sensor_reply_q;
    osMessageQueueId_t rtc_req_q;
    osMessageQueueId_t rtc_reply_q;
    float temp;
    float press;
    float hum;
    ds1307_datetime_t datetime;
    bool has_datetime;
    bool log_enabled;
    bool flash_full;
} app_ctx_t;

static void process_msg(app_ctx_t *ctx, const app_msg_t *msg);
static void sample_round(app_ctx_t *ctx);
static void show_value(const app_ctx_t *ctx, const char *label, float val, const char *unit);
static void format_datetime(const ds1307_datetime_t *dt, char *buf, size_t buf_size);
static void print_datetime(const app_ctx_t *ctx);
static void print_dump_begin(osMessageQueueId_t cli_q, uint32_t start, uint32_t total);
static void print_dump_record(osMessageQueueId_t cli_q, uint32_t index, const log_record_t *rec);

void app_main(void *)
{
    sleep_led_enable(SLEEP_LED_ENABLED); // CubeMX starts with the LED on

    if (!ds1307_init(I2C_BUS, RTC_I2C_ARRD, RTC_INIT_TIMEOUT_MS)) {
        const char *err = "ERR: DS1307 init failed\r\n";
        HAL_UART_Transmit(UART_CONSOLE, (uint8_t *)err, strlen(err), HAL_MAX_DELAY);
        osThreadExit();
    }

    bme280_t bme;
    if (!bme280_init(&bme, I2C_BUS, BME_I2C_ADDR)) {
        const char *err = "ERR: BME280 init failed\r\n";
        HAL_UART_Transmit(UART_CONSOLE, (uint8_t *)err, strlen(err), HAL_MAX_DELAY);
        osThreadExit();
    }

    osMutexId_t i2c_mutex = osMutexNew(NULL);
    app_ctx_t ctx = {
        .inbox_q = osMessageQueueNew(16, sizeof(app_msg_t), NULL),
        .cli_q = osMessageQueueNew(8, sizeof(cli_tx_msg_t), NULL),
        .screen_q = osMessageQueueNew(8, sizeof(screen_msg_t), NULL),
        .logger_q = osMessageQueueNew(8, sizeof(logger_msg_t), NULL),
        .sensor_req_q = osMessageQueueNew(1, sizeof(uint8_t), NULL),
        .sensor_reply_q = osMessageQueueNew(1, sizeof(sensor_resp_t), NULL),
        .rtc_req_q = osMessageQueueNew(1, sizeof(uint8_t), NULL),
        .rtc_reply_q = osMessageQueueNew(1, sizeof(ds1307_resp_t), NULL),
        .log_enabled = true,
    };

    sensor_task_cfg_t sensor_cfg = {
        .bme = &bme,
        .i2c_mutex = i2c_mutex,
        .req_q = ctx.sensor_req_q,
        .reply_q = ctx.sensor_reply_q,
    };

    const osThreadAttr_t sensor_task_attr = {
        .name = "sensor_task",
        .stack_size = STACK_SIZE,
        .priority = osPriorityNormal,
    };
    osThreadNew(sensor_task, &sensor_cfg, &sensor_task_attr);

    ds1307_task_cfg_t rtc_cfg = {
        .hi2c = I2C_BUS,
        .i2c_addr = RTC_I2C_ARRD,
        .i2c_mutex = i2c_mutex,
        .req_q = ctx.rtc_req_q,
        .reply_q = ctx.rtc_reply_q,
    };

    const osThreadAttr_t rtc_task_attr = {
        .name = "ds1307_task",
        .stack_size = STACK_SIZE,
        .priority = osPriorityNormal,
    };
    osThreadNew(ds1307_task, &rtc_cfg, &rtc_task_attr);

    cli_console_cfg_t cli_cfg = {
        .huart = UART_CONSOLE,
        .cmd_queue = ctx.inbox_q,
        .out_queue = ctx.cli_q,
    };

    const osThreadAttr_t cli_task_attr = {
        .name = "cli_task",
        .stack_size = STACK_SIZE,
        .priority = osPriorityNormal,
    };
    osThreadNew(cli_console_task, &cli_cfg, &cli_task_attr);

    screen_task_cfg_t screen_cfg = {
        .hi2c = I2C_BUS,
        .i2c_addr = OLED_I2C_ADDR,
        .i2c_mutex = i2c_mutex,
        .inbox_q = ctx.screen_q,
    };

    const osThreadAttr_t screen_task_attr = {
        .name = "screen_task",
        .stack_size = SCREEN_STACK_SIZE,
        .priority = osPriorityNormal,
    };
    osThreadNew(screen_task, &screen_cfg, &screen_task_attr);

    logger_task_cfg_t logger_cfg = {
        .inbox_q = ctx.logger_q,
        .outbox_q = ctx.inbox_q,
    };

    const osThreadAttr_t logger_task_attr = {
        .name = "logger_task",
        .stack_size = STACK_SIZE,
        .priority = osPriorityNormal,
    };
    osThreadNew(logger_task, &logger_cfg, &logger_task_attr);

    app_msg_t msg;
    sample_round(&ctx);
    sleep_start(ctx.inbox_q);

    // Lowest priority: runs only when all other tasks are blocked.
    const osThreadAttr_t sleep_task_attr = {
        .name = "sleep_task",
        .stack_size = SLEEP_STACK_SIZE,
        .priority = osPriorityIdle,
    };
    osThreadNew(sleep_task, NULL, &sleep_task_attr);

    for (;;) {
        if (osMessageQueueGet(ctx.inbox_q, &msg, NULL, osWaitForever) == osOK) {
            process_msg(&ctx, &msg);
        }
        if (sleep_take_wakeup()) {
            sample_round(&ctx);
        }
    }
}

static void process_msg(app_ctx_t *ctx, const app_msg_t *msg)
{
    cli_tx_msg_t out;
    logger_msg_t lcmd;

    switch (msg->type) {
        case APP_MSG_WAKEUP:
            break; // only wakes the main loop, see sleep_take_wakeup()

        case APP_MSG_CLI_STATUS:
            lcmd = (logger_msg_t){ .type = LOGGER_CMD_STATUS };
            osMessageQueuePut(ctx->logger_q, &lcmd, 0, 0);
            break;

        case APP_MSG_LOG_STATUS: {
            print_datetime(ctx);

            size_t ram_used = msg->log_status.ring_used;
            size_t ram_free = msg->log_status.ring_capacity - ram_used;
            uint32_t flash_used = msg->log_status.flash_records;
            uint32_t flash_free = msg->log_status.flash_capacity - flash_used;

            snprintf(out.text, sizeof(out.text),
                     "T: %.2f C | P: %.2f hPa | H: %.2f %% | log: %s\r\n"
                     "RAM buf: %u/%u used (%u free) | Flash: %lu/%lu used (%lu free)\r\n",
                     (double)ctx->temp, (double)ctx->press, (double)ctx->hum,
                     ctx->log_enabled ? "ON" : "OFF",
                     (unsigned)ram_used, (unsigned)msg->log_status.ring_capacity, (unsigned)ram_free,
                     (unsigned long)flash_used, (unsigned long)msg->log_status.flash_capacity, (unsigned long)flash_free);
            osMessageQueuePut(ctx->cli_q, &out, 0, 0);
            break;
        }

        case APP_MSG_CLI_LOG_SET:
            if (msg->log_enable && ctx->flash_full) {
                snprintf(out.text, sizeof(out.text), "Cannot enable logging: Flash full (run erase)\r\n");
            } else {
                ctx->log_enabled = msg->log_enable;
                snprintf(out.text, sizeof(out.text), "Logging: %s\r\n", ctx->log_enabled ? "ON" : "OFF");
            }
            osMessageQueuePut(ctx->cli_q, &out, 0, 0);
            break;

        case APP_MSG_CLI_LED_SET:
            sleep_led_enable(msg->led_enable);
            snprintf(out.text, sizeof(out.text), "Sleep LED: %s\r\n", msg->led_enable ? "ON" : "OFF");
            osMessageQueuePut(ctx->cli_q, &out, 0, 0);
            break;

        case APP_MSG_CLI_FLUSH:
            lcmd = (logger_msg_t){ .type = LOGGER_CMD_FLUSH };
            osMessageQueuePut(ctx->logger_q, &lcmd, 0, 0);
            break;

        case APP_MSG_CLI_ERASE:
            lcmd = (logger_msg_t){ .type = LOGGER_CMD_ERASE };
            osMessageQueuePut(ctx->logger_q, &lcmd, 0, 0);
            break;

        case APP_MSG_CLI_DUMP:
            lcmd = (logger_msg_t){
                .type = LOGGER_CMD_DUMP,
                .max_records = msg->dump_count,
            };
            osMessageQueuePut(ctx->logger_q, &lcmd, 0, 0);
            break;

        case APP_MSG_LOG_FULL:
            ctx->flash_full = true;
            ctx->log_enabled = false;
            snprintf(out.text, sizeof(out.text), "WARN: Flash full (%lu/%lu), logging stopped\r\n",
                     (unsigned long)msg->log_status.flash_records,
                     (unsigned long)msg->log_status.flash_capacity);
            osMessageQueuePut(ctx->cli_q, &out, 0, 0);
            break;

        case APP_MSG_LOG_FLUSHED:
            if (msg->log_status.ok) {
                snprintf(out.text, sizeof(out.text), "Flushed %u records (%lu/%lu in Flash)\r\n",
                         (unsigned)msg->log_status.flushed_count,
                         (unsigned long)msg->log_status.flash_records,
                         (unsigned long)msg->log_status.flash_capacity);
            } else {
                snprintf(out.text, sizeof(out.text), "ERR: Flash write failed\r\n");
            }
            osMessageQueuePut(ctx->cli_q, &out, 0, 0);
            break;

        case APP_MSG_LOG_ERASED:
            if (msg->log_status.ok) {
                ctx->flash_full = false;
                snprintf(out.text, sizeof(out.text), "Flash log erased (0/%lu)\r\n",
                         (unsigned long)msg->log_status.flash_capacity);
            } else {
                snprintf(out.text, sizeof(out.text), "ERR: Flash erase failed\r\n");
            }
            osMessageQueuePut(ctx->cli_q, &out, 0, 0);
            break;

        case APP_MSG_LOG_DUMP_BEGIN:
            print_dump_begin(ctx->cli_q, msg->dump_begin.start, msg->dump_begin.total);
            break;

        case APP_MSG_LOG_DUMP_RECORD:
            print_dump_record(ctx->cli_q, msg->dump_record.index, &msg->dump_record.rec);
            break;
    }
}

static void sample_round(app_ctx_t *ctx)
{
    const uint8_t req = 1;
    osMessageQueuePut(ctx->sensor_req_q, &req, 0, osWaitForever);
    osMessageQueuePut(ctx->rtc_req_q, &req, 0, osWaitForever);

    sensor_resp_t sensor = {0};
    ds1307_resp_t rtc = {0};
    osMessageQueueGet(ctx->sensor_reply_q, &sensor, NULL, osWaitForever);
    osMessageQueueGet(ctx->rtc_reply_q, &rtc, NULL, osWaitForever);

    if (sensor.ok) {
        ctx->temp = sensor.temp_c;
        ctx->press = sensor.press_hpa;
        ctx->hum = sensor.hum_pct;
        show_value(ctx, "T", ctx->temp, "C");
        show_value(ctx, "P", ctx->press, "hPa");
        show_value(ctx, "H", ctx->hum, "%");
    }

    ctx->has_datetime = rtc.ok;
    if (rtc.ok) {
        ctx->datetime = rtc.datetime;
    }
    screen_msg_t scr = { .label = "Time" };
    format_datetime(rtc.ok ? &rtc.datetime : NULL, scr.text, sizeof(scr.text));
    osMessageQueuePut(ctx->screen_q, &scr, 0, 0);

    if (sensor.ok && ctx->log_enabled && !ctx->flash_full) {
        logger_msg_t rec = {
            .type = LOGGER_CMD_SAMPLE,
            .timestamp = rtc.ok ? log_timestamp_pack(&rtc.datetime) : LOG_TIMESTAMP_NONE,
            .temp_c = sensor.temp_c,
            .press_hpa = sensor.press_hpa,
            .hum_pct = sensor.hum_pct,
        };
        osMessageQueuePut(ctx->logger_q, &rec, 0, 0);
    }
}

static void show_value(const app_ctx_t *ctx, const char *label, float val, const char *unit)
{
    screen_msg_t scr = { .val = val };
    snprintf(scr.label, sizeof(scr.label), "%s", label);
    snprintf(scr.unit, sizeof(scr.unit), "%s", unit);
    osMessageQueuePut(ctx->screen_q, &scr, 0, 0);
}

static void format_datetime(const ds1307_datetime_t *dt, char *buf, size_t buf_size)
{
    if (dt != NULL) {
        snprintf(buf, buf_size, "%04u-%02u-%02u %02u:%02u:%02u",
                 dt->year, dt->month, dt->date, dt->hour, dt->min, dt->sec);
    } else {
        snprintf(buf, buf_size, "RTC READ FAILED");
    }
}

static void print_datetime(const app_ctx_t *ctx)
{
    cli_tx_msg_t out;
    char time_str[28];

    format_datetime(ctx->has_datetime ? &ctx->datetime : NULL, time_str, sizeof(time_str));
    snprintf(out.text, sizeof(out.text), "Time: %s\r\n", time_str);
    osMessageQueuePut(ctx->cli_q, &out, 0, 0);
}

static void print_dump_begin(osMessageQueueId_t cli_q, uint32_t start, uint32_t total)
{
    cli_tx_msg_t out;

    if (total == 0) {
        snprintf(out.text, sizeof(out.text), "Flash log empty (0 records)\r\n");
    } else {
        snprintf(out.text, sizeof(out.text), "Dumping %lu records (%lu..%lu of %lu):\r\n",
                 (unsigned long)(total - start), (unsigned long)(start + 1), (unsigned long)total, (unsigned long)total);
    }
    osMessageQueuePut(cli_q, &out, 0, osWaitForever);
}

static void print_dump_record(osMessageQueueId_t cli_q, uint32_t index, const log_record_t *rec)
{
    cli_tx_msg_t out;

    ds1307_datetime_t dt;
    char time_str[28] = "no time";
    if (log_timestamp_unpack(rec->timestamp, &dt)) {
        format_datetime(&dt, time_str, sizeof(time_str));
    }

    int16_t t_whole = (int16_t)(rec->temp_c_x100 / 100);
    int16_t t_frac = (int16_t)(rec->temp_c_x100 % 100);
    if (t_frac < 0) {
        t_frac = (int16_t)(-t_frac);
    }

    uint32_t p_whole = rec->press_pa / 100U;
    uint32_t p_frac = rec->press_pa % 100U;
    uint16_t h_whole = (uint16_t)(rec->hum_pct_x100 / 100U);
    uint16_t h_frac = (uint16_t)(rec->hum_pct_x100 % 100U);

    // Records are numbered from 1 for display; index is 0-based.
    snprintf(out.text, sizeof(out.text), "[%lu] %s | T=%d.%02d C | P=%lu.%02lu hPa | H=%u.%02u %%\r\n",
             (unsigned long)(index + 1), time_str,
             (int)t_whole, (int)t_frac,
             (unsigned long)p_whole, (unsigned long)p_frac,
             (unsigned)h_whole, (unsigned)h_frac);
    osMessageQueuePut(cli_q, &out, 0, osWaitForever);
}
