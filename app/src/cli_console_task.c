#include "cli_console_task.h"
#include "app_msg.h"
#include "FreeRTOS.h"
#include "FreeRTOS_CLI.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define CLI_CMD_MAX_LEN   64
#define CLI_OUT_MAX_LEN   256
#define CLI_DUMP_DEFAULT  10
#define CLI_RX_QUEUE_LEN  64

#define CLI_TAG_STATUS    "@STATUS"
#define CLI_TAG_LOG_ON    "@LOG_ON"
#define CLI_TAG_LOG_OFF   "@LOG_OFF"
#define CLI_TAG_LED_ON    "@LED_ON"
#define CLI_TAG_LED_OFF   "@LED_OFF"
#define CLI_TAG_FLUSH     "@FLUSH"
#define CLI_TAG_ERASE     "@ERASE"
#define CLI_TAG_DUMP      "@DUMP:"

static UART_HandleTypeDef *rx_huart;
static osMessageQueueId_t rx_q;      // received characters, ISR -> cli_console_task
static osMessageQueueId_t rx_wake_q; // the queue cli_console_task sleeps on
static uint8_t rx_ch;

static bool start_rx(const cli_console_cfg_t *cfg);
static BaseType_t cmd_status(char *write_buf, size_t write_buf_len, const char *);
static BaseType_t cmd_log(char *write_buf, size_t write_buf_len, const char *cmd_str);
static BaseType_t cmd_led(char *write_buf, size_t write_buf_len, const char *cmd_str);
static BaseType_t cmd_flush(char *write_buf, size_t write_buf_len, const char *);
static BaseType_t cmd_erase(char *write_buf, size_t write_buf_len, const char *);
static BaseType_t cmd_dump(char *write_buf, size_t write_buf_len, const char *cmd_str);
static bool try_dispatch_cmd(osMessageQueueId_t cmd_queue, const char *out_buf);

void cli_console_task(void *argument)
{
    const cli_console_cfg_t *cfg = (const cli_console_cfg_t *)argument;
    if (cfg == NULL || cfg->huart == NULL || cfg->cmd_queue == NULL || cfg->out_queue == NULL) {
        osThreadExit();
        return;
    }

    const CLI_Command_Definition_t cli_cmd_status = {
        "status",
        "status: Show current sensor readings and buffer usage\r\n",
        cmd_status,
        0
    };

    const CLI_Command_Definition_t cli_cmd_log = {
        "log",
        "log <on|off>: Enable or disable periodic Flash logging\r\n",
        cmd_log,
        1
    };

    const CLI_Command_Definition_t cli_cmd_led = {
        "led",
        "led <on|off>: Enable or disable the sleep LED (on = MCU awake)\r\n",
        cmd_led,
        1
    };

    const CLI_Command_Definition_t cli_cmd_flush = {
        "flush",
        "flush: Flush RAM log buffer to Flash\r\n",
        cmd_flush,
        0
    };

    const CLI_Command_Definition_t cli_cmd_erase = {
        "erase",
        "erase: Erase Flash log sector\r\n",
        cmd_erase,
        0
    };

    const CLI_Command_Definition_t cli_cmd_dump = {
        "dump",
        "dump [count|all]: Print last <count> (default 10) or all Flash records\r\n",
        cmd_dump,
        -1
    };

    FreeRTOS_CLIRegisterCommand(&cli_cmd_status);
    FreeRTOS_CLIRegisterCommand(&cli_cmd_log);
    FreeRTOS_CLIRegisterCommand(&cli_cmd_led);
    FreeRTOS_CLIRegisterCommand(&cli_cmd_flush);
    FreeRTOS_CLIRegisterCommand(&cli_cmd_erase);
    FreeRTOS_CLIRegisterCommand(&cli_cmd_dump);

    char cmd_buf[CLI_CMD_MAX_LEN] = {0};
    char out_buf[CLI_OUT_MAX_LEN] = {0};
    cli_tx_msg_t tx_msg;
    uint8_t idx = 0;
    uint8_t ch = 0;

    if (!start_rx(cfg)) {
        osThreadExit();
        return;
    }

    HAL_UART_Transmit(cfg->huart, (uint8_t *)"\r\n> ", 4, HAL_MAX_DELAY);

    for (;;) {
        if (osMessageQueueGet(cfg->out_queue, &tx_msg, NULL, osWaitForever) != osOK) {
            continue;
        }

        // Empty text: the ISR only signals that there are characters in rx_q.
        if (tx_msg.text[0] != '\0') {
            HAL_UART_Transmit(cfg->huart, (uint8_t *)"\r\033[K", 4, HAL_MAX_DELAY);
            HAL_UART_Transmit(cfg->huart, (uint8_t *)tx_msg.text, (uint16_t)strlen(tx_msg.text), HAL_MAX_DELAY);
            HAL_UART_Transmit(cfg->huart, (uint8_t *)"> ", 2, HAL_MAX_DELAY);
            if (idx > 0) {
                HAL_UART_Transmit(cfg->huart, (uint8_t *)cmd_buf, idx, HAL_MAX_DELAY);
            }
        }

        while (osMessageQueueGet(rx_q, &ch, NULL, 0) == osOK) {
            if (ch == '\r' || ch == '\n') {
                HAL_UART_Transmit(cfg->huart, (uint8_t *)"\r\n", 2, HAL_MAX_DELAY);
                if (idx > 0) {
                    cmd_buf[idx] = '\0';
                    BaseType_t more_data;
                    do {
                        out_buf[0] = '\0';
                        more_data = FreeRTOS_CLIProcessCommand(cmd_buf, out_buf, sizeof(out_buf));
                        if (!try_dispatch_cmd(cfg->cmd_queue, out_buf) && out_buf[0] != '\0') {
                            HAL_UART_Transmit(cfg->huart, (uint8_t *)out_buf, (uint16_t)strlen(out_buf), HAL_MAX_DELAY);
                        }
                    } while (more_data != pdFALSE);
                    idx = 0;
                }
                HAL_UART_Transmit(cfg->huart, (uint8_t *)"> ", 2, HAL_MAX_DELAY);
            } else if ((ch == '\b' || ch == 0x7F) && idx > 0) {
                idx--;
                HAL_UART_Transmit(cfg->huart, (uint8_t *)"\b \b", 3, HAL_MAX_DELAY);
            } else if (ch >= 0x20 && ch <= 0x7E && idx < (CLI_CMD_MAX_LEN - 1)) {
                cmd_buf[idx++] = (char)ch;
                HAL_UART_Transmit(cfg->huart, &ch, 1, HAL_MAX_DELAY);
            }
        }
    }
}

