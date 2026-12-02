#include "tach.h"
#include "tim.h"

#define TACH_STABLE_US         150U
#define TACH_STABLE_TICKS      ((TACH_TIMER_HZ * TACH_STABLE_US) / 1000000U)
#define TACH_TICKS_PER_MS      (TACH_TIMER_HZ / 1000U)
#define TACH_WRAP_GUARD_MS     ((UINT16_MAX + 1U) / TACH_TICKS_PER_MS - 1U)
#define TACH_CAPTURE_FLAGS     (TIM_FLAG_CC3 | TIM_FLAG_CC4)
#define TACH_OVERCAPTURE_FLAGS (TIM_FLAG_CC3OF | TIM_FLAG_CC4OF)

typedef struct {
    uint32_t time_ms;
    uint16_t counter;
} tach_stamp_t;

static tach_stamp_t s_level_since;
static tach_stamp_t s_last_rise;
static uint32_t s_pulses;
static uint16_t s_ticks;
static bool s_started;
static bool s_level_known;
static bool s_level_high;
static bool s_level_confirmed;
static bool s_armed;
static bool s_have_rise;
static bool s_have_pulse;

#if TACH_EDGE_DIAG_ENABLE
static tach_edge_t s_edges[TACH_EDGE_CAPACITY];
static uint32_t s_edge_count;
static uint32_t s_edges_dropped;

static void log_edge(tach_stamp_t stamp, bool rising, uint32_t overrun)
{
    if (s_edge_count < TACH_EDGE_CAPACITY) {
        s_edges[s_edge_count++] = (tach_edge_t){
            stamp.time_ms, stamp.counter, rising, overrun != 0U
        };
    } else {
        ++s_edges_dropped;
    }
}

uint32_t TACH_ReadEdges(tach_edge_t edges[TACH_EDGE_CAPACITY], uint32_t *dropped)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    uint32_t count = s_edge_count;
    for (uint32_t index = 0U; index < count; ++index) {
        edges[index] = s_edges[index];
    }
    *dropped = s_edges_dropped;
    s_edge_count = 0U;
    s_edges_dropped = 0U;
    __set_PRIMASK(primask);
    return count;
}
#endif

static void lose_sync(void)
{
    s_level_known = false;
    s_armed = false;
    s_have_rise = false;
    s_ticks = 0U;
}

static void start_level(tach_stamp_t stamp, bool high)
{
    s_level_known = true;
    s_level_high = high;
    s_level_since = stamp;
    s_level_confirmed = false;
}

static void confirm_level(tach_stamp_t at)
{
    if (s_level_confirmed ||
        ((uint16_t)(at.counter - s_level_since.counter) < TACH_STABLE_TICKS &&
         at.time_ms - s_level_since.time_ms < TACH_WRAP_GUARD_MS)) {
        return;
    }
    /* The millisecond check covers silence across a full TIM4 wrap. */
    s_level_confirmed = true;
    if (!s_level_high) {
        s_armed = true;
        return;
    }
    if (!s_armed) {
        return;
    }
    s_ticks = 0U;
    if (s_have_rise && s_level_since.time_ms - s_last_rise.time_ms < TACH_TIMEOUT_MS) {
        s_ticks = (uint16_t)(s_level_since.counter - s_last_rise.counter);
    }
    s_last_rise = s_level_since;
    s_have_rise = true;
    s_have_pulse = true;
    s_armed = false;
    ++s_pulses;
}

static void apply_edge(tach_stamp_t stamp, bool rising)
{
    if (s_level_known) {
        if (s_level_high == rising) {
            lose_sync();
        } else {
            confirm_level(stamp);
        }
    }
    start_level(stamp, rising);
}

static void handle_capture(tach_stamp_t stamp, bool rising, uint32_t overrun, bool ordered)
{
#if TACH_EDGE_DIAG_ENABLE
    log_edge(stamp, rising, overrun & (rising ? TIM_FLAG_CC3OF : TIM_FLAG_CC4OF));
#else
    (void)overrun;
#endif
    if (ordered) {
        apply_edge(stamp, rising);
    }
}

