#include "app.h"
#include "oled.h"

#include <stdio.h>
#include <string.h>

#define SCREEN_POLL_MS 20U
#define SCREEN_LAST_X  127U

enum {
    VIEW_TEMPERATURE,
    VIEW_RPM,
    VIEW_START_TEMPERATURE,
    VIEW_HUMIDITY
};

typedef struct {
    char value[4][12];
    uint8_t page;
    uint8_t mode;
    uint8_t fan_state;
    uint8_t alarm_flags;
    uint8_t selected;
    uint8_t editing;
} screen_model_t;

static const char *const mode_text[] = {"自动", "手动"};

/* 图标沿用已确认的点阵。每字节为一列的 8 个像素，低位在上。 */
static const Image temperature_icon = {
    .w = 12U, .h = 13U,
    .data = (const uint8_t[]){
        0x00U, 0x00U, 0x00U, 0xFEU, 0x01U, 0x01U, 0xFDU, 0x01U, 0xFEU, 0x00U, 0x54U, 0x00U,
        0x00U, 0x06U, 0x09U, 0x10U, 0x10U, 0x16U, 0x17U, 0x16U, 0x10U, 0x09U, 0x06U, 0x00U,
    }
};

static const Image fan_icon = {
    .w = 12U, .h = 12U,
    .data = (const uint8_t[]){
        0xF8U, 0x04U, 0xE2U, 0xE1U, 0xC1U, 0x41U, 0x7DU, 0x9DU, 0x89U, 0x02U, 0x04U, 0xF8U,
        0x01U, 0x02U, 0x04U, 0x08U, 0x08U, 0x08U, 0x08U, 0x08U, 0x0BU, 0x07U, 0x00U, 0x03U,
    }
};

static const Image target_icon = {
    .w = 12U, .h = 12U,
    .data = (const uint8_t[]){
        0xF8U, 0x04U, 0x02U, 0x61U, 0x91U, 0x69U, 0x69U, 0x91U, 0x61U, 0x02U, 0x04U, 0xF8U,
        0x01U, 0x02U, 0x04U, 0x08U, 0x08U, 0x09U, 0x09U, 0x08U, 0x08U, 0x04U, 0x02U, 0x01U,
    }
};

static const Image humidity_icon = {
    .w = 12U, .h = 12U,
    .data = (const uint8_t[]){
        0x00U, 0xC0U, 0x20U, 0x18U, 0x04U, 0x03U, 0x03U, 0x04U, 0x18U, 0x20U, 0xC0U, 0x00U,
        0x00U, 0x03U, 0x04U, 0x08U, 0x0BU, 0x0AU, 0x08U, 0x08U, 0x08U, 0x04U, 0x03U, 0x00U,
    }
};

static const Image unit_celsius = {
    .w = 8U, .h = 6U,
    .data = (const uint8_t[]){
        0x03U, 0x03U, 0x00U, 0x1EU, 0x21U, 0x21U, 0x21U, 0x12U,
    }
};

static const Image unit_rpm = {
    .w = 11U, .h = 6U,
    .data = (const uint8_t[]){
        0x3EU, 0x02U, 0x04U, 0x00U, 0x3EU, 0x0AU, 0x04U, 0x00U, 0x3EU, 0x02U, 0x3EU,
    }
};

static const Image unit_rh = {
    .w = 8U, .h = 5U,
    .data = (const uint8_t[]){
        0x1FU, 0x05U, 0x1BU, 0x00U, 0x1FU, 0x04U, 0x1FU, 0x00U,
    }
};

static const Image mode_icon = {
    .w = 9U, .h = 8U,
    .data = (const uint8_t[]){
        0x00U, 0x3CU, 0x42U, 0x91U, 0x91U, 0x42U, 0x3CU, 0x00U, 0x00U,
    }
};

static const Image running_icon = {
    .w = 9U, .h = 8U,
    .data = (const uint8_t[]){
        0x10U, 0x38U, 0x38U, 0x32U, 0x17U, 0x1FU, 0x76U, 0xE0U, 0xC0U,
    }
};

static const Image standby_icon = {
    .w = 9U, .h = 8U,
    .data = (const uint8_t[]){
        0x00U, 0x00U, 0x3EU, 0x22U, 0x22U, 0x22U, 0x3EU, 0x00U, 0x00U,
    }
};

static const Image starting_icon = {
    .w = 9U, .h = 8U,
    .data = (const uint8_t[]){
        0x00U, 0x00U, 0x08U, 0x08U, 0x2AU, 0x1CU, 0x08U, 0x00U, 0x00U,
    }
};

static const Image tach_fault_icon = {
    .w = 9U, .h = 8U,
    .data = (const uint8_t[]){
        0xC0U, 0xB0U, 0x8CU, 0x82U, 0xDDU, 0x82U, 0x8CU, 0xB0U, 0xC0U,
    }
};

static const Image selection_icon = {
    .w = 5U, .h = 9U,
    .data = (const uint8_t[]){
        0xFFU, 0xFEU, 0x7CU, 0x38U, 0x10U,
        0x01U, 0x00U, 0x00U, 0x00U, 0x00U,
    }
};

