#ifndef AHT20_H_
#define AHT20_H_

#include "stm32f1xx_hal.h"

HAL_StatusTypeDef aht20_init(void);
HAL_StatusTypeDef aht20_start_measurement(void);
HAL_StatusTypeDef aht20_read(float *temperature, float *humidity);

#endif
