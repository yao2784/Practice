#include "app.h"
#include "aht20.h"
#include "drv8833.h"
#include "gpio.h"
#include "oled.h"
#include "tim.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>

app_ui_state_t app_ui_state = {
    .page = PAGE_VIEW,
    .param_state = PARAM_SELECT,
    .start_temp_x10 = 270U,
    .humidity_threshold = 75U,
    .motor_mode = MOTOR_AUTO,
    .manual_speed = 20U
};

typedef char uart_frame_size_check[
    (sizeof(uart_tx_frame_t) == 64U) ? 1 : -1];

void system_init(void)
{
    HAL_Delay(20U);
    OLED_Init();
    if (aht20_init() != HAL_OK) {
        Error_Handler();
    }

    if (HAL_TIM_Encoder_Start(&htim1, TIM_CHANNEL_ALL) != HAL_OK) {
        Error_Handler();
    }
    __HAL_TIM_SET_COUNTER(&htim1, 0U);
    DRV8833_Init();
    DRV8833_Coast();
}

#define ENV_MAX_AGE_MS  3000U
#define AGE_MAX_MS      0xFFFEU
#define FAN_GRACE_MS    2000U

static uint16_t config_rev;
static int16_t temp_x10;
static uint8_t humidity_percent;
static uint8_t env_flags;
static uint8_t output_pwm;
static uint32_t last_sample_ms;
static bool have_sample;
static bool sample_age_capped;
static uint16_t window_rpm;
static bool tach_pulse_fresh;
static uint32_t fan_start_ms;
static bool fan_grace_elapsed;

app_ui_state_t app_get_ui_state(void)
{
    app_ui_state_t ui;
    taskENTER_CRITICAL();
    ui = app_ui_state;
    taskEXIT_CRITICAL();
    return ui;
}

static uart_result_t validate_param(uint8_t pid, uint16_t value)
{
    switch (pid) {
    case UART_PID_START_TEMP:
        if (value < APP_START_TEMP_MIN_X10 || value > APP_START_TEMP_MAX_X10) {
            return UART_RESULT_RANGE;
        }
        return (value - APP_START_TEMP_MIN_X10) % APP_START_TEMP_STEP_X10 == 0U ? UART_RESULT_OK : UART_RESULT_STEP;
    case UART_PID_HUMIDITY_LIMIT:
        return value >= APP_HUMIDITY_MIN && value <= APP_HUMIDITY_MAX ? UART_RESULT_OK : UART_RESULT_RANGE;
    case UART_PID_MODE:
        return value <= MOTOR_MANUAL ? UART_RESULT_OK : UART_RESULT_RANGE;
    case UART_PID_MANUAL_PWM:
        return value >= APP_MANUAL_PWM_MIN && value <= APP_MANUAL_PWM_MAX ? UART_RESULT_OK : UART_RESULT_RANGE;
    default:
        return UART_RESULT_PID;
    }
}

app_write_result_t app_write_param(uint8_t pid, uint16_t value)
{
    app_write_result_t reply = {validate_param(pid, value), UINT16_MAX, 0U};

    /* 串口与旋钮的写入都从这里提交。实际值和修订号在同一临界区内取得。 */
    taskENTER_CRITICAL();
    switch (pid) {
    case UART_PID_START_TEMP: reply.value = app_ui_state.start_temp_x10; break;
    case UART_PID_HUMIDITY_LIMIT: reply.value = app_ui_state.humidity_threshold; break;
    case UART_PID_MODE: reply.value = (uint16_t)app_ui_state.motor_mode; break;
    case UART_PID_MANUAL_PWM: reply.value = app_ui_state.manual_speed; break;
    default: break;
    }

    if (reply.result == UART_RESULT_OK && reply.value != value) {
        switch (pid) {
        case UART_PID_START_TEMP: app_ui_state.start_temp_x10 = value; break;
        case UART_PID_HUMIDITY_LIMIT: app_ui_state.humidity_threshold = (uint8_t)value; break;
        case UART_PID_MODE: app_ui_state.motor_mode = (app_motor_mode_t)value; break;
        case UART_PID_MANUAL_PWM: app_ui_state.manual_speed = (uint8_t)value; break;
        default: break;
        }
        ++config_rev;
        reply.value = value;
    }
    reply.revision = config_rev;
    taskEXIT_CRITICAL();
    return reply;
}

