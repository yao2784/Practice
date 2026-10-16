#include "app.h"
#include "aht20.h"
#include "drv8833.h"
#include "gpio.h"
#include "oled.h"
#include "tim.h"

#include <stdio.h>

app_ui_state_t app_ui_state = {
    .page = PAGE_VIEW,
    .param_state = PARAM_SELECT,
    .temperature_threshold = 30.0f,
    .humidity_threshold = 80U,
    .motor_mode = MOTOR_AUTO,
    .manual_speed = 20U
};

typedef char uart_message_size_check[
    (sizeof(uart_message_t) == 64U) ? 1 : -1];

void system_init(void)
{
    HAL_Delay(20U);
    OLED_Init();
    if (aht20_init() != HAL_OK) {
        Error_Handler();
    }

    if (HAL_TIM_Encoder_Start(&htim1, TIM_CHANNEL_ALL) != HAL_OK) {
        Error_Handler();
    }
    __HAL_TIM_SET_COUNTER(&htim1, 0U);
    DRV8833_Init();
    DRV8833_Coast();
}

app_ui_state_t app_get_ui_state(void)
{
    return app_ui_state;
}

void app_update_sensor_state(float temperature, float humidity,
                             uint8_t fan_speed, uint8_t temperature_alarm,
                             uint8_t humidity_alarm)
{
    app_ui_state.temperature = temperature;
    app_ui_state.humidity = humidity;
    app_ui_state.fan_speed = fan_speed;
    app_ui_state.temperature_alarm = temperature_alarm;
    app_ui_state.humidity_alarm = humidity_alarm;
}

int app_format_temperature(char *buffer, size_t capacity, float temperature)
{
    int32_t tenths;
    uint32_t magnitude;

    tenths = (int32_t)(temperature * 10.0f +
                       ((temperature >= 0.0f) ? 0.5f : -0.5f));
    magnitude = (tenths < 0)
                    ? (uint32_t)(-(tenths + 1)) + 1U
                    : (uint32_t)tenths;
    return snprintf(buffer, capacity, "%s%lu.%lu",
                    (tenths < 0) ? "-" : "",
                    (unsigned long)(magnitude / 10U),
                    (unsigned long)(magnitude % 10U));
}
