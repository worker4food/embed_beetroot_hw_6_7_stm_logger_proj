#pragma once

#include "stm32f4xx_hal.h"
#include "cmsis_os.h"

#define CLI_TX_MSG_MAX_LEN 128

typedef struct {
    char text[CLI_TX_MSG_MAX_LEN];
} cli_tx_msg_t;

typedef struct {
    UART_HandleTypeDef *huart;
    osMessageQueueId_t cmd_queue;
    osMessageQueueId_t out_queue;
} cli_console_cfg_t;

void cli_console_task(void *argument);
