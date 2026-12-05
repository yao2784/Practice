#include "app.h"
#include "usart.h"

#define RX_RING_SIZE 128U
#define RX_RING_MASK (RX_RING_SIZE - 1U)
#define RX_RESET_BIT 0x100U
#define RX_BATCH_SIZE UART_FRAME_MAX

typedef struct {
    uart_parser_t parser;
    /* 每路只有自己的 USART 中断写入，接收任务是唯一读者。 */
    volatile uint16_t ring[RX_RING_SIZE];
    volatile uint8_t write_index;
    volatile uint8_t read_index;
    uint32_t last_byte_ms;
    bool reset_pending;
} uart_rx_port_t;

static uart_rx_port_t rx_ports[APP_PORT_COUNT];
static osThreadId_t rx_task;

static void handle_frame(uart_rx_port_t *receiver, app_uart_port_t port)
{
    uart_request_t request = {0};
    uart_result_t error;
    uart_decode_t outcome = uart_decode_request(receiver->parser.frame, &request, &error);
    request.port = (uint8_t)port;

    if (outcome == UART_DECODE_ERROR) {
        app_uart_send_error(&request, error);
    } else if (outcome == UART_DECODE_REQUEST) {
        if (osMessageQueuePut(ParamcmdQueueHandle, &request, 0U, 0U) == osOK) {
            (void)osThreadFlagsSet(InputTaskHandle, FLAG_UART);
        } else {
            app_uart_send_error(&request, UART_RESULT_BUSY);
        }
    }
}

void StartUartRxTask(void *argument)
{
    (void)argument;
    rx_task = osThreadGetId();
    __HAL_UART_CLEAR_OREFLAG(&huart2);
    __HAL_UART_CLEAR_OREFLAG(&huart3);
    __HAL_UART_ENABLE_IT(&huart2, UART_IT_ERR);
    __HAL_UART_ENABLE_IT(&huart3, UART_IT_ERR);
    __HAL_UART_ENABLE_IT(&huart2, UART_IT_RXNE);
    __HAL_UART_ENABLE_IT(&huart3, UART_IT_RXNE);

    for (;;) {
        (void)osThreadFlagsWait(FLAG_RX, osFlagsWaitAny, osWaitForever);
        bool have_data;
        do {
            have_data = false;
            for (app_uart_port_t port = APP_PORT_USB; port < APP_PORT_COUNT; ++port) {
                uart_rx_port_t *receiver = &rx_ports[port];
                for (uint8_t count = 0U; count < RX_BATCH_SIZE; ++count) {
                    uint8_t index = receiver->read_index;
                    if (index == receiver->write_index) {
                        break;
                    }
                    uint16_t item = receiver->ring[index];
                    receiver->read_index = (uint8_t)((index + 1U) & RX_RING_MASK);
                    if (uart_parser_feed(&receiver->parser, (uint8_t)item,
                                         (item & RX_RESET_BIT) != 0U)) {
                        handle_frame(receiver, port);
                    }
                }
                have_data |= receiver->read_index != receiver->write_index;
            }
            if (have_data) {
                osThreadYield();
            }
        } while (have_data);
    }
}

bool app_uart_rx_irq(UART_HandleTypeDef *uart)
{
    if (rx_task == NULL) {
        return false;
    }
    uart_rx_port_t *receiver = &rx_ports[uart == &huart2 ? APP_PORT_USB : APP_PORT_BLE];
    uint32_t status = uart->Instance->SR;
    uint32_t errors = status & (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE);
    if ((status & USART_SR_RXNE) == 0U && errors == 0U) {
        return true;
    }

    /* 先读 SR 再读 DR，清除 F1 的接收错误。错误或溢出后，下个字节重新找帧头。 */
    uint8_t byte = (uint8_t)uart->Instance->DR;
    uint8_t index = receiver->write_index;
    uint8_t next = (uint8_t)((index + 1U) & RX_RING_MASK);
    uint8_t read_index = receiver->read_index;
    if (errors != 0U || next == read_index) {
        receiver->reset_pending = true;
        return true;
    }

    /* 在字节到达时记录间隔，任务被抢占时也能正确识别 300 ms 半帧超时。 */
    uint32_t now = HAL_GetTick();
    bool reset = receiver->reset_pending || now - receiver->last_byte_ms >= UART_GAP_MS;
    receiver->last_byte_ms = now;
    receiver->reset_pending = false;
    receiver->ring[index] = (uint16_t)(byte | (reset ? RX_RESET_BIT : 0U));
    receiver->write_index = next;
    if (index == read_index) {
        (void)osThreadFlagsSet(rx_task, FLAG_RX);
    }
    return true;
}
