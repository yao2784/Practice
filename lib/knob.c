#include "app.h"
#include "key.h"
#include "tim.h"

#define KNOB_COUNTS_PER_DETENT 2

void StartKnobTask(void *argument)
{
    int16_t delta;
    int32_t pending_counts = 0;
    int32_t detents;
    keymessage message;
    (void)argument;

    for (;;) {
        delta = (int16_t)__HAL_TIM_GET_COUNTER(&htim1);
        if (delta != 0) {
            __HAL_TIM_SET_COUNTER(&htim1, 0U);
            pending_counts += delta;
            detents = pending_counts / KNOB_COUNTS_PER_DETENT;
            pending_counts %= KNOB_COUNTS_PER_DETENT;

            if (detents != 0) {
                message.id = 0U;
                message.event = (detents < 0) ? KNOB_LEFT : KNOB_RIGHT;
                message.steps = (detents < 0)
                                    ? (uint16_t)(-detents)
                                    : (uint16_t)detents;
                if (osMessageQueuePut(KeyeventQueueHandle, &message, 0U,
                                      0U) != osOK) {
                    Error_Handler();
                }
                if ((int32_t)osThreadFlagsSet(InputTaskHandle,
                                              FLAG_KEY) < 0) {
                    Error_Handler();
                }
            }
        }
        osDelay(10U);
    }
}
