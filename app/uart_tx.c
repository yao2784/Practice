#include "app.h"
#include "usart.h"

#define UART_TX_TIMEOUT_MS 40U

static void send_reply(uart_tx_frame_t *frame, uint8_t command, uint8_t length)
{
    frame->len = length;
    frame->data[0] = UART_FRAME_HEAD;
    frame->data[1] = length;
    frame->data[2] = command;
    frame->data[length - 1U] = uart_checksum(frame->data, length - 1U);

    /* 回复保留请求的入口。发送队列满时直接返回，让客户端按超时规则重同步。 */
    (void)osMessageQueuePut(UartQueueHandle, frame, 0U, 0U);
}

void app_uart_send_error(const uart_request_t *request, uart_result_t error)
{
    uart_tx_frame_t frame = {.port = request->port};
    uart_put_u16(&frame.data[3], request->seq);
    frame.data[5] = request->command;
    frame.data[6] = (uint8_t)error;
    send_reply(&frame, UART_CMD_ERROR, 8U);
}

static void send_status(uart_tx_frame_t *frame)
{
    app_snapshot_t snapshot = app_get_snapshot();
    uint8_t *data = frame->data;
    data[5] = UART_RESULT_OK;
    data[6] = 1U;
    data[7] = snapshot.flags;
    uart_put_u16(&data[8], (uint16_t)snapshot.temp_x10);
    data[10] = snapshot.humidity;
    uart_put_u16(&data[11], snapshot.ui.start_temp_x10);
    data[13] = snapshot.ui.humidity_threshold;
    data[14] = (uint8_t)snapshot.ui.motor_mode;
    data[15] = snapshot.ui.manual_speed;
    data[16] = snapshot.output_pwm;
    uart_put_u16(&data[17], snapshot.rpm);
    data[19] = (uint8_t)snapshot.fan_state;
    uart_put_u16(&data[20], snapshot.config_rev);
    uart_put_u16(&data[22], snapshot.sample_age_ms);
    send_reply(frame, UART_CMD_STATUS, 25U);
}

void app_uart_reply(const uart_request_t *request)
{
    uart_tx_frame_t frame = {.port = request->port};
    if (request->command == UART_CMD_READ) {
        uart_put_u16(&frame.data[3], request->seq);
        send_status(&frame);
        return;
    }

    app_write_result_t result = app_write_param(request->pid, request->value);
    uart_put_u16(&frame.data[3], request->seq);
    frame.data[5] = request->pid;
    frame.data[6] = (uint8_t)result.result;
    uart_put_u16(&frame.data[7], result.value);
    uart_put_u16(&frame.data[9], result.revision);
    send_reply(&frame, UART_CMD_WRITE_ACK, 12U);
}

void StartUartTask(void *argument)
{
    uart_tx_frame_t frame;
    (void)argument;

    for (;;) {
        if (osMessageQueueGet(UartQueueHandle, &frame, NULL, osWaitForever) != osOK) {
            Error_Handler();
        }
        if (frame.len == 0U || frame.len > sizeof(frame.data) || frame.port >= APP_PORT_COUNT) {
            continue;
        }
        UART_HandleTypeDef *uart = frame.port == APP_PORT_USB ? &huart2 : &huart3;
        /* 低优先级发送任务有明确的截止时间，发送失败不会打断温控。 */
        (void)HAL_UART_Transmit(uart, frame.data, frame.len, UART_TX_TIMEOUT_MS);
    }
}
