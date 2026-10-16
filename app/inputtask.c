#include "app.h"
#include "key.h"
#include "main.h"

#define PARAM_COUNT 4U

void StartInputTask(void *argument)
{
    keymessage message;
    int32_t adjustment;
    int32_t value;
    (void)argument;

    for (;;) {
        if (osMessageQueueGet(KeyeventQueueHandle, &message, NULL,
                              osWaitForever) != osOK) {
            Error_Handler();
        }

        if (message.id == 0U &&
            (message.event == KNOB_LEFT || message.event == KNOB_RIGHT)) {
            adjustment = (message.event == KNOB_LEFT)
                             ? -(int32_t)message.steps
                             : (int32_t)message.steps;
            if (app_ui_state.page == PAGE_VIEW) {
                if (app_ui_state.motor_mode == MOTOR_MANUAL) {
                    value = (int32_t)app_ui_state.manual_speed + adjustment;
                    if (value < 20) {
                        value = 20;
                    } else if (value > 100) {
                        value = 100;
                    }
                    app_ui_state.manual_speed = (uint8_t)value;
                }
                continue;
            }
            if (app_ui_state.page != PAGE_PARAM) {
                continue;
            }
            if (app_ui_state.param_state == PARAM_SELECT) {
                value = ((int32_t)app_ui_state.selected + adjustment) %
                        (int32_t)PARAM_COUNT;
                if (value < 0) {
                    value += (int32_t)PARAM_COUNT;
                }
                app_ui_state.selected = (uint8_t)value;
                continue;
            }

            switch (app_ui_state.selected) {
            case 0U:
                app_ui_state.temperature_threshold += 0.5f * (float)adjustment;
                if (app_ui_state.temperature_threshold < 24.0f) {
                    app_ui_state.temperature_threshold = 24.0f;
                } else if (app_ui_state.temperature_threshold > 32.0f) {
                    app_ui_state.temperature_threshold = 32.0f;
                }
                break;
            case 1U:
                value = (int32_t)app_ui_state.humidity_threshold + adjustment;
                if (value < 30) {
                    value = 30;
                } else if (value > 90) {
                    value = 90;
                }
                app_ui_state.humidity_threshold = (uint8_t)value;
                break;
            case 2U:
                if ((adjustment & 1) != 0) {
                    app_ui_state.motor_mode = (app_ui_state.motor_mode == MOTOR_AUTO)
                                              ? MOTOR_MANUAL
                                              : MOTOR_AUTO;
                }
                break;
            case 3U:
                value = (int32_t)app_ui_state.manual_speed + adjustment;
                if (value < 20) {
                    value = 20;
                } else if (value > 100) {
                    value = 100;
                }
                app_ui_state.manual_speed = (uint8_t)value;
                break;
            default:
                break;
            }
            continue;
        }

        if (message.id == 3U && app_ui_state.page == PAGE_PARAM &&
            (message.event == KEY_SHORT || message.event == KEY_LONG)) {
            app_ui_state.param_state = (app_ui_state.param_state == PARAM_SELECT)
                                       ? PARAM_EDIT
                                       : PARAM_SELECT;
        } else if (message.event == KEY_SHORT && message.id == 1U) {
            if (app_ui_state.page == PAGE_VIEW) {
                app_ui_state.page = PAGE_PARAM;
                app_ui_state.param_state = PARAM_SELECT;
            } else {
                app_ui_state.page = PAGE_VIEW;
                app_ui_state.param_state = PARAM_SELECT;
            }
        }
    }
}
