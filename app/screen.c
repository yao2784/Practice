#include "app.h"
#include "gpio.h"
#include "oled.h"

#include <stdio.h>

static uint8_t state_changed(const app_ui_state_t *left,
                             const app_ui_state_t *right)
{
    return (uint8_t)(
        left->page != right->page ||
        left->param_state != right->param_state ||
        left->selected != right->selected ||
        left->temperature_threshold != right->temperature_threshold ||
        left->humidity_threshold != right->humidity_threshold ||
        left->motor_mode != right->motor_mode ||
        left->manual_speed != right->manual_speed ||
        left->temperature != right->temperature ||
        left->humidity != right->humidity ||
        left->fan_speed != right->fan_speed ||
        left->temperature_alarm != right->temperature_alarm ||
        left->humidity_alarm != right->humidity_alarm);
}

void StartScreenTask(void *argument)
{
    app_ui_state_t snapshot;
    app_ui_state_t previous = {0};
    uint8_t previous_valid = 0U;
    uint8_t previous_blink = 0U;
    uint8_t blink;
    char row[32];
    char temperature_text[16];
    (void)argument;

    for (;;) {
        snapshot = app_get_ui_state();
        blink = (uint8_t)((osKernelGetTickCount() / 500U) & 1U);

        if (!previous_valid || state_changed(&snapshot, &previous) ||
            (snapshot.page == PAGE_PARAM &&
             snapshot.param_state == PARAM_EDIT &&
             blink != previous_blink)) {
            OLED_NewFrame();
            if (snapshot.page == PAGE_VIEW) {
                OLED_PrintString(32U, 0U, "智能温控", &font16x16,
                                 OLED_COLOR_NORMAL);
                int formatted_length = app_format_temperature(
                    temperature_text, sizeof(temperature_text),
                    snapshot.temperature);
                if (formatted_length < 0 ||
                    (size_t)formatted_length >= sizeof(temperature_text)) {
                    Error_Handler();
                }
                (void)snprintf(row, sizeof(row), "温度:%s℃", temperature_text);
                OLED_PrintString(0U, 16U, row, &font16x16, OLED_COLOR_NORMAL);
                (void)snprintf(row, sizeof(row), "湿度:%u%%RH",
                               (unsigned int)(snapshot.humidity + 0.5f));
                OLED_PrintString(0U, 32U, row, &font16x16, OLED_COLOR_NORMAL);
                OLED_PrintString(0U, 48U, "风速", &font16x16, OLED_COLOR_NORMAL);
                (void)snprintf(row, sizeof(row), "%u%%",
                               snapshot.motor_mode == MOTOR_MANUAL
                                   ? snapshot.manual_speed
                                   : snapshot.fan_speed);
                OLED_PrintASCIIString(32U, 50U, row, &afont12x6,
                                      OLED_COLOR_NORMAL);
                if (snapshot.temperature_alarm && snapshot.humidity_alarm) {
                    (void)snprintf(row, sizeof(row), "状态:报警");
                } else if (snapshot.temperature_alarm) {
                    (void)snprintf(row, sizeof(row), "状态:高温");
                } else if (snapshot.humidity_alarm) {
                    (void)snprintf(row, sizeof(row), "状态:高湿");
                } else {
                    (void)snprintf(row, sizeof(row), "状态:正常");
                }
                OLED_PrintString(56U, 48U, row, &font16x16, OLED_COLOR_NORMAL);
            } else {
                int formatted_length = app_format_temperature(
                    temperature_text, sizeof(temperature_text),
                    snapshot.temperature_threshold);
                if (formatted_length < 0 ||
                    (size_t)formatted_length >= sizeof(temperature_text)) {
                    Error_Handler();
                }
                (void)snprintf(row, sizeof(row), "温度阈值:%s℃",
                               temperature_text);
                OLED_PrintString(0U, 0U, row, &font16x16, OLED_COLOR_NORMAL);
                (void)snprintf(row, sizeof(row), "湿度阈值:%u%%RH",
                               snapshot.humidity_threshold);
                OLED_PrintString(0U, 16U, row, &font16x16, OLED_COLOR_NORMAL);
                (void)snprintf(row, sizeof(row), "电机模式:%s",
                               snapshot.motor_mode == MOTOR_AUTO ? "自动" : "手动");
                OLED_PrintString(0U, 32U, row, &font16x16, OLED_COLOR_NORMAL);
                (void)snprintf(row, sizeof(row), "风扇风速:%u", snapshot.manual_speed);
                OLED_PrintString(0U, 48U, row, &font16x16, OLED_COLOR_NORMAL);
                if (snapshot.param_state == PARAM_SELECT || !blink) {
                    OLED_DrawLine(0U, (uint8_t)(snapshot.selected * 16U + 15U),
                                  127U, (uint8_t)(snapshot.selected * 16U + 15U),
                                  OLED_COLOR_NORMAL);
                }
            }

            if (osMutexAcquire(I2CMutexHandle, osWaitForever) == osOK) {
                OLED_ShowFrame();
                if (osMutexRelease(I2CMutexHandle) != osOK) {
                    Error_Handler();
                }
            } else {
                Error_Handler();
            }
            previous = snapshot;
            previous_valid = 1U;
            previous_blink = blink;
        }
        osDelay(10U);
    }
}
