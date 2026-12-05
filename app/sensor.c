#include "app.h"
#include "aht20.h"
#include "drv8833.h"
#include "gpio.h"
#include "i2c.h"

#include <stdio.h>
#include <string.h>

static uint8_t led_state;

#if APP_ALARM_UART_ENABLE
static void send_alarm(const char *text, int length)
{
    uart_tx_frame_t frame = {.port = APP_PORT_USB};
    if (length > 0 && (size_t)length < sizeof(frame.data)) {
        frame.len = (uint8_t)length;
        memcpy(frame.data, text, (size_t)length);
        (void)osMessageQueuePut(UartQueueHandle, &frame, 0U, 0U);
    }
}
#endif
void StartSensorTask(void *argument)
{
    float temperature = 0.0f;
    float humidity = 0.0f;
    float calculated_speed;
    uint8_t speed = 0U;
    uint8_t temperature_alarm;
    uint8_t humidity_alarm;
    uint8_t previous_temperature_alarm = 0U;
    uint8_t motor_pwm_enabled = 1U;
    uint8_t measurement_ready;
    uint8_t retry;
    HAL_StatusTypeDef result;
    app_ui_state_t settings;
    (void)argument;

    for (;;) {
        if (osMutexAcquire(I2CMutexHandle, osWaitForever) != osOK) {
            Error_Handler();
        }
        if (aht20_start_measurement() != HAL_OK) {
            if (osMutexRelease(I2CMutexHandle) != osOK) {
                Error_Handler();
            }
            Error_Handler();
        }
        if (osMutexRelease(I2CMutexHandle) != osOK) {
            Error_Handler();
        }

        osDelay(80U);

        if (osMutexAcquire(I2CMutexHandle, osWaitForever) != osOK) {
            Error_Handler();
        }
        measurement_ready = 0U;
        for (retry = 0U; retry < 10U; retry++) {
            result = aht20_read(&temperature, &humidity);
            if (osMutexRelease(I2CMutexHandle) != osOK) {
                Error_Handler();
            }
            if (result == HAL_OK) {
                measurement_ready = 1U;
                break;
            }
            if (result != HAL_BUSY) {
                Error_Handler();
            }
            if (retry == 9U) {
                break;
            }
            osDelay(10U);
            if (osMutexAcquire(I2CMutexHandle, osWaitForever) != osOK) {
                Error_Handler();
            }
        }
        if (!measurement_ready) {
            app_invalidate_sensor_state();
            osDelay(920U);
            continue;
        }

        settings = app_get_ui_state();
        float threshold = settings.start_temp_x10 / 10.0f;
        temperature_alarm = (uint8_t)(temperature >= threshold);
        humidity_alarm = (uint8_t)(humidity >= settings.humidity_threshold);

        if (temperature_alarm) {
            if (!motor_pwm_enabled) {
                DRV8833_Init();
                motor_pwm_enabled = 1U;
            }
            if (settings.motor_mode == MOTOR_AUTO) {
                calculated_speed = 20.0f +
                    (temperature - threshold) / 0.5f * 5.0f;
                speed = (calculated_speed > 100.0f)
                            ? 100U : (uint8_t)calculated_speed;
            } else {
                speed = settings.manual_speed;
            }
            DRV8833_Forward(speed);
            if (!previous_temperature_alarm &&
                osTimerStart(LEDTimerHandle, 500U) != osOK) {
                Error_Handler();
            }
        } else {
            if (motor_pwm_enabled) {
                DRV8833_Stop();
                motor_pwm_enabled = 0U;
            }
            if (previous_temperature_alarm) {
                if (osTimerStop(LEDTimerHandle) != osOK) {
                    Error_Handler();
                }
                led_state = 0U;
                HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
            }
            speed = 0U;
        }

        app_update_sensor_state(temperature, humidity, speed,
                                temperature_alarm, humidity_alarm);

#if APP_ALARM_UART_ENABLE
        char text[62];
        if (temperature_alarm) {
            char temperature_text[16];
            int16_t rounded_temp = (int16_t)(temperature * 10.0f + 0.5f);
            (void)app_format_temperature(temperature_text, sizeof(temperature_text), rounded_temp);
            int length = snprintf(text, sizeof(text),
                                  "高温警报！温度：%s℃，占空比：%u%%\r\n",
                                  temperature_text, (unsigned int)speed);
            send_alarm(text, length);
        }
        if (humidity_alarm) {
            int length = snprintf(text, sizeof(text), "高湿警报！湿度：%u%%RH\r\n",
                                  (unsigned int)(humidity + 0.5f));
            send_alarm(text, length);
        }
#endif

        previous_temperature_alarm = temperature_alarm;
        osDelay(920U);
    }
}

void LEDCallback01(void *argument)
{
    (void)argument;
    led_state ^= 1U;
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin,
                      led_state ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