void app_update_sensor_state(float temperature, float humidity,
                             uint8_t pwm, bool temperature_alarm,
                             bool humidity_alarm)
{
    int16_t rounded_temp = (int16_t)(temperature * 10.0f +
                           (temperature >= 0.0f ? 0.5f : -0.5f));
    uint8_t rounded_humidity = (uint8_t)(humidity + 0.5f);
    uint8_t flags = APP_FLAG_ENV_VALID |
                    (temperature_alarm ? APP_FLAG_HIGH_TEMP : 0U) |
                    (humidity_alarm ? APP_FLAG_HIGH_HUMIDITY : 0U);

    /* 测量值、PWM 和告警属于同一控制周期，读取快照时一起发布。 */
    taskENTER_CRITICAL();
    uint32_t now = HAL_GetTick();
    if (output_pwm == 0U && pwm != 0U) {
        fan_start_ms = now;
        fan_grace_elapsed = false;
    }
    output_pwm = pwm;
    last_sample_ms = now;
    have_sample = true;
    sample_age_capped = false;
    temp_x10 = rounded_temp;
    humidity_percent = rounded_humidity;
    env_flags = flags;
    taskEXIT_CRITICAL();
}

void app_invalidate_sensor_state(void)
{
    taskENTER_CRITICAL();
    /* 采样未就绪时保留上次采样时间和基线 PWM，仅清除有效性和告警。 */
    env_flags = 0U;
    taskEXIT_CRITICAL();
}

void app_update_tach_state(uint16_t rpm, bool pulse_fresh)
{
    taskENTER_CRITICAL();
    window_rpm = rpm;
    tach_pulse_fresh = pulse_fresh;
    taskEXIT_CRITICAL();
}

app_snapshot_t app_get_snapshot(void)
{
    app_snapshot_t snapshot = {0};

    /* 配置可以先于下一次采样更新；快照包含当前配置与已发布的测量。 */
    taskENTER_CRITICAL();
    uint32_t now = HAL_GetTick();
    uint32_t age = now - last_sample_ms;
    snapshot.ui = app_ui_state;
    snapshot.config_rev = config_rev;
    snapshot.output_pwm = output_pwm;
    if (!have_sample) {
        snapshot.sample_age_ms = UINT16_MAX;
    } else {
        if (age >= AGE_MAX_MS) {
            sample_age_capped = true;
        }
        snapshot.sample_age_ms = sample_age_capped ? AGE_MAX_MS : (uint16_t)age;
        if (!sample_age_capped && age < ENV_MAX_AGE_MS) {
            snapshot.flags = env_flags;
            if ((env_flags & APP_FLAG_ENV_VALID) != 0U) {
                snapshot.temp_x10 = temp_x10;
                snapshot.humidity = humidity_percent;
            }
        }
    }

    /* 停机时仍可显示新鲜的滑行转速。没有新鲜脉冲后，0 rpm 是有效值。 */
    if ((tach_pulse_fresh && window_rpm != 0U) ||
        (!tach_pulse_fresh && output_pwm == 0U)) {
        snapshot.flags |= APP_FLAG_RPM_VALID;
        snapshot.rpm = tach_pulse_fresh ? window_rpm : 0U;
    }
    if (output_pwm == 0U) {
        snapshot.fan_state = FAN_STANDBY;
    } else {
        if (now - fan_start_ms >= FAN_GRACE_MS) {
            fan_grace_elapsed = true;
        }
        if ((snapshot.flags & APP_FLAG_RPM_VALID) != 0U) {
            snapshot.fan_state = FAN_RUNNING;
        } else {
            snapshot.fan_state = fan_grace_elapsed ? FAN_TACH_FAULT : FAN_STARTING;
        }
    }
    taskEXIT_CRITICAL();
    return snapshot;
}

int app_format_temperature(char *buffer, size_t capacity, int16_t temp_x10)
{
    unsigned int magnitude = (unsigned int)(temp_x10 < 0 ? -(int)temp_x10 : temp_x10);
    return snprintf(buffer, capacity, "%s%u.%u", temp_x10 < 0 ? "-" : "",
                    magnitude / 10U, magnitude % 10U);
}
