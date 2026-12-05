#ifndef APP_H_
#define APP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cmsis_os.h"
#include "uart_parser.h"

/* 串口助手以 HEX 验收时关闭文本输出。两种诊断仅发送到 USART2。 */
#ifndef APP_ALARM_UART_ENABLE
#define APP_ALARM_UART_ENABLE 0
#endif
#ifndef APP_TACH_UART_ENABLE
#define APP_TACH_UART_ENABLE 0
#endif

typedef enum {
    SETTING_START_TEMP,
    SETTING_MODE,
    SETTING_MANUAL_PWM,
    SETTING_HUMIDITY,
    SETTING_COUNT
} app_setting_row_t;

typedef enum { PAGE_VIEW, PAGE_PARAM } app_page_t;
typedef enum { PARAM_SELECT, PARAM_EDIT } app_param_state_t;
typedef enum { MOTOR_AUTO, MOTOR_MANUAL } app_motor_mode_t;
enum {
    APP_START_TEMP_MIN_X10 = 240,
    APP_START_TEMP_MAX_X10 = 280,
    APP_START_TEMP_STEP_X10 = 5,
    APP_HUMIDITY_MIN = 30,
    APP_HUMIDITY_MAX = 75,
    APP_MANUAL_PWM_MIN = 15,
    APP_MANUAL_PWM_MAX = 100
};

typedef enum {
    FAN_STANDBY,
    FAN_STARTING,
    FAN_RUNNING,
    FAN_TACH_FAULT
} app_fan_state_t;

enum {
    APP_FLAG_ENV_VALID = 1U << 0,
    APP_FLAG_RPM_VALID = 1U << 1,
    APP_FLAG_HIGH_TEMP = 1U << 2,
    APP_FLAG_HIGH_HUMIDITY = 1U << 3
};

typedef struct {
    app_page_t page;
    app_param_state_t param_state;
    uint8_t selected;
    uint16_t start_temp_x10;
    uint8_t humidity_threshold;
    app_motor_mode_t motor_mode;
    uint8_t manual_speed;
} app_ui_state_t;

typedef struct {
    app_ui_state_t ui;
    uint16_t config_rev;
    uint16_t sample_age_ms;
    uint16_t rpm;
    int16_t temp_x10;
    uint8_t humidity;
    uint8_t output_pwm;
    uint8_t flags;
    app_fan_state_t fan_state;
} app_snapshot_t;

typedef struct {
    uart_result_t result;
    uint16_t value;
    uint16_t revision;
} app_write_result_t;

extern app_ui_state_t app_ui_state;

typedef enum { APP_PORT_USB, APP_PORT_BLE, APP_PORT_COUNT } app_uart_port_t;

typedef struct {
    uint8_t len;
    uint8_t port;
    uint8_t data[62];
} uart_tx_frame_t;

extern osMessageQueueId_t KeyeventQueueHandle;
extern osMessageQueueId_t UartQueueHandle;
extern osMessageQueueId_t ParamcmdQueueHandle;
extern osThreadId_t InputTaskHandle;
extern osMutexId_t I2CMutexHandle;
extern osTimerId_t LEDTimerHandle;

#define FLAG_KEY  (1U << 0)
#define FLAG_UART (1U << 1)
#define FLAG_RX   (1U << 0)

void system_init(void);
app_ui_state_t app_get_ui_state(void);
app_snapshot_t app_get_snapshot(void);
app_write_result_t app_write_param(uint8_t pid, uint16_t value);
void app_update_sensor_state(float temperature, float humidity,
                             uint8_t output_pwm, bool temperature_alarm,
                             bool humidity_alarm);
void app_invalidate_sensor_state(void);
void app_update_tach_state(uint16_t rpm, bool pulse_fresh);
int app_format_temperature(char *buffer, size_t capacity, int16_t temp_x10);

void app_uart_reply(const uart_request_t *request);
void app_uart_send_error(const uart_request_t *request, uart_result_t error);
void StartKnobTask(void *argument);
void StartKeyTask(void *argument);
void StartInputTask(void *argument);
void StartScreenTask(void *argument);
void StartSensorTask(void *argument);
void StartUartTask(void *argument);
void StartUartRxTask(void *argument);
void LEDCallback01(void *argument);

#endif
