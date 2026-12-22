#pragma once

#include "main.h"

extern I2C_HandleTypeDef hi2c1;
extern UART_HandleTypeDef huart1;
extern TIM_HandleTypeDef htim11;

#define I2C_BUS      (&hi2c1)
#define UART_CONSOLE (&huart1)
#define WAKEUP_TIMER (&htim11)

#define BME_I2C_ADDR 0x76
#define OLED_I2C_ADDR 0x3C
#define RTC_I2C_ARRD 0x68
#define RTC_INIT_TIMEOUT_MS 15000

// On-board LED, output set up in CubeMX: on while the MCU is awake, off during sleep.
// SLEEP_LED_ENABLED is the state after power-up, the "led on|off" command changes it.
#define SLEEP_LED_ENABLED 0
#define SLEEP_LED_PORT    GPIOC
#define SLEEP_LED_PIN     GPIO_PIN_13
#define SLEEP_LED_ON      GPIO_PIN_RESET // active low
#define SLEEP_LED_OFF     GPIO_PIN_SET
