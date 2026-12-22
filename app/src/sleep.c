#include "sleep.h"
#include "app_msg.h"
#include "hw_config.h"

// WAKEUP_TIMER is set up in CubeMX: 1 s period, channel 1 = output compare without output,
// interrupt enabled. The compare interrupt is used because HAL_TIM_PeriodElapsedCallback()
// is already taken by the HAL tick in main.c.

static osMessageQueueId_t wakeup_q;
static volatile bool wakeup_due;
static volatile bool led_enabled = SLEEP_LED_ENABLED;

static void led_set(bool on);

void sleep_start(osMessageQueueId_t inbox_q)
{
    wakeup_q = inbox_q;

    // Fire at the end of the period, so that the first wake-up comes after a full second.
    __HAL_TIM_SET_COMPARE(WAKEUP_TIMER, TIM_CHANNEL_1, __HAL_TIM_GET_AUTORELOAD(WAKEUP_TIMER));
    __HAL_TIM_SET_COUNTER(WAKEUP_TIMER, 0);
    __HAL_TIM_CLEAR_FLAG(WAKEUP_TIMER, TIM_FLAG_CC1);
    if (HAL_TIM_OC_Start_IT(WAKEUP_TIMER, TIM_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }
}

bool sleep_take_wakeup(void)
{
    if (!wakeup_due) {
        return false;
    }
    wakeup_due = false;
    return true;
}

void sleep_led_enable(bool enable)
{
    led_enabled = enable;
    led_set(true); // the MCU is awake now
}

void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == WAKEUP_TIMER) {
        const app_msg_t msg = { .type = APP_MSG_WAKEUP };

        wakeup_due = true;
        osMessageQueuePut(wakeup_q, &msg, 0, 0);
    }
}

void sleep_task(void *)
{
    for (;;) {
        // With interrupts masked, a pending one still ends WFI, but its handler runs only after
        // __enable_irq(). So no other task can start while the ticks are stopped.
        __disable_irq();
        HAL_SuspendTick();                         // HAL tick (TIM1)
        SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; // FreeRTOS tick, the HAL has no function for it

        led_set(false);
        HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON, PWR_SLEEPENTRY_WFI);
        led_set(true);

        SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
        HAL_ResumeTick();
        __enable_irq();
        __ISB(); // let the pending handler run before interrupts are masked again
    }
}

static void led_set(bool on)
{
    HAL_GPIO_WritePin(SLEEP_LED_PORT, SLEEP_LED_PIN, (on && led_enabled) ? SLEEP_LED_ON : SLEEP_LED_OFF);
}