typedef struct {
    const char *text;
    const Image *icon;
    uint8_t x;
} fan_label_t;

static const fan_label_t fan_labels[] = {
    [FAN_STANDBY] = {"待机", &standby_icon, 94U},
    [FAN_STARTING] = {"起转中", &starting_icon, 78U},
    [FAN_RUNNING] = {"散热运行", &running_icon, 62U},
    [FAN_TACH_FAULT] = {"测速异常", &tach_fault_icon, 62U}
};

static screen_model_t make_screen_model(const app_snapshot_t *snapshot)
{
    screen_model_t model = {0};
    model.page = (uint8_t)snapshot->ui.page;
    model.mode = (uint8_t)snapshot->ui.motor_mode;

    if (snapshot->ui.page == PAGE_VIEW) {
        model.fan_state = (uint8_t)snapshot->fan_state;
        model.alarm_flags = snapshot->flags & (APP_FLAG_HIGH_TEMP | APP_FLAG_HIGH_HUMIDITY);
        if ((snapshot->flags & APP_FLAG_ENV_VALID) != 0U) {
            (void)app_format_temperature(model.value[VIEW_TEMPERATURE],
                                         sizeof(model.value[VIEW_TEMPERATURE]), snapshot->temp_x10);
            (void)snprintf(model.value[VIEW_HUMIDITY], sizeof(model.value[VIEW_HUMIDITY]),
                           "%u%%", (unsigned int)snapshot->humidity);
        } else {
            strcpy(model.value[VIEW_TEMPERATURE], "--.-");
            strcpy(model.value[VIEW_HUMIDITY], "--%");
        }
        (void)app_format_temperature(model.value[VIEW_START_TEMPERATURE],
                                     sizeof(model.value[VIEW_START_TEMPERATURE]),
                                     (int16_t)snapshot->ui.start_temp_x10);
        if ((snapshot->flags & APP_FLAG_RPM_VALID) != 0U) {
            (void)snprintf(model.value[VIEW_RPM], sizeof(model.value[VIEW_RPM]),
                           "%u", (unsigned int)snapshot->rpm);
        } else {
            strcpy(model.value[VIEW_RPM], "--");
        }
    } else {
        model.selected = snapshot->ui.selected;
        model.editing = snapshot->ui.param_state == PARAM_EDIT;
        (void)app_format_temperature(model.value[SETTING_START_TEMP],
                                     sizeof(model.value[SETTING_START_TEMP]),
                                     (int16_t)snapshot->ui.start_temp_x10);
        strcat(model.value[SETTING_START_TEMP], "℃");
        strcpy(model.value[SETTING_MODE], mode_text[model.mode]);
        (void)snprintf(model.value[SETTING_MANUAL_PWM], sizeof(model.value[SETTING_MANUAL_PWM]),
                       "%u%%", (unsigned int)snapshot->ui.manual_speed);
        (void)snprintf(model.value[SETTING_HUMIDITY], sizeof(model.value[SETTING_HUMIDITY]),
                       "%u%%RH", (unsigned int)snapshot->ui.humidity_threshold);
    }
    return model;
}

static void fill_white(uint8_t x, uint8_t y, uint8_t width, uint8_t height)
{
    /* 底层矩形的右边界包含终点，这里把参数统一成实际像素宽度。 */
    OLED_DrawFilledRectangle(x, y, width - 1U, height, OLED_COLOR_NORMAL);
}

static uint8_t draw_compact_value(uint8_t x, uint8_t y, const char *text, OLED_ColorMode color)
{
    /* 复用 16 像素高的数字点阵，裁去左右空列，让五位转速也能放进半屏。 */
    for (; *text != '\0'; ++text) {
        const uint8_t *glyph = afont16x8.chars + (size_t)(*text - ' ') * 16U;
        uint8_t width = *text == '.' ? 3U : 7U;
        uint8_t left = 0U;
        uint8_t right = 8U;
        while (left < right && (glyph[left] | glyph[left + 8U]) == 0U) {
            ++left;
        }
        while (right > left && (glyph[right - 1U] | glyph[right + 7U]) == 0U) {
            --right;
        }
        uint8_t span = right - left;
        uint8_t start = span < width ? (width - span) / 2U : 0U;
        for (uint8_t column = left; column < right; ++column) {
            uint16_t bits = (uint16_t)glyph[column] | ((uint16_t)glyph[column + 8U] << 8);
            for (uint8_t row = 0U; row < 16U; ++row) {
                if ((bits & (1U << row)) != 0U) {
                    OLED_SetPixel(x + start + column - left, y + row, color);
                }
            }
        }
        x += width;
    }
    return x;
}

