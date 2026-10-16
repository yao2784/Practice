#include "key.h"
#include "main.h"




key_parm key[2]={
    {.id=1,  .gpio_port = KEY1_GPIO_Port,.gpio_pin = KEY1_Pin,.state=0},
    {.id=3,.gpio_port = KEY3_GPIO_Port,.gpio_pin = KEY3_Pin,.state=0},
};

void key_scan(key_parm *parm) {
    keymessage message;
    uint8_t level=HAL_GPIO_ReadPin(parm->gpio_port,parm->gpio_pin);
    switch (parm->state) {
        case 0:
            if (level==0) {
                parm->state=1;
                parm->dobounce_tick=0;
            }
            break;
        case 1:
            if (level==0) {
                if (++parm->dobounce_tick>=KEY_DEBOUNCE_TICK) {
                    parm->state=2;
                    parm->press_tick=0;
                }
            }
            else   parm->state=0;
            break;
        case 2:
            if (level==0) {
                if (parm->press_tick < KEY_LONGTICK) {
                    parm->press_tick++;
                }
            }
            else {
                if (parm->press_tick<KEY_LONGTICK) {
                    message.event=KEY_SHORT;
                }
                else {message.event=KEY_LONG;}
                message.id=parm->id;
                message.steps=0U;
                parm->state=0;
                if (osMessageQueuePut(KeyeventQueueHandle, &message, 0U,
                                     osWaitForever) != osOK ||
                    (int32_t)osThreadFlagsSet(InputTaskHandle,
                                              FLAG_KEY) < 0) {
                    Error_Handler();
                }
            }
    }
}
void StartKeyTask(void *argument) {
    (void)argument;
    while (1) {
        for (uint8_t i=0;i<2;i++) {
            key_scan(&key[i]);
        }
        osDelay(10);
    }
}