static bool start_rx(const cli_console_cfg_t *cfg)
{
    rx_huart = cfg->huart;
    rx_wake_q = cfg->out_queue;
    rx_q = osMessageQueueNew(CLI_RX_QUEUE_LEN, sizeof(uint8_t), NULL);
    if (rx_q == NULL) {
        return false;
    }

    __HAL_UART_CLEAR_OREFLAG(rx_huart); // characters received before this point
    return HAL_UART_Receive_IT(rx_huart, &rx_ch, 1) == HAL_OK;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    static const cli_tx_msg_t wake_msg = {0};

    if (huart != rx_huart) {
        return;
    }

    // One wake-up is enough until the task has emptied rx_q. If rx_wake_q is full,
    // the task is awake anyway and reads rx_q after the next message.
    bool was_empty = (osMessageQueueGetCount(rx_q) == 0);
    osMessageQueuePut(rx_q, &rx_ch, 0, 0);
    if (was_empty) {
        osMessageQueuePut(rx_wake_q, &wake_msg, 0, 0);
    }

    HAL_UART_Receive_IT(huart, &rx_ch, 1);
}

// The HAL stops reception on overrun (e.g. while Flash erase stalls the CPU): start it again.
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == rx_huart) {
        __HAL_UART_CLEAR_OREFLAG(huart);
        HAL_UART_Receive_IT(huart, &rx_ch, 1);
    }
}

