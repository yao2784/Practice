#include "app.h"
#include "key.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"

static uint16_t bounded_value(int32_t value, int32_t minimum, int32_t maximum)
{
    if (value < minimum) {
        return (uint16_t)minimum;
    }
    if (value > maximum) {
        return (uint16_t)maximum;
    }
    return (uint16_t)value;
}

static void handle_key(const keymessage *message)
{
    int32_t adjustment;
    int32_t value;

    if (message->id == 0U &&
        (message->event == KNOB_LEFT || message->event == KNOB_RIGHT)) {
        adjustment = (message->event == KNOB_LEFT)
                         ? -(int32_t)message->steps
                         : (int32_t)message->steps;
        if (app_ui_state.page == PAGE_VIEW) {
            if (app_ui_state.motor_mode == MOTOR_MANUAL) {
                value = (int32_t)app_ui_state.manual_speed + adjustment;
                (void)app_write_param(UART_PID_MANUAL_PWM,
                    bounded_value(value, APP_MANUAL_PWM_MIN, APP_MANUAL_PWM_MAX));
            }
            return;
        }
        if (app_ui_state.page != PAGE_PARAM) {
            return;
        }
        if (app_ui_state.param_state == PARAM_SELECT) {
            value = ((int32_t)app_ui_state.selected + adjustment) %
                    (int32_t)SETTING_COUNT;
            if (value < 0) {
                value += (int32_t)SETTING_COUNT;
            }
            app_ui_state.selected = (uint8_t)value;
            return;
        }

        switch (app_ui_state.selected) {
        case SETTING_START_TEMP:
            value = (int32_t)app_ui_state.start_temp_x10 + adjustment * APP_START_TEMP_STEP_X10;
            (void)app_write_param(UART_PID_START_TEMP,
                bounded_value(value, APP_START_TEMP_MIN_X10, APP_START_TEMP_MAX_X10));
            break;
        case SETTING_MODE:
            if (adjustment % 2 != 0) {
                value = app_ui_state.motor_mode == MOTOR_AUTO ? MOTOR_MANUAL : MOTOR_AUTO;
                (void)app_write_param(UART_PID_MODE, (uint16_t)value);
            }
            break;
        case SETTING_MANUAL_PWM:
            value = (int32_t)app_ui_state.manual_speed + adjustment;
            (void)app_write_param(UART_PID_MANUAL_PWM,
                bounded_value(value, APP_MANUAL_PWM_MIN, APP_MANUAL_PWM_MAX));
            break;
        case SETTING_HUMIDITY:
            value = (int32_t)app_ui_state.humidity_threshold + adjustment;
            (void)app_write_param(UART_PID_HUMIDITY_LIMIT,
                bounded_value(value, APP_HUMIDITY_MIN, APP_HUMIDITY_MAX));
            break;
        default:
            break;
        }
        return;
    }

    if (message->id == 3U && app_ui_state.page == PAGE_PARAM &&
        (message->event == KEY_SHORT || message->event == KEY_LONG)) {
        app_ui_state.param_state = (app_ui_state.param_state == PARAM_SELECT)
                                       ? PARAM_EDIT
                                       : PARAM_SELECT;
    } else if (message->event == KEY_SHORT && message->id == 1U) {
        if (app_ui_state.page == PAGE_VIEW) {
            app_ui_state.page = PAGE_PARAM;
            app_ui_state.param_state = PARAM_SELECT;
        } else {
            app_ui_state.page = PAGE_VIEW;
            app_ui_state.param_state = PARAM_SELECT;
        }
    }
}

void StartInputTask(void *argument)
{
    keymessage key;
    uart_request_t request;
    uint32_t flags;
    (void)argument;

    for (;;) {
        flags = osThreadFlagsWait(FLAG_KEY | FLAG_UART, osFlagsWaitAny,
                                  osWaitForever);
        if ((int32_t)flags < 0) {
            Error_Handler();
        }

        /* 按键先取出，连续串口请求也不会阻塞本地旋钮。 */
        while (osMessageQueueGet(KeyeventQueueHandle, &key, NULL, 0U) == osOK) {
            taskENTER_CRITICAL();
            handle_key(&key);
            taskEXIT_CRITICAL();
        }
        while (osMessageQueueGet(ParamcmdQueueHandle, &request, NULL, 0U) == osOK) {
            app_uart_reply(&request);
        }
    }
}
