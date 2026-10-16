#ifndef KEY_H_
#define KEY_H_
#include "app.h"
#include "stm32f1xx_hal.h"
#define KEY_DEBOUNCE_TICK 2  //扫描周期为1ms，消抖20ms
#define KEY_LONGTICK 200       //按下超过2000ms判定为长按

typedef enum
{
    KEY_NONE,
    KEY_SHORT,
    KEY_LONG,
    KNOB_LEFT,
    KNOB_RIGHT
}key_event;

typedef struct
{
    uint8_t id;
    uint16_t gpio_pin;
    GPIO_TypeDef* gpio_port;
    uint8_t state;  //0-空闲 1-消抖 2-确认按下
    uint8_t dobounce_tick;
    uint16_t press_tick;  //持续按下时间
}key_parm;

typedef struct {
    uint8_t id;
    key_event event;
    uint16_t steps;
}keymessage;


#endif // KEY_H_