static bool try_dispatch_cmd(osMessageQueueId_t cmd_queue, const char *out_buf)
{
    app_msg_t msg = {0};
    const size_t dump_tag_len = strlen(CLI_TAG_DUMP);

    if (strcmp(out_buf, CLI_TAG_STATUS) == 0) {
        msg.type = APP_MSG_CLI_STATUS;
    } else if (strcmp(out_buf, CLI_TAG_LOG_ON) == 0) {
        msg.type = APP_MSG_CLI_LOG_SET;
        msg.log_enable = true;
    } else if (strcmp(out_buf, CLI_TAG_LOG_OFF) == 0) {
        msg.type = APP_MSG_CLI_LOG_SET;
        msg.log_enable = false;
    } else if (strcmp(out_buf, CLI_TAG_LED_ON) == 0) {
        msg.type = APP_MSG_CLI_LED_SET;
        msg.led_enable = true;
    } else if (strcmp(out_buf, CLI_TAG_LED_OFF) == 0) {
        msg.type = APP_MSG_CLI_LED_SET;
        msg.led_enable = false;
    } else if (strcmp(out_buf, CLI_TAG_FLUSH) == 0) {
        msg.type = APP_MSG_CLI_FLUSH;
    } else if (strcmp(out_buf, CLI_TAG_ERASE) == 0) {
        msg.type = APP_MSG_CLI_ERASE;
    } else if (strncmp(out_buf, CLI_TAG_DUMP, dump_tag_len) == 0) {
        msg.type = APP_MSG_CLI_DUMP;
        msg.dump_count = (uint32_t)strtoul(out_buf + dump_tag_len, NULL, 10);
    } else {
        return false;
    }

    osMessageQueuePut(cmd_queue, &msg, 0, 0);
    return true;
}

static BaseType_t cmd_status(char *write_buf, size_t write_buf_len, const char *)
{
    snprintf(write_buf, write_buf_len, CLI_TAG_STATUS);
    return pdFALSE;
}

static BaseType_t cmd_log(char *write_buf, size_t write_buf_len, const char *cmd_str)
{
    BaseType_t param_len = 0;
    const char *param = FreeRTOS_CLIGetParameter(cmd_str, 1, &param_len);

    if (param != NULL) {
        if (param_len == 2 && strncmp(param, "on", 2) == 0) {
            snprintf(write_buf, write_buf_len, CLI_TAG_LOG_ON);
        } else if (param_len == 3 && strncmp(param, "off", 3) == 0) {
            snprintf(write_buf, write_buf_len, CLI_TAG_LOG_OFF);
        } else {
            snprintf(write_buf, write_buf_len, "Usage: log on|off\r\n");
        }
    } else {
        snprintf(write_buf, write_buf_len, "Usage: log on|off\r\n");
    }

    return pdFALSE;
}

static BaseType_t cmd_led(char *write_buf, size_t write_buf_len, const char *cmd_str)
{
    BaseType_t param_len = 0;
    const char *param = FreeRTOS_CLIGetParameter(cmd_str, 1, &param_len);

    if (param != NULL && param_len == 2 && strncmp(param, "on", 2) == 0) {
        snprintf(write_buf, write_buf_len, CLI_TAG_LED_ON);
    } else if (param != NULL && param_len == 3 && strncmp(param, "off", 3) == 0) {
        snprintf(write_buf, write_buf_len, CLI_TAG_LED_OFF);
    } else {
        snprintf(write_buf, write_buf_len, "Usage: led on|off\r\n");
    }

    return pdFALSE;
}

static BaseType_t cmd_flush(char *write_buf, size_t write_buf_len, const char *)
{
    snprintf(write_buf, write_buf_len, CLI_TAG_FLUSH);
    return pdFALSE;
}

static BaseType_t cmd_erase(char *write_buf, size_t write_buf_len, const char *)
{
    snprintf(write_buf, write_buf_len, CLI_TAG_ERASE);
    return pdFALSE;
}

static BaseType_t cmd_dump(char *write_buf, size_t write_buf_len, const char *cmd_str)
{
    BaseType_t param_len = 0;
    const char *param = FreeRTOS_CLIGetParameter(cmd_str, 1, &param_len);

    if (param == NULL) {
        snprintf(write_buf, write_buf_len, CLI_TAG_DUMP "%u", CLI_DUMP_DEFAULT);
        return pdFALSE;
    }

    if (param_len == 3 && strncmp(param, "all", 3) == 0) {
        snprintf(write_buf, write_buf_len, CLI_TAG_DUMP "0");
        return pdFALSE;
    }

    char *end_ptr = NULL;
    unsigned long count = strtoul(param, &end_ptr, 10);
    if (end_ptr != param + param_len || count == 0) {
        snprintf(write_buf, write_buf_len, "Usage: dump [count|all]\r\n");
        return pdFALSE;
    }

    snprintf(write_buf, write_buf_len, CLI_TAG_DUMP "%lu", count);
    return pdFALSE;
}
