#include "aht20.h"
#include "i2c.h"

#define AHT20_ADDRESS 0x70U
#define AHT20_TIMEOUT_MS 100U

HAL_StatusTypeDef aht20_init(void)
{
    uint8_t status;
    uint8_t calibration_command[3] = {0xBEU, 0x08U, 0x00U};
    HAL_StatusTypeDef result;

    HAL_Delay(40U);
    result = HAL_I2C_Master_Receive(&hi2c1, AHT20_ADDRESS, &status, 1U,
                                   AHT20_TIMEOUT_MS);
    if (result != HAL_OK) {
        return result;
    }
    if ((status & 0x08U) == 0U) {
        result = HAL_I2C_Master_Transmit(&hi2c1, AHT20_ADDRESS,
                                        calibration_command,
                                        sizeof(calibration_command),
                                        AHT20_TIMEOUT_MS);
    }
    return result;
}

HAL_StatusTypeDef aht20_start_measurement(void)
{
    uint8_t command[3] = {0xACU, 0x33U, 0x00U};

    return HAL_I2C_Master_Transmit(&hi2c1, AHT20_ADDRESS, command,
                                   sizeof(command), AHT20_TIMEOUT_MS);
}

HAL_StatusTypeDef aht20_read(float *temperature, float *humidity)
{
    uint8_t data[6];
    uint32_t raw;
    HAL_StatusTypeDef result;

    if (temperature == NULL || humidity == NULL) {
        return HAL_ERROR;
    }
    result = HAL_I2C_Master_Receive(&hi2c1, AHT20_ADDRESS, data, sizeof(data),
                                   AHT20_TIMEOUT_MS);
    if (result != HAL_OK) {
        return result;
    }
    if ((data[0] & 0x80U) != 0U) {
        return HAL_BUSY;
    }

    raw = ((uint32_t)data[1] << 12) |
          ((uint32_t)data[2] << 4) |
          ((uint32_t)data[3] >> 4);
    *humidity = (float)raw * 100.0f / 1048576.0f;

    raw = ((uint32_t)(data[3] & 0x0FU) << 16) |
          ((uint32_t)data[4] << 8) |
          (uint32_t)data[5];
    *temperature = (float)raw * 200.0f / 1048576.0f - 50.0f;
    return HAL_OK;
}
