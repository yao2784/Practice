#include "app.h"
#include "aht20.h"
#include "drv8833.h"
#include "gpio.h"
#include "i2c.h"

#include <stdio.h>
#include <string.h>

static uint8_t led_state;

static void send_alarm(const char *text, size_t len)
{
#if (APP_ALARM_UART_ENABLE != 0)
    uart_tx_frame_t frame = {0};

    if (len >= sizeof(frame.data)) {
        Error_Handler();
    }
    frame.len = (uint16_t)len;
    memcpy(frame.data, text, len);
    if (osMessageQueuePut(UartQueueHandle, &frame, 0U,
                          osWaitForever) != osOK) {
        Error_Handler();
    }
#else
    (void)text;
    (void)len;
#endif
}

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
    char text[62];
    char temperature_text[16];
    int length;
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
            osDelay(920U);
            continue;
        }

        settings = app_get_ui_state();
        temperature_alarm = (uint8_t)(temperature >= settings.temperature_threshold);
        humidity_alarm = (uint8_t)(humidity >= settings.humidity_threshold);

        if (temperature_alarm) {
            if (!motor_pwm_enabled) {
                DRV8833_Init();
                motor_pwm_enabled = 1U;
            }
            if (settings.motor_mode == MOTOR_AUTO) {
                calculated_speed = 20.0f +
                    (temperature - settings.temperature_threshold) / 0.5f * 5.0f;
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

        if (temperature_alarm) {
            length = app_format_temperature(temperature_text,
                                            sizeof(temperature_text),
                                            temperature);
            if (length < 0 || (size_t)length >= sizeof(temperature_text)) {
                Error_Handler();
            }
            length = snprintf(text, sizeof(text),
                              "高温警报！温度：%s℃，风扇转速：%u%%\r\n",
                              temperature_text, (unsigned int)speed);
            if (length < 0 || (size_t)length >= sizeof(text)) {
                Error_Handler();
            }
            send_alarm(text, (size_t)length);
        }
        if (humidity_alarm) {
            length = snprintf(text, sizeof(text),
                              "高湿警报！湿度：%u%%RH\r\n",
                              (unsigned int)(humidity + 0.5f));
            if (length < 0 || (size_t)length >= sizeof(text)) {
                Error_Handler();
            }
            send_alarm(text, (size_t)length);
        }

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
