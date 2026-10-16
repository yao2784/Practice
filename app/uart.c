#include "app.h"
#include "usart.h"

#include <stdio.h>

void StartUartTask(void *argument)
{
    uart_message_t message;
    char frame[64];
    char temperature_text[16];
    int length;
    (void)argument;

    for (;;) {
        if (osMessageQueueGet(UartQueueHandle, &message, NULL,
                              osWaitForever) != osOK) {
            Error_Handler();
        }
        if (message.type == ALARM_TEMPERATURE) {
            if (app_format_temperature(temperature_text,
                                       sizeof(temperature_text),
                                       message.temperature) < 0) {
                Error_Handler();
            }
            length = snprintf(frame, sizeof(frame),
                              "高温警报！温度：%s℃，风扇转速：%u%%\r\n",
                              temperature_text, message.fan_speed);
        } else {
            length = snprintf(frame, sizeof(frame),
                              "高湿警报！湿度：%u%%RH\r\n",
                              (unsigned int)(message.humidity + 0.5f));
        }
        if (length < 0 || (size_t)length >= sizeof(frame)) {
            Error_Handler();
        }
        if (HAL_UART_Transmit(&huart2, (uint8_t *)frame, (uint16_t)length,
                              HAL_MAX_DELAY) != HAL_OK) {
            Error_Handler();
        }
    }
}
