#ifndef APP_H_
#define APP_H_

#include <stddef.h>
#include <stdint.h>
#include "cmsis_os.h"

/* Set to 1 to restore UART alarm text. */
#define APP_ALARM_UART_ENABLE 0

typedef enum {
    PAGE_VIEW = 0,
    PAGE_PARAM
} app_page_t;

typedef enum {
    PARAM_SELECT = 0,
    PARAM_EDIT
} app_param_state_t;

typedef enum {
    MOTOR_AUTO = 0,
    MOTOR_MANUAL
} app_motor_mode_t;

typedef struct {
    app_page_t page;
    app_param_state_t param_state;
    uint8_t selected;
    float temperature_threshold;
    uint8_t humidity_threshold;
    app_motor_mode_t motor_mode;
    uint8_t manual_speed;
    float temperature;
    float humidity;
    uint8_t fan_speed;
    uint8_t temperature_alarm;
    uint8_t humidity_alarm;
} app_ui_state_t;

extern app_ui_state_t app_ui_state;

typedef struct {
    uint16_t len;
    uint8_t data[62];
} uart_tx_frame_t;

typedef struct {
    uint8_t pid;
    uint16_t value;
} param_cmd_t;

extern osMessageQueueId_t KeyeventQueueHandle;
extern osMessageQueueId_t UartQueueHandle;
extern osMessageQueueId_t ParamcmdQueueHandle;
extern osThreadId_t InputTaskHandle;
extern osThreadId_t UartRxTaskHandle;
extern osMutexId_t I2CMutexHandle;
extern osTimerId_t LEDTimerHandle;

#define FLAG_KEY       (1U << 0)
#define FLAG_UART      (1U << 1)
#define FLAG_RX        (1U << 0)
#define FLAG_RX_ERROR  (1U << 1)

void system_init(void);
app_ui_state_t app_get_ui_state(void);
uint16_t app_get_fan_rpm(void);
int app_write_param(uint8_t pid, uint16_t value);
void app_update_sensor_state(float temperature, float humidity,
                             uint8_t fan_speed, uint8_t temperature_alarm,
                             uint8_t humidity_alarm);
int app_format_temperature(char *buffer, size_t capacity, float temperature);
void app_uart_rx_init(void);
void StartKnobTask(void *argument);
void StartKeyTask(void *argument);
void StartInputTask(void *argument);
void StartScreenTask(void *argument);
void StartSensorTask(void *argument);
void StartUartTask(void *argument);
void StartUartRxTask(void *argument);
void LEDCallback01(void *argument);

#endif
