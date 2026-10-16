#include "app.h"
#include "FreeRTOS.h"
#include "message_buffer.h"
#include "uart_parser.h"
#include "usart.h"

#define RX_SIZE       32U
#define RX_BUF_SIZE   48U
#define RX_TIMEOUT    100U

static uint8_t dma_buf[RX_SIZE];
static MessageBufferHandle_t rx_buf;

static void queue_command(uint8_t pid, uint16_t value)
{
    param_cmd_t cmd = {pid, value};

    if (osMessageQueuePut(ParamcmdQueueHandle, &cmd, 0U,
                          osWaitForever) != osOK) {
        Error_Handler();
    }
    if ((int32_t)osThreadFlagsSet(InputTaskHandle, FLAG_UART) < 0) {
        Error_Handler();
    }
}

void app_uart_rx_init(void)
{
    rx_buf = xMessageBufferCreate(RX_BUF_SIZE);
    if (rx_buf == NULL) {
        Error_Handler();
    }
}

void StartUartRxTask(void *argument)
{
    uint8_t chunk[RX_SIZE];
    uart_param_t param;
    size_t size;
    uint32_t flags;
    uint16_t i;
    (void)argument;

    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, dma_buf,
                                     sizeof(dma_buf)) != HAL_OK) {
        Error_Handler();
    }
    __HAL_DMA_DISABLE_IT(huart2.hdmarx, DMA_IT_HT);

    for (;;) {
        flags = osThreadFlagsWait(FLAG_RX | FLAG_RX_ERROR,
                                  osFlagsWaitAny, RX_TIMEOUT);
        if (flags == osFlagsErrorTimeout) {
            if (uart_parser_busy()) {
                uart_parser_reset();
            }
            continue;
        }
        if ((int32_t)flags < 0 || (flags & FLAG_RX_ERROR) != 0U) {
            Error_Handler();
        }

        while ((size = xMessageBufferReceive(rx_buf, chunk,
                                              sizeof(chunk), 0U)) != 0U) {
            for (i = 0U; i < size; i++) {
                if (uart_parser_feed(chunk[i], &param)) {
                    queue_command(param.pid, param.value);
                }
            }
        }
    }
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
    size_t sent;
    uint32_t flags;

    if (huart != &huart2) {
        return;
    }
    if (size != 0U) {
        sent = xMessageBufferSendFromISR(rx_buf, dma_buf, size, NULL);
        flags = (sent == size)
                    ? FLAG_RX
                    : FLAG_RX_ERROR;
        if ((int32_t)osThreadFlagsSet(UartRxTaskHandle, flags) < 0) {
            Error_Handler();
        }
    }
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, dma_buf,
                                     sizeof(dma_buf)) != HAL_OK) {
        Error_Handler();
    }
    __HAL_DMA_DISABLE_IT(huart2.hdmarx, DMA_IT_HT);
}