/* Called by TIM4 IRQ and with interrupts masked by the sample reader. */
static void service_captures(void)
{
    const uint32_t status = htim4.Instance->SR;
    const uint32_t captures = status & TACH_CAPTURE_FLAGS;
    const bool have_rise = (captures & TIM_FLAG_CC3) != 0U;
    const bool have_fall = (captures & TIM_FLAG_CC4) != 0U;
    tach_stamp_t rise = {0};
    tach_stamp_t fall = {0};

    /* Reading an input CCR acknowledges CCxIF. Keep any later arrivals pending. */
    if (have_rise) {
        rise.counter = (uint16_t)HAL_TIM_ReadCapturedValue(&htim4, TIM_CHANNEL_3);
    }
    if (have_fall) {
        fall.counter = (uint16_t)HAL_TIM_ReadCapturedValue(&htim4, TIM_CHANNEL_4);
    }
    const uint32_t overrun = (status | htim4.Instance->SR) & TACH_OVERCAPTURE_FLAGS;
    if (overrun != 0U) {
        __HAL_TIM_CLEAR_FLAG(&htim4, overrun);
        lose_sync();
    }

    const uint16_t counter = (uint16_t)htim4.Instance->CNT;
    const uint32_t now = HAL_GetTick();
    const uint16_t rise_age = (uint16_t)(counter - rise.counter);
    const uint16_t fall_age = (uint16_t)(counter - fall.counter);
    rise.time_ms = now - rise_age / TACH_TICKS_PER_MS;
    fall.time_ms = now - fall_age / TACH_TICKS_PER_MS;

    /* Opposite edges in the same timer tick follow the previously observed level. */
    const bool fall_first = have_rise && have_fall &&
        (fall_age > rise_age || (fall_age == rise_age && s_level_high));
    const bool ordered = overrun == 0U &&
        (s_level_known || !have_rise || !have_fall || rise_age != fall_age);
    if (fall_first) {
        handle_capture(fall, false, overrun, ordered);
    }
    if (have_rise) {
        handle_capture(rise, true, overrun, ordered);
    }
    if (have_fall && !fall_first) {
        handle_capture(fall, false, overrun, ordered);
    }

    tach_stamp_t quiet = {HAL_GetTick(), (uint16_t)htim4.Instance->CNT};
    const bool high = !s_level_known && HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_8) == GPIO_PIN_SET;
    /* Check after sampling CNT so an earlier pending edge cannot qualify as silence. */
    if ((htim4.Instance->SR & (TACH_CAPTURE_FLAGS | TACH_OVERCAPTURE_FLAGS)) == 0U) {
        if (s_level_known) {
            confirm_level(quiet);
        } else {
            start_level(quiet, high);
        }
    }
}

void TACH_Start(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    lose_sync();
    s_pulses = 0U;
    s_have_pulse = false;
#if TACH_EDGE_DIAG_ENABLE
    s_edge_count = 0U;
    s_edges_dropped = 0U;
#endif
    if ((htim4.Instance->CCMR2 & TIM_CCMR2_CC4S) != TIM_CCMR2_CC4S_1 ||
        HAL_TIM_IC_Start_IT(&htim4, TIM_CHANNEL_3) != HAL_OK ||
        HAL_TIM_IC_Start_IT(&htim4, TIM_CHANNEL_4) != HAL_OK) {
        Error_Handler();
    }
    s_started = true;
    service_captures();
    __set_PRIMASK(primask);
}

bool TACH_CaptureIRQ(void)
{
    if (!s_started) {
        return false;
    }
    service_captures();
    return true;
}

tach_sample_t TACH_GetSample(void)
{
    tach_sample_t sample;
    uint32_t rpm = 0U;
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (s_started) {
        service_captures();
    }
    sample.time_ms = HAL_GetTick();
    if (s_have_pulse && sample.time_ms - s_last_rise.time_ms >= TACH_TIMEOUT_MS) {
        s_have_pulse = false;
        s_have_rise = false;
        s_ticks = 0U;
    }
    sample.ticks = s_ticks;
    sample.pulse_count = s_pulses;
    sample.pulse_fresh = s_have_pulse;
    __set_PRIMASK(primask);

    if (sample.ticks != 0U) {
        rpm = (60U * TACH_TIMER_HZ) / ((uint32_t)sample.ticks * TACH_PPR);
    }
    sample.rpm = (uint16_t)(rpm > UINT16_MAX ? UINT16_MAX : rpm);
    return sample;
}

uint16_t TACH_GetRpm(void)
{
    return TACH_GetSample().rpm;
}

uint16_t TACH_GetTicks(void)
{
    return TACH_GetSample().ticks;
}

uint32_t TACH_GetPulseCount(void)
{
    return TACH_GetSample().pulse_count;
}
