#include "app.h"
#include "main.h"
#include "usart.h"

void StartUartTask(void *argument)
{
    uart_tx_frame_t frame;
    (void)argument;

    for (;;) {
        if (osMessageQueueGet(UartQueueHandle, &frame, NULL,
                              osWaitForever) != osOK) {
            Error_Handler();
        }
        if (frame.len == 0U || frame.len > sizeof(frame.data)) {
            Error_Handler();
        }
        if (HAL_UART_Transmit(&huart2, frame.data, frame.len,
                              HAL_MAX_DELAY) != HAL_OK) {
            Error_Handler();
        }
    }
}
