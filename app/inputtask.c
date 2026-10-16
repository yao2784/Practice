#include "app.h"
#include "key.h"
#include "main.h"

#define PARAM_COUNT 4U

static void send_ack(uint8_t pid, uint8_t result)
{
    uart_tx_frame_t frame;
    uint8_t i;
    uint8_t sum = 0U;

    frame.len = 6U;
    frame.data[0] = 0xAAU;
    frame.data[1] = (uint8_t)frame.len;
    frame.data[2] = 0x01U;
    frame.data[3] = pid;
    frame.data[4] = result;
    for (i = 0U; i < 5U; i++) {
        sum = (uint8_t)(sum + frame.data[i]);
    }
    frame.data[5] = sum;
    if (osMessageQueuePut(UartQueueHandle, &frame, 0U,
                          osWaitForever) != osOK) {
        Error_Handler();
    }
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
                if (value < 20) {
                    value = 20;
                } else if (value > 100) {
                    value = 100;
                }
                (void)app_write_param(3U, (uint16_t)value);
            }
            return;
        }
        if (app_ui_state.page != PAGE_PARAM) {
            return;
        }
        if (app_ui_state.param_state == PARAM_SELECT) {
            value = ((int32_t)app_ui_state.selected + adjustment) %
                    (int32_t)PARAM_COUNT;
            if (value < 0) {
                value += (int32_t)PARAM_COUNT;
            }
            app_ui_state.selected = (uint8_t)value;
            return;
        }

        switch (app_ui_state.selected) {
        case 0U:
            value = (int32_t)(app_ui_state.temperature_threshold * 10.0f +
                              0.5f) + adjustment * 5;
            if (value < 240) {
                value = 240;
            } else if (value > 280) {
                value = 280;
            }
            (void)app_write_param(0U, (uint16_t)value);
            break;
        case 1U:
            value = (int32_t)app_ui_state.humidity_threshold + adjustment;
            if (value < 30) {
                value = 30;
            } else if (value > 75) {
                value = 75;
            }
            (void)app_write_param(1U, (uint16_t)value);
            break;
        case 2U:
            if ((adjustment & 1) != 0) {
                value = (app_ui_state.motor_mode == MOTOR_AUTO)
                            ? MOTOR_MANUAL : MOTOR_AUTO;
                (void)app_write_param(2U, (uint16_t)value);
            }
            break;
        case 3U:
            value = (int32_t)app_ui_state.manual_speed + adjustment;
            if (value < 20) {
                value = 20;
            } else if (value > 100) {
                value = 100;
            }
            (void)app_write_param(3U, (uint16_t)value);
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
    param_cmd_t cmd;
    osStatus_t status;
    uint32_t flags;
    (void)argument;

    for (;;) {
        flags = osThreadFlagsWait(FLAG_KEY | FLAG_UART, osFlagsWaitAny,
                                  osWaitForever);
        if ((int32_t)flags < 0) {
            Error_Handler();
        }

        while ((status = osMessageQueueGet(ParamcmdQueueHandle, &cmd,
                                           NULL, 0U)) == osOK) {
            uint8_t result = (uint8_t)!app_write_param(cmd.pid, cmd.value);
            send_ack(cmd.pid, result);
        }
        if (status != osErrorResource) {
            Error_Handler();
        }
        while ((status = osMessageQueueGet(KeyeventQueueHandle, &key,
                                           NULL, 0U)) == osOK) {
            handle_key(&key);
        }
        if (status != osErrorResource) {
            Error_Handler();
        }
    }
}
