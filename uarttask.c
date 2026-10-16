//
// Created by YaoEnBao on 2026/9/20.
//
#include "main.h"
#include "ledtype.h"
#include "usart.h"

void StartUartTask(void *argument) {
    uint8_t receive;
    uint8_t length=0;
    uint8_t command[20];
    uint8_t index=0;
    while (1) {
        osMessageQueueGet(UartQueueHandle,&receive,NULL,osWaitForever);//事件驱动，无数据时进入阻塞态
        HAL_UART_Transmit(&huart2,&receive,1,HAL_MAX_DELAY);
        if (index==0) {
            if (receive==0xaa) {
                command[0]=0xaa;
                index++;
            }
        }

        else if (index==1) {
            if (receive<4||receive>sizeof(command)) {
                index=0;//长度不合法，重新寻找
                continue;
            }
            length=receive;
            command[1]=receive;
            index++;
        }
        else {
            command[index++]=receive;
            if (index==length) {
                uint8_t sum=0;
                for (uint8_t i=0;i<length-1;i++) {
                    sum+=command[i];
                }
                if (sum==command[length-1]) {
                    for (uint8_t i=2;i<length-2;i+=2) {
                        Ledmessage* message=pvPortMalloc(sizeof(Ledmessage));
                        message->color=command[i];
                        message->state=command[i+1];
                        osMessageQueuePut(LedQueueHandle,&message,0,osWaitForever);
                        //校验和正确，提取有效数据发送队列
                    }
                }
                index=0;
                length=0;
                //无论校验和是否正确，都重置索引
            }
        }
    }
}