static void draw_metric(uint8_t x, uint8_t y, const Image *icon, const char *value,
                        const Image *unit, bool alarm)
{
    OLED_DrawImage(x + 3U, y + 5U, icon, OLED_COLOR_NORMAL);
    OLED_ColorMode color = OLED_COLOR_NORMAL;
    if (alarm) {
        uint8_t width = strlen(value) > 4U ? 41U : 40U;
        fill_white(x + 19U, y + 3U, width, 17U);
        color = OLED_COLOR_REVERSED;
    }

    /* 转速达到五位时把数字向左移 4 像素，留出 RPM 单位的位置。 */
    uint8_t padding = unit == &unit_rpm && strlen(value) == 5U ? 16U : 20U;
    uint8_t end = draw_compact_value(x + padding, y + 3U, value, color);
    OLED_DrawImage(end + 1U, y + 11U, unit, color);
}

static void draw_view_page(const screen_model_t *model)
{
    const fan_label_t *fan = &fan_labels[model->fan_state];
    OLED_DrawImage(3U, 6U, &mode_icon, OLED_COLOR_NORMAL);
    OLED_PrintString(15U, 1U, mode_text[model->mode], &font16x16, OLED_COLOR_NORMAL);
    OLED_DrawImage(fan->x - 10U, 6U, fan->icon, OLED_COLOR_NORMAL);
    OLED_PrintString(fan->x, 1U, fan->text, &font16x16, OLED_COLOR_NORMAL);

    OLED_DrawLine(2U, 18U, 125U, 18U, OLED_COLOR_NORMAL);
    OLED_DrawLine(2U, 40U, 125U, 40U, OLED_COLOR_NORMAL);
    OLED_DrawLine(63U, 20U, 63U, 36U, OLED_COLOR_NORMAL);
    OLED_DrawLine(63U, 44U, 63U, 60U, OLED_COLOR_NORMAL);

    draw_metric(0U, 16U, &temperature_icon, model->value[VIEW_TEMPERATURE], &unit_celsius,
                (model->alarm_flags & APP_FLAG_HIGH_TEMP) != 0U);
    draw_metric(64U, 16U, &fan_icon, model->value[VIEW_RPM], &unit_rpm, false);
    draw_metric(0U, 40U, &target_icon, model->value[VIEW_START_TEMPERATURE], &unit_celsius, false);

    if ((model->alarm_flags & APP_FLAG_HIGH_HUMIDITY) != 0U) {
        /* 湿度告警时用带单位的百分比和“高湿”替换水滴图标区域。 */
        OLED_PrintString(65U, 43U, "高湿", &font16x16, OLED_COLOR_NORMAL);
        (void)draw_compact_value(98U, 43U, model->value[VIEW_HUMIDITY], OLED_COLOR_NORMAL);
    } else {
        draw_metric(64U, 40U, &humidity_icon, model->value[VIEW_HUMIDITY], &unit_rh, false);
    }
}

static void draw_settings_page(const screen_model_t *model)
{
    static const char *const labels[SETTING_COUNT] = {
        [SETTING_START_TEMP] = "启动温度",
        [SETTING_MODE] = "风扇模式",
        [SETTING_MANUAL_PWM] = "手动占空比",
        [SETTING_HUMIDITY] = "高湿告警"
    };
    for (uint8_t row = 0U; row < SETTING_COUNT; ++row) {
        uint8_t y = row * 16U;
        const char *label = row == SETTING_MANUAL_PWM && model->mode == MOTOR_AUTO
                          ? "手动预设" : labels[row];
        uint8_t value_width = (uint8_t)(strlen(model->value[row]) * afont16x8.w);
        if (row == SETTING_START_TEMP) {
            value_width = 48U;
        } else if (row == SETTING_MODE) {
            value_width = 32U;
        }
        uint8_t value_x = SCREEN_LAST_X + 1U - value_width;
        OLED_ColorMode color = OLED_COLOR_NORMAL;

        /* 左栏用 16×16 中文字模；右栏按实际宽度对齐，编辑时只反白数值。 */
        OLED_PrintString(10U, y, label, &font16x16, OLED_COLOR_NORMAL);
        if (row == model->selected) {
            OLED_DrawImage(2U, y + 4U, &selection_icon, OLED_COLOR_NORMAL);
            if (model->editing) {
                fill_white(value_x - 4U, y, value_width + 4U, 16U);
                color = OLED_COLOR_REVERSED;
            }
        }
        OLED_PrintString(value_x, y, model->value[row], &font16x16, color);
    }
}

void StartScreenTask(void *argument)
{
    screen_model_t previous = {0};
    bool shown = false;
    (void)argument;

    for (;;) {
        app_snapshot_t snapshot = app_get_snapshot();
        screen_model_t model = make_screen_model(&snapshot);

        /* 比较屏幕实际显示内容，采样年龄和未显示的字段变化不触发 I2C 重绘。 */
        if (!shown || memcmp(&model, &previous, sizeof(model)) != 0) {
            OLED_NewFrame();
            if (model.page == PAGE_VIEW) {
                draw_view_page(&model);
            } else {
                draw_settings_page(&model);
            }

            if (osMutexAcquire(I2CMutexHandle, osWaitForever) != osOK) {
                Error_Handler();
            }
            OLED_ShowFrame();
            if (osMutexRelease(I2CMutexHandle) != osOK) {
                Error_Handler();
            }
            previous = model;
            shown = true;
        }
        osDelay(SCREEN_POLL_MS);
    }
}
